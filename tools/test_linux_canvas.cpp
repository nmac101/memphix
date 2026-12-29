// SPDX-License-Identifier: GPL-2.0-or-later
// Every picture the window gets in parts is the picture of Windows.
#include "host_canvas_linux.h"
#include <cstdio>
#include <cstdlib>
int main()
{
    LinuxCanvas::Changes changes;
    int w = 37, h = 23;
    std::vector<uint32_t> picture(size_t(w) * h), window(picture.size(), ~0u);
    const auto show = [&] {
        const SDL_Rect part = changes.Next(picture.data(), w, h);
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
}
