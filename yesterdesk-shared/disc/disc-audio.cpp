// SPDX-License-Identifier: GPL-2.0-or-later
// disc-audio DEVICE: the sound side of the CD-ROM drive that DEVICE, the loop device of
// a CD image, is in Windows. Wine's mountmgr.sys starts it with the first request about
// tracks or sound (patch mountmgr-disc-image-audio) and has the other end of the socket
// that is its standard input. What the requests and the answers are is Microsoft's
// documentation of ntddcdrm.h. Each is sent as it came:
//
//   request: the code, the bytes given, the bytes there is room for; then those given
//   answer:  the NTSTATUS, the bytes that follow; then those
//
// iso-mount says in $XDG_RUNTIME_DIR/yesterdesk-nt-cd which image the device has. Status
// 1 when it has none; else this goes on in the background until the socket closes, which
// an eject does. It plays through PulseAudio (or PipeWire) and sleeps while nothing plays.
#include "disc_image.h"
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <pulse/simple.h>
#include <sys/socket.h>
#include <thread>
namespace
{
using U = unsigned;
using Bytes = std::vector<unsigned char>;
using Clock = std::chrono::steady_clock;
constexpr U Raw = 2352, PerSecond = 75, Pregap = 150;
constexpr U Step = 5, Ahead = 20; // sectors written at once, and kept in the sound server
constexpr size_t MostBytes = 16 << 20;
enum Status : uint32_t
{
    Success = 0, InvalidParameter = 0xC000000D, InvalidRequest = 0xC0000010, TooSmall = 0xC0000023,
    NotSupported = 0xC00000BB, IoError = 0xC0000185
};
constexpr uint32_t Code(U device, U function, U method, U access) { return device << 16 | access << 14 | function << 2 | method; }
constexpr uint32_t CdRom(U function, U method = 0, U access = 1) { return Code(2, function, method, access); }
enum Request : uint32_t
{
    ReadToc = CdRom(0), Seek = CdRom(1), Stop = CdRom(2), Pause = CdRom(3), Resume = CdRom(4), GetVolume = CdRom(5),
    Play = CdRom(6), SetVolume = CdRom(10), ReadQ = CdRom(11), GetControl = CdRom(13), RawRead = CdRom(15, 2),
    DiskType = CdRom(16, 0, 0), CdGeometry = CdRom(19), DiskGeometry = Code(7, 0, 0, 0)
};
enum Mode : unsigned char { Playing = 0x11, Paused = 0x12, Complete = 0x13, Idle = 0x15 };

DiscImage::Tracks disc;
std::mutex lock;
std::condition_variable changed;
// Under the lock. `turn` counts the orders, so that the player notices a new one.
Mode mode = Idle;
U turn = 0, position = 0, end = 0;
U written = 0;          // while it plays, `position` was heard at `when`
Clock::time_point when;
unsigned char volume[4] = {255, 255, 255, 255};

// Sectors of sound, silent where the disc has none. Whether all could be read.
bool Sound(U lba, U sectors, unsigned char *out)
{
    bool all = true;
    for (U done = 0; done < sectors;)
    {
        done += disc.ReadAudio(lba + done, sectors - done, out + done * Raw);
        if (done == sectors) break;
        all &= !disc.TrackOf(lba + done); // the gap before a track is silent
        memset(out + done++ * Raw, 0, Raw);
    }
    return all;
}
U Position()
{
    if (mode != Playing) return position;
    const auto heard = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - when).count() * PerSecond / 1000;
    return U(std::min<unsigned long long>(written, position + (unsigned long long)heard));
}
void Order(Mode next, U at)
{
    position = written = at;
    when = Clock::now();
    mode = next;
    ++turn;
    changed.notify_one();
}
void Player()
{
    std::vector<int16_t> sound(Step * Raw / 2);
    const pa_sample_spec format = {PA_SAMPLE_S16LE, 44100, 2};
    const pa_buffer_attr buffer = {~0u, Ahead * Raw, Step * Raw, ~0u, ~0u};
    std::unique_lock<std::mutex> hold(lock);
    for (;;)
    {
        changed.wait(hold, [] { return mode == Playing; });
        const U mine = turn;
        const auto other = [&] { return turn != mine; };
        hold.unlock();
        pa_simple *out = pa_simple_new(nullptr, "CD Audio", PA_STREAM_PLAYBACK, nullptr, "CD Audio", &format, nullptr, &buffer, nullptr);
        hold.lock();
        while (!other())
        {
            const U at = written, count = std::min(Step, end - at);
            const int left = volume[0], right = volume[1];
            hold.unlock();
            unsigned long long late = 0;
            if (count)
            {
                Sound(at, count, reinterpret_cast<unsigned char *>(sound.data()));
                if (left != 255 || right != 255)
                    for (U i = 0; i < count * Raw / 2; i += 2)
                    {
                        sound[i] = int16_t(sound[i] * left / 255);
                        sound[i + 1] = int16_t(sound[i + 1] * right / 255);
                    }
                if (out && pa_simple_write(out, sound.data(), count * Raw, nullptr)) { pa_simple_free(out); out = nullptr; }
            }
            if (out) late = pa_simple_get_latency(out, nullptr);
            hold.lock();
            if (other()) break;
            written = at + count;
            // Without a sound server the disc turns all the same.
            const U heard = written - std::min<unsigned long long>(written - position, out ? late * PerSecond / 1000000 : count);
            position = std::max(Position(), heard);
            when = Clock::now();
            if (out && count) continue;
            if (!changed.wait_for(hold, std::chrono::microseconds(out ? late : count * 1000000ull / PerSecond), other) && !count)
                Order(Complete, end);
        }
        const bool over = mode == Complete;
        hold.unlock();
        if (out)
        {
            if (!over) pa_simple_flush(out, nullptr);
            pa_simple_free(out);
        }
        hold.lock();
    }
}

