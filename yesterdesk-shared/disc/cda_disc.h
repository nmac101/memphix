// SPDX-License-Identifier: GPL-2.0-or-later
// The files that Windows shows of a CD with music: Track01.cda, Track02.cda, ... A CD
// with music has no files; the CD-ROM file system of Windows makes these up, 44 bytes
// each, which say where the track is. Here they are an ISO 9660 image (ECMA-119, with
// the names of Joliet) for a loop device.
#pragma once
#include "disc_image.h"
namespace CdaDisc
{
using U = unsigned;
using Bytes = std::vector<unsigned char>;
constexpr U Sector = 2048;
inline void Put(Bytes &out, U value, U width, bool big = false)
{
    for (U i = 0; i < width; ++i) out.push_back((unsigned char)(value >> 8 * (big ? width - 1 - i : i)));
}
inline void Both(Bytes &out, U value, U width) { Put(out, value, width); Put(out, value, width, true); }
// Text filled up with spaces, for Joliet as UCS-2.
inline void Text(Bytes &out, const std::string &text, U bytes, bool wide)
{
    const size_t end = out.size() + bytes;
    for (size_t i = 0; out.size() < end; ++i)
    {
        if (wide && end - out.size() > 1) out.push_back(0);
        out.push_back((unsigned char)(i < text.size() ? text[i] : ' '));
    }
}
inline void Record(Bytes &out, const std::string &name, bool wide, U sector, U bytes, bool folder)
{
    const bool special = name.size() == 1; // the folder itself and the one above
    const U length = U(name.size()) * (wide && !special ? 2 : 1), all = 33 + length + !(length % 2);
    if (out.size() % Sector + all > Sector) out.resize((out.size() / Sector + 1) * Sector);
    Put(out, all, 2); // and no extended attributes
    Both(out, sector, 4);
    Both(out, bytes, 4);
    for (const int part : {95, 1, 1, 0, 0, 0, 0}) out.push_back((unsigned char)part); // the day that Windows gives them
    Put(out, folder ? 2 : 0, 3);
    Both(out, 1, 2);
    out.push_back((unsigned char)length);
    if (special) out.push_back((unsigned char)name[0]);
    else Text(out, name, length, wide);
    if (!(length % 2)) out.push_back(0);
}
// The number Windows gives such a CD: the starts of its tracks added up.
inline U Serial(const DiscImage::Tracks &disc)
{
    U sum = disc.tracks.size() < 3 ? disc.lead_out - disc.tracks[0].start : 0;
    for (const auto &track : disc.tracks)
    {
        const U at = track.start + 150;
        sum += at / 4500 << 16 | at / 75 % 60 << 8 | at % 75;
    }
    return sum;
}
inline Bytes File(const DiscImage::Tracks::TrackRecord &track, U serial)
{
    Bytes out;
    Text(out, "RIFF", 4, false); Put(out, 36, 4);
    Text(out, "CDDAfmt ", 8, false); Put(out, 24, 4);
    Put(out, 1, 2); Put(out, track.number, 2); Put(out, serial, 4);
    Put(out, track.start, 4); Put(out, track.length, 4);
    for (const U at : {track.start + 150, track.length}) { Put(out, at % 75, 1); Put(out, at / 75 % 60, 1); Put(out, at / 4500, 2); }
    return out;
}
inline Bytes Image(const DiscImage::Tracks &disc)
{
    std::vector<Bytes> files;
    std::vector<std::string> names;
    for (const auto &track : disc.tracks)
        if (track.audio)
        {
            char name[24];
            snprintf(name, sizeof name, "Track%02u.cda", track.number % 100);
            names.push_back(name);
            files.push_back(File(track, Serial(disc)));
        }
    // 16 empty sectors, three descriptors, the four path tables, the two folders, the files.
    constexpr U Tables = 19, Folders = Tables + 4, Room = 4;
    const U first = Folders + 2 * Room, sectors = first + U(files.size());
    Bytes out(size_t(16) * Sector);
    const auto fill = [&](U sector) { out.resize(size_t(sector) * Sector); };
    for (const bool joliet : {false, true})
    {
        Put(out, joliet ? 2 : 1, 1); Text(out, "CD001", 5, false); Put(out, 1, 2);
        Text(out, "", 32, joliet); Text(out, "Audio CD", 32, joliet); Put(out, 0, 4); Put(out, 0, 4);
        Both(out, sectors, 4);
        if (joliet) Text(out, "%/E", 3, false);
        out.resize(out.size() + (joliet ? 29 : 32));
        Both(out, 1, 2); Both(out, 1, 2); Both(out, Sector, 2); Both(out, 10, 4);
        Put(out, Tables + 2 * joliet, 4); Put(out, 0, 4); Put(out, Tables + 2 * joliet + 1, 4, true); Put(out, 0, 4);
        Record(out, std::string(1, 0), false, Folders + Room * joliet, Room * Sector, true);
        Text(out, "", 623, joliet);
        for (int i = 0; i < 4; ++i) { Text(out, "0000000000000000", 16, false); out.push_back(0); } // no dates
        Put(out, 1, 1);
        fill(17 + joliet);
    }
    Put(out, 255, 1); Text(out, "CD001", 5, false); Put(out, 1, 1);
    for (const bool joliet : {false, true})
        for (const bool big : {false, true})
        {
            fill(Tables + 2 * joliet + big);
            Put(out, 1, 2); Put(out, Folders + Room * joliet, 4, big); Put(out, 1, 2, big); Put(out, 0, 2);
        }
    for (const bool joliet : {false, true})
    {
        fill(Folders + Room * joliet);
        Bytes folder;
        for (const char name : {0, 1}) Record(folder, std::string(1, name), false, Folders + Room * joliet, Room * Sector, true);
        for (size_t i = 0; i < files.size(); ++i)
        {
            std::string name = names[i] + ";1";
            if (!joliet) for (char &c : name) c = (char)toupper(c);
            Record(folder, name, joliet, first + U(i), U(files[i].size()), false);
        }
        out.insert(out.end(), folder.begin(), folder.end());
    }
    for (size_t i = 0; i < files.size(); ++i)
    {
        fill(first + U(i));
        out.insert(out.end(), files[i].begin(), files[i].end());
    }
    fill(sectors);
    return out;
}
} // namespace CdaDisc
