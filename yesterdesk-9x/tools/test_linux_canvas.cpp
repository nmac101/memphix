// SPDX-License-Identifier: GPL-2.0-or-later
// Every picture the window gets in parts is the picture of Windows.
#include "host_canvas_linux.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
int main()
{
    LinuxCanvas::Changes changes;
    int w = 37, h = 23;
    std::vector<uint32_t> picture(size_t(w) * h), window(picture.size(), ~0u);
    const auto show = [&] {
        const SDL_Rect part = changes.Next(picture.data(), w, h, {0, 0, w, h});
        for (int y = part.y; y < part.y + part.h; ++y)
            for (int x = part.x; x < part.x + part.w; ++x) window[size_t(y) * w + x] = picture[size_t(y) * w + x];
        if (window != picture) { puts("the window differs from the picture"); exit(1); }
        return part;
    };
    if (show().w != w) return 1;
    if (show().h) { puts("an unchanged picture was drawn"); return 1; }
    picture[5 * w + 7] = 1; picture[9 * w + 3] = 2;
    const SDL_Rect part = show();
    if (part.x != 3 || part.y != 5 || part.w != 5 || part.h != 5) { puts("wrong part"); return 1; }
    srand(1);
    for (int round = 0; round < 20000; ++round)
    {
        for (int n = rand() % 5; n; --n) picture[size_t(rand()) % picture.size()] = unsigned(rand() % 3);
        show();
    }
    w = 23; h = 37;
    if (show().w != w) return 1;
    changes.Forget();
    if (show().h != h) return 1;
    puts("Linux canvas: ok");
    // Only the rows said to be written are looked at, but all of another buffer.
    {
        LinuxCanvas::Changes c;
        std::vector<uint32_t> a(8 * 8), b(8 * 8);
        c.Next(a.data(), 8, 8, {0, 0, 8, 8});
        a[2 * 8 + 3] = 1; a[6 * 8 + 5] = 1;
        SDL_Rect r = c.Next(a.data(), 8, 8, {0, 2, 8, 3});
        assert(r.x == 3 && r.y == 2 && r.w == 1 && r.h == 1);
        r = c.Next(a.data(), 8, 8, {0, 0, 8, 0});
        assert(!r.h);
        r = c.Next(a.data(), 8, 8, {0, 5, 8, 0x7fffffff});
        assert(r.x == 5 && r.y == 6 && r.w == 1 && r.h == 1);
        a[8 * 5 + 1] ^= 1; a[8 * 5 + 6] ^= 1; // of the columns told only
        r = c.Next(a.data(), 8, 8, {4, 0, 8, 8});
        assert(r.x == 6 && r.y == 5 && r.w == 1 && r.h == 1);
        r = c.Next(a.data(), 8, 8, {0, 0, 8, 8});
        assert(r.x == 1 && r.y == 5 && r.w == 1 && r.h == 1);
        r = c.Next(b.data(), 8, 8, {0, 0, 8, 0});
        assert(r.x == 1 && r.y == 2 && r.w == 6 && r.h == 5);
    }
    // The window's own picture, with longer rows, is the last one.
    {
        LinuxCanvas::Changes c;
        std::vector<uint32_t> a(8 * 8, 1), shown(11 * 8, 9);
        for (int round = 0; round < 500; ++round)
        {
            c.Next(a.data(), 8, 8, {0, 0, 8, 8}, shown.data(), 11);
            for (int y = 0; y < 8; ++y)
            {
                assert(!memcmp(&shown[y * 11], &a[y * 8], 32));
                assert(shown[y * 11 + 8] == 9);
            }
            for (int n = rand() % 4; n; --n) a[size_t(rand()) % 64] = unsigned(rand() % 3);
        }
    }
}
