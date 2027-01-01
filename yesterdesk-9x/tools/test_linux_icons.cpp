// SPDX-License-Identifier: GPL-2.0-or-later
// A logo drawn as Windows 9x would, and icons read from damaged programs.
//     python3 tools/test_linux_folder.py
#include "host_icons_linux.h"
#undef NDEBUG
#include <cassert>
using namespace LinuxIcons;
int main(int, char **folder)
{
    // A red disc with soft edges and an empty border.
    Picture disc = Picture::Blank(64, 64);
    for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x)
    {
        const int far = (x - 32) * (x - 32) + (y - 32) * (y - 32);
        disc.To(x, y) = far < 400 ? 0xffe03020u : far < 440 ? 0x40e03020u : 0;
    }
    for (const int size : {16, 32, 48})
    {
        const Picture icon = Retro(disc.Made().get(), size);
        int top = size;
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x)
        {
            const unsigned c = icon.At(x, y);
            assert(c >> 24 == 0 || c >> 24 == 255);
            if (c) top = std::min(top, y);
        }
        assert(top == 0);                                       // fills the icon
        assert(icon.At(size / 2, size - 1) == 0xff000000u);     // black below
        assert((icon.At(0, size / 2) >> 16 & 255) > 40);        // its own hue at the left
        assert(Picture::From(Drawn(icon.Made(), size).get()).argb == icon.argb); // only once
    }
    // An empty picture, and a 16-bit program with an icon cut at every length.
    assert(Retro(Picture::Blank(8, 8).Made().get(), 16).argb == Picture::Blank(16, 16).argb);
    std::string file(0x200, '\0');
    const auto put = [&](size_t at, unsigned value, int bytes) { while (bytes--) { file[at++] = char(value); value >>= 8; } };
    put(0, 0x5a4d, 2); put(0x3c, 0x40, 4); put(0x40, 0x454e, 2); put(0x64, 0x40, 2);
    put(0x80, 0, 2); // resources of 1-byte units
    put(0x82, 0x8003, 2); put(0x84, 1, 2); put(0x8a, 0x100, 2); put(0x8c, 0x100, 2); put(0x90, 0x8001, 2);
    put(0x96, 0x800e, 2); put(0x98, 1, 2); put(0x9e, 0xc0, 2); put(0xa0, 20, 2); put(0xa4, 0x8001, 2);
    put(0xc4, 1, 2); put(0xd2, 1, 2);
    put(0x100, 40, 4); put(0x104, 16, 4); put(0x108, 32, 4); put(0x10e, 1, 2); put(0x12c, 0xff0000, 4);
    for (int i = 0; i < 64; ++i) put(0x130 + i, 0xff, 1); // all of the second colour, no mask
    const fs::path path = fs::path(folder[1]) / "ICON.EXE";
    for (size_t length = 0; length <= file.size(); ++length)
    {
        std::ofstream(path, std::ios::binary).write(file.data(), std::streamsize(length));
        Picture icon;
        const bool read = Program(path).Icon(0, 16, icon);
        if (length == file.size()) assert(read && icon.At(3, 3) == 0xffff0000u);
    }
    puts("Linux icons: ok");
}
