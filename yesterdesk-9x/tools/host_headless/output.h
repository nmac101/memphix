// SPDX-License-Identifier: GPL-2.0-or-later
// The picture in memory that neo98-headless (tools/neo98_headless.cpp) draws.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
namespace HostHeadless
{
// A picture to draw into: 0x00RRGGBB, `stride` pixels from row to row.
struct Frame
{
    uint32_t *pixels = nullptr;
    unsigned width = 0, height = 0, stride = 0;
};

// The guest picture (0x00RRGGBB, rows without gaps) in the middle of the
// frame, as large as it fits with its proportions, black around it. Returns
// where it went.
struct Placement
{
    int x = 0, y = 0, width = 0, height = 0;
    unsigned guest_width = 0, guest_height = 0;
};
inline Placement Place(unsigned gw, unsigned gh, unsigned fw, unsigned fh)
{
    Placement p;
    p.guest_width = gw; p.guest_height = gh;
    if (!gw || !gh) return p;
    p.width = int(fw); p.height = int(uint64_t(gh) * fw / gw);
    if (p.height > int(fh)) { p.height = int(fh); p.width = int(uint64_t(gw) * fh / gh); }
    p.x = (int(fw) - p.width) / 2; p.y = (int(fh) - p.height) / 2;
    return p;
}
inline void Draw(const Frame &f, const uint32_t *guest, const Placement &p)
{
    std::vector<unsigned> columns(size_t(p.width));
    for (int x = 0; x < p.width; ++x) columns[size_t(x)] = unsigned(int64_t(x) * p.guest_width / p.width);
    for (unsigned y = 0; y < f.height; ++y)
    {
        uint32_t *row = f.pixels + size_t(y) * f.stride;
        if (int(y) < p.y || int(y) >= p.y + p.height) { memset(row, 0, f.width * 4); continue; }
        const uint32_t *source = guest + size_t(int64_t(int(y) - p.y) * p.guest_height / p.height) * p.guest_width;
        if (p.x > 0) memset(row, 0, size_t(p.x) * 4);
        for (int x = 0; x < p.width; ++x) row[p.x + x] = source[columns[size_t(x)]] & 0xffffff;
        if (p.x + p.width < int(f.width)) memset(row + p.x + p.width, 0, size_t(int(f.width) - p.x - p.width) * 4);
    }
}
}
