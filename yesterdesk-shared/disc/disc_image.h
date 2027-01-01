// SPDX-License-Identifier: GPL-2.0-or-later
// The files that hold a CD or a floppy, and where the tracks of a CD lie in them:
// both parts of YesterDesk put these in a drive.
// The image is described by a CUE sheet, the usual companion of a CD image:
// FILE "GAME.ISO" BINARY
// TRACK 01 MODE1/2048
// INDEX 01 00:00:00
// FILE "MUSIC.BIN" BINARY
// TRACK 02 AUDIO
// INDEX 01 00:00:00
// A FILE may carry several tracks (one BIN for the whole disc), the data track
// may be MODE1/2048 (an ISO), MODE1/2352 or MODE2/2352 (raw sectors), and an
// audio track is raw 2352-byte sectors of 16-bit little-endian stereo at
// 44100 Hz. PREGAP and INDEX 00 are read the way a burner reads them: they lie
// between two tracks on the disc and the audio of INDEX 01 is the track. A
// plain ISO file without a CUE sheet is a disc with one data track.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
namespace DiscImage
{
using U = unsigned;
inline const char *Extension(const std::string &path)
{
    return path.size() > 4 ? path.c_str() + path.size() - 4 : "";
}
inline bool IsImage(const std::string &path, bool include_iso = true)
{
    const char *ext = Extension(path);
    return !strcasecmp(ext, ".cue") || !strcasecmp(ext, ".nrg") || (include_iso && !strcasecmp(ext, ".iso"));
}
// The names of what goes into a drive.
inline bool IsMedium(const std::string &path)
{
    const char *name = Extension(path);
    return IsImage(path) || !strcasecmp(name, ".img") || !strcasecmp(name, ".ima") || !strcasecmp(name, ".flp") || !strcasecmp(name, ".vfd");
}
enum Kind { Neither, Cd, Floppy };
// By what is in it: an .img is either.
inline Kind KindOf(const std::string &path)
{
    if (IsImage(path)) return Cd;
    Kind kind = Neither;
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    struct stat status{};
    char mark[5] = {};
    if (file < 0) return Neither;
    if (pread(file, mark, 5, 32769) == 5 && !memcmp(mark, "CD001", 5)) kind = Cd;
    else if (!fstat(file, &status) && status.st_size >= 163840 && status.st_size <= 2949120 && !(status.st_size % 512)) kind = Floppy;
    close(file);
    return kind;
}
class Tracks
{
  public:
    Tracks() = default;
    Tracks(const Tracks &) = delete;
    Tracks &operator=(const Tracks &) = delete;
    ~Tracks()
    {
        for (auto &file : files)
            if (file.handle >= 0)
                close(file.handle);
    }
    // Opens a CUE sheet, ISO or Nero NRG image. False with a reason in `error`.
    bool OpenTracks(const std::string &text, std::string &error)
    {
        const char *ext = Extension(text);
        if (!strcasecmp(ext, ".cue"))
        {
            if (!ParseCue(text, error))
                return false;
        }
        else if (!AddFile(text))
            return Fail(error, "cannot open " + text);
        else if (!strcasecmp(ext, ".nrg"))
        {
            if (!ParseNrg(error))
                return false;
        }
        else
            tracks.push_back({1, false, 0, 0, 0, 0, 2048});
        return Place(error);
    }
    struct File
    {
        std::string path;
        int handle = -1;
        unsigned long long bytes = 0;
    };
    struct TrackRecord
    {
        U number = 0;
        bool audio = false;
        U start = 0, length = 0; // on the disc
        U file = 0;
        unsigned long long offset = 0; // byte of INDEX 01 in the file
        U sector_bytes = 2352;
        U pregap = 0;                  // PREGAP sectors, not in the file
        U index0 = ~0u, index1 = 0;    // frames from the start of the FILE
    };
    std::vector<File> files;
    std::vector<TrackRecord> tracks;
    U lead_out = 0;