void Msf(unsigned char *out, U frames) // four bytes, the first empty
{
    out[0] = 0;
    out[1] = (unsigned char)(frames / 4500);
    out[2] = (unsigned char)(frames / 75 % 60);
    out[3] = (unsigned char)(frames % 75);
}
U Lba(const unsigned char *msf) { return std::max((msf[0] * 60u + msf[1]) * 75 + msf[2], Pregap) - Pregap; }
U Le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | U(p[3]) << 24; }

// The answer to one request, in `out`, which starts as long as there is room.
Status Answer(uint32_t code, const Bytes &in, Bytes &out)
{
    const size_t room = out.size();
    const auto reply = [&](const Bytes &data) { out = data; out.resize(std::min(room, data.size())); return Success; };
    const std::lock_guard<std::mutex> hold(lock);
    switch (code)
    {
    case ReadToc:
    {
        Bytes toc(4 + 8 * (disc.tracks.size() + 1));
        toc[0] = (unsigned char)((toc.size() - 2) >> 8);
        toc[1] = (unsigned char)(toc.size() - 2);
        toc[2] = (unsigned char)disc.tracks.front().number;
        toc[3] = (unsigned char)disc.tracks.back().number;
        unsigned char *entry = &toc[4];
        for (const auto &track : disc.tracks)
        {
            entry[1] = track.audio ? 0x10 : 0x14;
            entry[2] = (unsigned char)track.number;
            Msf(entry + 4, track.start + Pregap);
            entry += 8;
        }
        entry[1] = entry[-7];
        entry[2] = 0xAA;
        Msf(entry + 4, disc.lead_out + Pregap);
        return room < 4 ? TooSmall : reply(toc);
    }
    case ReadQ:
    {
        if (in.empty()) return InvalidParameter;
        Bytes q(in[0] == 1 ? 16 : 24); // a position, else a catalog number or ISRC: no image has those
        if (in[0] < 1 || in[0] > 3) return InvalidParameter;
        if (room < q.size()) return TooSmall;
        q[1] = mode;
        q[3] = (unsigned char)(q.size() - 4);
        q[4] = in[0];
        if (in[0] == 3 && in.size() > 1) q[6] = in[1];
        if (in[0] != 1) return reply(q);
        const U at = Position();
        const auto *track = &disc.tracks[0];
        for (const auto &next : disc.tracks)
            if (next.start <= at) track = &next;
        q[5] = track->audio ? 0x10 : 0x14;
        q[6] = (unsigned char)track->number;
        q[7] = 1;
        Msf(&q[8], at + Pregap);
        Msf(&q[12], at - track->start);
        return reply(q);
    }
    case Play:
    {
        if (in.size() < 6) return InvalidParameter;
        const U from = Lba(&in[0]), to = std::min(Lba(&in[3]), disc.lead_out);
        const auto *track = disc.TrackOf(from);
        if (from > to || from >= disc.lead_out || (track && !track->audio)) return InvalidRequest;
        end = to;
        Order(Playing, from);
        return reply({});
    }
    case Seek:
        if (in.size() < 3) return InvalidParameter;
        if (Lba(&in[0]) >= disc.lead_out) return InvalidRequest;
        Order(Idle, Lba(&in[0]));
        return reply({});
    case Stop:
        Order(Idle, Position());
        return reply({});
    case Pause:
        if (mode != Playing && mode != Paused) return InvalidRequest;
        Order(Paused, Position());
        return reply({});
    case Resume:
        if (mode != Playing && mode != Paused) return InvalidRequest;
        if (mode == Paused) Order(Playing, position);
        return reply({});
    case GetVolume:
        return room < 4 ? TooSmall : reply(Bytes(volume, volume + 4));
    case SetVolume:
        if (in.size() < 4) return InvalidParameter;
        memcpy(volume, in.data(), 4);
        return reply({});
    case GetControl:
        return reply({0, 0, PerSecond, 0});
    case DiskType:
    {
        unsigned char kinds = 0;
        for (const auto &track : disc.tracks) kinds |= track.audio ? 1 : 2;
        return room < 4 ? TooSmall : reply({kinds, 0, 0, 0});
    }
    case CdGeometry:
    case DiskGeometry:
    {
        // 64 tracks to a cylinder and 32 sectors to a track, as Windows says of every CD.
        const U cylinders = disc.lead_out / (64 * 32);
        Bytes geometry;
        for (const U value : {cylinders, 0u, 11u /* RemovableMedia */, 64u, 32u, 2048u})
            for (U i = 0; i < 4; ++i) geometry.push_back((unsigned char)(value >> 8 * i));
        return room < geometry.size() ? TooSmall : reply(geometry);
    }
    case RawRead:
    {
        if (in.size() < 16) return InvalidParameter;
        const unsigned long long lba = (Le32(&in[0]) | (unsigned long long)Le32(&in[4]) << 32) / 2048;
        const U sectors = Le32(&in[8]);
        if (Le32(&in[12]) != 2 /* CDDA */ || lba + sectors > disc.lead_out) return InvalidRequest;
        if (room / Raw < sectors) return TooSmall;
        out.resize(size_t(sectors) * Raw);
        return Sound(U(lba), sectors, out.data()) ? Success : IoError;
    }
    default:
        return NotSupported;
    }
}

