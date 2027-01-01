// SPDX-License-Identifier: GPL-2.0-or-later
// disc-data IMAGE COPY: what Linux has to mount of the image of a CD or a floppy, as
// four lines: "cd" or "floppy", the file, the byte it starts at and how many they are.
// A loop device takes sectors of 2048 bytes side by side. Where the image has its
// data so, the file is one of the image; else COPY, which is made with them.
// The tracks with music stay out: a loop device has none (disc-audio.cpp plays them).
// Of a CD that begins with music COPY has the files that Windows shows of it. Status 1
// and the reason on stderr when it is no such image.
#include "cda_disc.h"
#include <cerrno>
namespace
{
int refuse(const std::string &why)
{
    fprintf(stderr, "%s\n", why.c_str());
    return 1;
}
bool all(int to, const unsigned char *data, size_t size)
{
    while (size)
    {
        const ssize_t n = write(to, data, size);
        if (n <= 0 && errno != EINTR) return false;
        if (n > 0) { data += n; size -= size_t(n); }
    }
    return true;
}
}
int main(int argc, char **argv)
{
    if (argc != 3) return refuse("usage: disc-data IMAGE COPY");
    const std::string image = argv[1];
    if (access(image.c_str(), R_OK)) return refuse(std::string(strerror(errno)) + ".");
    const auto kind = DiscImage::KindOf(image);
    if (kind == DiscImage::Neither) return refuse("This is not the image of a CD or a floppy.");
    DiscImage::Tracks disc;
    std::string error;
    if (!disc.OpenTracks(image, error)) return refuse(error + ".");
    const auto *track = disc.DataTrack();
    const bool music = disc.tracks[0].audio;
    if (!music && !track->length) return refuse("There are no files on this CD.");
    const auto &file = disc.files[music ? 0 : track->file];
    if (!music && (kind == DiscImage::Floppy || track->sector_bytes == 2048))
    {
        const auto size = kind == DiscImage::Floppy ? file.bytes : 2048ull * track->length;
        printf("%s\n%s\n%llu\n%llu\n", kind == DiscImage::Floppy ? "floppy" : "cd", file.path.c_str(), track->offset, size);
        return 0;
    }
    const int copy = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (copy < 0) return refuse(std::string(argv[2]) + ": " + strerror(errno) + ".");
    CdaDisc::Bytes files;
    if (music) files = CdaDisc::Image(disc);
    if (!all(copy, files.data(), files.size())) error = std::string(strerror(errno)) + ".";
    const unsigned sectors = music ? 0 : track->length;
    constexpr unsigned Most = 256;
    std::vector<unsigned char> raw(size_t(Most) * 2352), data(size_t(Most) * 2048);
    for (unsigned sector = 0; sector < sectors;)
    {
        const unsigned count = std::min(Most, sectors - sector);
        if (!disc.ReadRaw(*track, sector, raw.data(), count * track->sector_bytes, 0)) { error = "The image ends too early."; break; }
        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned char *in = raw.data() + size_t(i) * track->sector_bytes;
            memcpy(data.data() + size_t(i) * 2048, in + DiscImage::Tracks::Header(in[15]), 2048);
        }
        if (!all(copy, data.data(), size_t(count) * 2048)) { error = std::string("The files of the disc need room on the hard disk: ") + strerror(errno) + "."; break; }
        sector += count;
    }
    if (close(copy) && error.empty()) error = std::string(strerror(errno)) + ".";
    if (!error.empty())
    {
        unlink(argv[2]);
        return refuse(error);
    }
    printf("cd\n%s\n0\n%llu\n", argv[2], files.size() + 2048ull * sectors);
    return 0;
}