    static bool Fail(std::string &error, const std::string &text)
    {
        error = text;
        return false;
    }
    bool AddFile(const std::string &path)
    {
        File file;
        file.path = path;
        file.handle = open(path.c_str(), O_RDONLY);
        if (file.handle < 0)
            return false;
        const off_t end = lseek(file.handle, 0, SEEK_END);
        file.bytes = end < 0 ? 0 : (unsigned long long)end;
        files.push_back(file);
        return true;
    }
    // Nero stores big-endian byte ranges in a chunk list after the disc.
    // NERO and NER5 point to that list with 32 and 64 bits respectively.
    static unsigned long long Big(const unsigned char *p, U width)
    {
        unsigned long long value = 0;
        while (width--)
            value = (value << 8) | *p++;
        return value;
    }
    bool ParseNrg(std::string &error)
    {
        const auto &file = files.back();
        unsigned char buf[42];
        auto read = [&](unsigned long long at, U count) {
            return pread(file.handle, buf, count, off_t(at)) == ssize_t(count);
        };
        if (file.bytes < 12 || !read(file.bytes - 12, 12))
            return Fail(error, "missing NRG footer");
        const bool wide = !memcmp(buf, "NER5", 4);
        if (!wide && memcmp(buf + 4, "NERO", 4))
            return Fail(error, "invalid NRG footer");
        const auto footer = file.bytes - (wide ? 12 : 8);
        const auto metadata = wide ? Big(buf + 4, 8) : Big(buf + 8, 4);
        auto at = metadata;
        unsigned long long previous_end = 0;
        while (at <= footer && footer - at >= 8 && read(at, 8))
        {
            at += 8;
            U size = U(Big(buf + 4, 4));
            if (size > footer - at)
                return Fail(error, "truncated NRG chunk");
            if (!memcmp(buf, "END!", 4))
                return (!size && !tracks.empty()) || Fail(error, "invalid or empty NRG track list");
            const bool dao = !memcmp(buf, "DAOI", 4) || !memcmp(buf, "DAOX", 4);
            if (!dao && memcmp(buf, "ETNF", 4) && memcmp(buf, "ETN2", 4))
            {
                at += size;
                continue;
            }
            const U width = buf[3] == 'X' || buf[3] == '2' ? 8 : 4;
            const U stride = dao ? 18 + 3 * width : (width == 8 ? 32 : 20);
            if (dao)
            {
                if (size < 22 || !read(at, 22) || !buf[20] || buf[21] < buf[20] ||
                    size != 22 + U(buf[21] - buf[20] + 1) * stride)
                    return Fail(error, "invalid NRG DAO header");
                at += 22;
                size -= 22;
            }
            if (!size || size % stride || size / stride > 99 - tracks.size())
                return Fail(error, "invalid NRG track table size");
            for (; size; size -= stride, at += stride)
            {
                if (!read(at, stride))
                    return Fail(error, "truncated NRG track");
                TrackRecord t;
                t.number = U(tracks.size()) + 1;
                const U mode = dao ? buf[14] : buf[2 * width + 3];
                t.audio = mode == 7;
                if (mode == 0 || mode == 2)
                    t.sector_bytes = 2048;
                else if (mode != 5 && mode != 6 && !t.audio)
                    return Fail(error, "unsupported NRG track mode " + std::to_string(mode));
                // TAO omits the two-second pregap. DAO stores it between
                // INDEX 00 and INDEX 01. The first pregap precedes LBA zero.
                unsigned long long gap = 150;
                const auto *range = dao ? buf + 18 + width : buf;
                t.offset = Big(range, width);
                auto end = Big(range + width, width);
                if (dao)
                {
                    const auto index0 = Big(buf + 18, width);
                    if (Big(buf + 12, 2) != t.sector_bytes || index0 < previous_end || index0 > t.offset ||
                        (t.offset - index0) % t.sector_bytes)
                        return Fail(error, "invalid NRG sector size or pregap");
                    gap = (t.offset - index0) / t.sector_bytes;
                }
                else
                    end += t.offset; // TAO stores a length instead of an end offset.
                if (t.offset < previous_end || end <= t.offset || end > metadata ||
                    (end - t.offset) % t.sector_bytes)
                    return Fail(error, "invalid NRG track range");
                const auto sectors = (end - t.offset) / t.sector_bytes;
                if (gap > ~0u || sectors > ~0u)
                    return Fail(error, "NRG track too long");
                t.pregap = U(gap);
                t.length = U(sectors);
                tracks.push_back(t);
                previous_end = end;
            }
        }
        return Fail(error, "invalid or unterminated NRG metadata");
    }
    static U Msf(const char *text)
    {
        unsigned m = 0, s = 0, f = 0;
        sscanf(text, "%u:%u:%u", &m, &s, &f);
        return (m * 60 + s) * 75 + f;
    }
    bool ParseCue(const std::string &path, std::string &error)
    {
        FILE *cue = fopen(path.c_str(), "r");
        if (!cue)
            return Fail(error, "cannot open " + path);
        std::string folder = path;
        const auto slash = folder.rfind('/');
        folder = slash == std::string::npos ? std::string() : folder.substr(0, slash + 1);
        char line[512];
        bool ok = true;
        while (ok && fgets(line, sizeof line, cue))
        {
            char word[32] = {};
            if (sscanf(line, " %31s", word) != 1)
                continue;
            if (!strcasecmp(word, "FILE"))
            {
                const char *open = strchr(line, '"'), *close = open ? strchr(open + 1, '"') : nullptr;
                std::string name;
                if (open && close)
                    name.assign(open + 1, close);
                else
                {
                    char bare[400] = {};
                    sscanf(line, " %*s %399s", bare);
                    name = bare;
                }
                if (!AddFile(name[0] == '/' ? name : folder + name))
                    ok = Fail(error, "cannot open " + name);
            }
            else if (!strcasecmp(word, "TRACK"))
            {
                unsigned number = 0;
                char mode[32] = {};
                sscanf(line, " %*s %u %31s", &number, mode);
                if (files.empty())
                    ok = Fail(error, "TRACK before FILE");
                TrackRecord t;
                t.number = number;
                t.file = U(files.size() - 1);
                t.audio = !strcasecmp(mode, "AUDIO");
                t.sector_bytes = !strcasecmp(mode, "MODE1/2048") ? 2048 : 2352;
                if (!t.audio && strncasecmp(mode, "MODE1/", 6) && strncasecmp(mode, "MODE2/", 6))
                    ok = Fail(error, std::string("track mode ") + mode + " is not read");
                tracks.push_back(t);
            }
            else if (!strcasecmp(word, "INDEX") && !tracks.empty())
            {
                unsigned index = 0;
                char at[32] = {};
                sscanf(line, " %*s %u %31s", &index, at);
                if (index == 0)
                    tracks.back().index0 = Msf(at);
                else if (index == 1)
                    tracks.back().index1 = Msf(at);
            }
            else if (!strcasecmp(word, "PREGAP") && !tracks.empty())
            {
                char at[32] = {};
                sscanf(line, " %*s %31s", at);
                tracks.back().pregap = Msf(at);
            }
        }
        fclose(cue);
        if (ok && tracks.empty())
            ok = Fail(error, "the CUE sheet has no track");
        return ok;
    }
    // NRG supplies byte ranges directly. CUE and ISO run to the next
    // track in the same file or to the end of the file.
    bool Place(std::string &error)
    {
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            auto &t = tracks[i];
            if (!t.length)
            {
                const auto &file = files[t.file];
                t.offset = (unsigned long long)t.index1 * t.sector_bytes;
                unsigned long long end = file.bytes;
                if (i + 1 < tracks.size() && tracks[i + 1].file == t.file)
                {
                    const auto &next = tracks[i + 1];
                    end = (unsigned long long)(next.index0 != ~0u ? next.index0 : next.index1) * t.sector_bytes;
                }
                if (end < t.offset)
                    return Fail(error, "track " + std::to_string(t.number) + " ends before it starts");
                t.length = U((end - t.offset) / t.sector_bytes);
                if (t.index0 < t.index1)
                    t.pregap += t.index1 - t.index0;
            }
            const unsigned long long start = i ? (unsigned long long)lead_out + t.pregap : 0;
            if (start + t.length > ~0u)
                return Fail(error, "disc too long");
            t.start = U(start);
            lead_out = t.start + t.length;
        }
        return true;
    }
    const TrackRecord *TrackOf(U lba) const
    {
        for (const auto &t : tracks)
            if (lba >= t.start && lba < t.start + t.length)
                return &t;
        return nullptr;
    }
    // Raw sectors of music, up to the first that is none. Answers how many.
    U ReadAudio(U lba, U sectors, unsigned char *out) const
    {
        U done = 0;
        for (; done < sectors; ++done)
        {
            const TrackRecord *t = TrackOf(lba + done);
            if (!t || !t->audio || !ReadRaw(*t, lba + done - t->start, out + done * 2352, 2352, 0))
                break;
        }
        return done;
    }
    bool ReadRaw(const TrackRecord &t, U sector, unsigned char *out, U bytes, U inside) const
    {
        const auto &file = files[t.file];
        const unsigned long long at = t.offset + (unsigned long long)sector * t.sector_bytes + inside;
        return pread(file.handle, out, bytes, off_t(at)) == ssize_t(bytes);
    }
    const TrackRecord *DataTrack() const
    {
        for (const auto &track : tracks)
            if (!track.audio)
                return &track;
        return nullptr;
    }
    // Where the 2048 user bytes start in a raw sector of this mode: behind the
    // 16-byte header of MODE1, the 24-byte header of MODE2 form 1.
    static U Header(unsigned char mode) { return mode == 2 ? 24 : 16; }
    bool ReadData(U sector, unsigned char *out, U inside, U bytes) const
    {
        const auto *t = DataTrack();
        if (!t || sector >= t->length)
            return false;
        U header = 0;
        if (t->sector_bytes == 2352)
        {
            unsigned char mode = 1;
            if (!ReadRaw(*t, sector, &mode, 1, 15))
                return false;
            header = Header(mode);
        }
        return ReadRaw(*t, sector, out, bytes, header + inside);
    }
};
} // namespace DiscImage
