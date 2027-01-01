// SPDX-License-Identifier: GPL-2.0-or-later
// A CD with audio tracks in a drive of the Linux computer: its tracks for the
// player of Windows, and the TrackNN.cda files Windows 98 shows on an audio CD.
#pragma once
#include "../src/cd_audio.h"
#include "../src/volume.h"
#include <array>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <linux/cdrom.h>
#include <mutex>
#include <strings.h>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
#include <vector>
namespace HostCdDevice
{
using U = unsigned;
class Disc final : public Volume::Backend, public CdAudio::Disc
{
    using Sector = std::array<unsigned char, CdAudio::SectorBytes>;
    static constexpr U Ahead = 8 * CdAudio::SectorsPerSecond, Piece = 25;
    int device = -1;
    std::string path;
    std::vector<CdAudio::Track> tracks;
    U lead_out = 0, serial = 0;
    // The drive takes seconds to spin up and the audio thread may not wait, so
    // a thread reads ahead: `sectors` are those from `first` on.
    std::thread reader;
    std::mutex lock;
    std::condition_variable wake;
    std::deque<Sector> sectors;
    U first = 0;
    bool wanted = false, stopping = false;

    void Read()
    {
        std::vector<unsigned char> bytes(Piece * CdAudio::SectorBytes);
        std::unique_lock<std::mutex> guard(lock);
        while (true)
        {
            wake.wait(guard, [&] {
                return stopping || (wanted && sectors.size() + Piece <= Ahead && first + sectors.size() < lead_out);
            });
            if (stopping) return;
            const U start = first + U(sectors.size()), count = std::min(Piece, lead_out - start);
            guard.unlock();
            cdrom_read_audio request{};
            request.addr.lba = int(start);
            request.addr_format = CDROM_LBA;
            request.nframes = int(count);
            request.buf = bytes.data();
            // A scratch is silent, as a CD player leaves it out.
            if (ioctl(device, CDROMREADAUDIO, &request)) std::fill(bytes.begin(), bytes.end(), 0);
            guard.lock();
            if (first + sectors.size() != start) continue; // played on elsewhere meanwhile
            for (U i = 0; i < count; ++i)
            {
                sectors.emplace_back();
                memcpy(sectors.back().data(), bytes.data() + i * CdAudio::SectorBytes, CdAudio::SectorBytes);
            }
        }
    }
    static void Put(unsigned char *out, U value) { for (int i = 0; i < 4; ++i) out[i] = (unsigned char)(value >> (8 * i)); }
    // The 44 bytes Windows 98 makes up for a track.
    std::array<unsigned char, 44> File(const CdAudio::Track &track) const
    {
        std::array<unsigned char, 44> out{};
        const auto time = [&](unsigned char *at, U frames) {
            at[0] = (unsigned char)(frames % 75); at[1] = (unsigned char)(frames / 75 % 60); at[2] = (unsigned char)(frames / 4500);
        };
        memcpy(&out[0], "RIFF", 4); Put(&out[4], 36); memcpy(&out[8], "CDDAfmt ", 8); Put(&out[16], 24);
        out[20] = 1; out[22] = (unsigned char)track.number;
        Put(&out[24], serial); Put(&out[28], track.start); Put(&out[32], track.length);
        time(&out[36], track.start + CdAudio::Pregap); time(&out[40], track.length);
        return out;
    }
    const CdAudio::Track *Named(const char *absolute) const
    {
        U number = 0; int end = 0;
        if (sscanf(absolute, "%*c:%*[\\/]%*5[a-zA-Z]%2u%n", &number, &end) != 1 || strcasecmp(absolute + end, ".cda") ||
            strncasecmp(absolute + end - 7, "Track", 5)) return nullptr;
        for (const auto &track : tracks) if (track.audio && track.number == number) return &track;
        return nullptr;
    }
    static void Describe(const CdAudio::Track &track, Volume::Entry &out)
    {
        out = Volume::Entry{};
        snprintf(out.name, sizeof out.name, "Track%02u.cda", track.number);
        out.attributes = 1;
        out.size = 44;
    }