bool Receive(void *data, size_t size)
{
    return !size || recv(0, data, size, MSG_WAITALL) == ssize_t(size);
}
bool Send(const void *data, size_t size)
{
    return !size || send(0, data, size, MSG_NOSIGNAL) == ssize_t(size);
}
std::string Line(const std::string &path)
{
    std::string line;
    std::ifstream file(path);
    std::getline(file, line);
    return line;
}
// The image of `device`: what iso-mount noted, if the device still has the same file; else that file.
std::string ImageOf(const std::string &device)
{
    const char *blocks = getenv("YESTERDESK_NT_SYS_BLOCK"), *runtime = getenv("XDG_RUNTIME_DIR");
    const std::string file = Line((blocks ? blocks : "/sys/block") + device.substr(device.rfind('/')) + "/loop/backing_file");
    std::ifstream record(std::string(runtime ? runtime : "") + "/yesterdesk-nt-cd");
    std::string its_device, its_file, image;
    std::getline(record, its_device);
    std::getline(record, its_file);
    std::getline(record, image, '\0');
    return its_device == device && !file.empty() && (file == its_file || file == its_file + " (deleted)") ? image : file;
}
} // namespace
int main(int argc, char **argv)
{
    std::string error;
    if (argc != 2 || argv[1][0] != '/')
    {
        fputs("usage: disc-audio DEVICE\n", stderr);
        return 1;
    }
    if (!disc.OpenTracks(ImageOf(argv[1]), error))
    {
        fprintf(stderr, "disc-audio: %s: %s\n", argv[1], error.c_str());
        return 1;
    }
    // Not in a folder that an eject has to unmount.
    if (const pid_t child = chdir("/") ? -1 : fork()) return child < 0;
    std::thread(Player).detach();
    for (;;)
    {
        uint32_t request[3];
        if (!Receive(request, sizeof request) || request[1] > MostBytes) _exit(0);
        Bytes in(request[1]), out(std::min<size_t>(request[2], MostBytes));
        if (!Receive(in.data(), in.size())) _exit(0);
        const Status status = Answer(request[0], in, out);
        if (status) out.clear();
        const uint32_t answer[2] = {status, uint32_t(out.size())};
        if (!Send(answer, sizeof answer) || !Send(out.data(), out.size())) _exit(0);
    }
}