  public:
    ~Disc() override
    {
        { std::lock_guard<std::mutex> guard(lock); stopping = true; }
        wake.notify_all();
        if (reader.joinable()) reader.join();
        if (device >= 0) close(device);
    }
    bool Open(const std::string &name)
    {
        path = name;
        device = open(name.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        cdrom_tochdr head{};
        if (device < 0 || ioctl(device, CDROMREADTOCHDR, &head)) return false;
        const auto entry = [&](U number, cdrom_tocentry &out) {
            out = {}; out.cdte_track = __u8(number); out.cdte_format = CDROM_LBA;
            return !ioctl(device, CDROMREADTOCENTRY, &out);
        };
        cdrom_tocentry at{}, next{};
        for (U number = head.cdth_trk0; number <= head.cdth_trk1; ++number)
        {
            if (!entry(number, at) || !entry(number == head.cdth_trk1 ? CDROM_LEADOUT : number + 1, next) ||
                next.cdte_addr.lba < at.cdte_addr.lba) return false;
            tracks.push_back({number, !(at.cdte_ctrl & CDROM_DATA_TRACK), U(at.cdte_addr.lba), U(next.cdte_addr.lba - at.cdte_addr.lba)});
            serial = serial * 31 + U(at.cdte_addr.lba);
        }
        lead_out = U(next.cdte_addr.lba);
        if (!tracks.empty()) reader = std::thread([this] { Read(); });
        return !tracks.empty();
    }

    // CdAudio::Disc
    U Tracks() const override { return U(tracks.size()); }
    bool TrackAt(U index, CdAudio::Track &out) const override
    {
        if (index >= tracks.size()) return false;
        out = tracks[index];
        return true;
    }
    U LeadOut() const override { return lead_out; }
    U ReadAudio(U lba, U count, unsigned char *out) override
    {
        std::lock_guard<std::mutex> guard(lock);
        if (!wanted || lba < first || lba > first + sectors.size()) { sectors.clear(); first = lba; wanted = true; }
        while (first < lba) { sectors.pop_front(); ++first; }
        wake.notify_all();
        if (sectors.size() < count) return Later;
        for (U i = 0; i < count; ++i) memcpy(out + i * CdAudio::SectorBytes, sectors[i].data(), CdAudio::SectorBytes);
        return count;
    }

    // Volume::Backend
    bool Find(const char *absolute, Volume::Entry &out) override
    {
        const auto *track = Named(absolute);
        if (track) Describe(*track, out);
        return track != nullptr;
    }
    bool Child(const char *directory, U index, Volume::Entry &out) override
    {
        if (strlen(directory) > 3) return false;
        for (const auto &track : tracks)
            if (track.audio && !index--) { Describe(track, out); return true; }
        return false;
    }
    U Read(const char *absolute, U offset, void *buffer, U size, U &done) override
    {
        done = 0;
        const auto *track = Named(absolute);
        if (!track) return 2;
        const auto bytes = File(*track);
        if (offset < bytes.size()) memcpy(buffer, &bytes[offset], done = std::min<U>(size, U(bytes.size()) - offset));
        return 0;
    }
    U Write(const char *, U, const void *, U, U &done) override { done = 0; return 19; }
    U Resize(const char *, U) override { return 19; }
    U Create(const char *, U, bool, Volume::Entry &) override { return 19; }
    U Remove(const char *, bool, bool) override { return 19; }
    U Rename(const char *, const char *) override { return 19; }
    U SetAttributes(const char *, U) override { return 19; }
    U SetTimes(const char *, const Files::TimeStamp *) override { return 19; }
    void Space(unsigned long long &total, unsigned long long &available) override { total = lead_out * 2048ull; available = 0; }
    const char *Label() override { return "Audio CD"; }
    bool SetLabel(const char *) override { return false; }
    U Serial() override { return serial; }
    void Flush() override {}
    const char *Description() const override { return path.c_str(); }
};
} // namespace HostCdDevice
