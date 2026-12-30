// SPDX-License-Identifier: GPL-2.0-or-later
// The picture of a desktop session on its window: only what changed is drawn,
// and X copies it.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
namespace LinuxCanvas
{
// The smallest rectangle around the pixels that differ from the last picture.
// Only rows top to bottom can, when it is the same buffer again. The last
// picture is that of `window` when it keeps one, with `pitch` pixels a row.
struct Changes
{
    std::vector<uint32_t> last;
    int width = 0, height = 0;
    const uint32_t *source = nullptr;
    uint32_t *target = nullptr;
    bool known = false;
    void Forget() { known = false; }
    SDL_Rect Next(const uint32_t *pixels, int w, int h, int top, int bottom, uint32_t *window = nullptr, size_t pitch = 0)
    {
        if (pixels != source) { top = 0; bottom = h; source = pixels; }
        const size_t row = size_t(w), bytes = row * 4;
        if (!window) { last.resize(row * h); window = last.data(); pitch = row; }
        if (window != target || w != width || h != height) known = false;
        target = window; width = w; height = h;
        if (!known)
        {
            for (int y = 0; y < h; ++y) memcpy(window + y * pitch, pixels + y * row, bytes);
            known = true;
            return {0, 0, w, h};
        }
        top = std::max(top, 0); bottom = std::min(bottom, h);
        int left = w, right = 0;
        while (top < bottom && !memcmp(window + top * pitch, pixels + top * row, bytes)) ++top;
        while (bottom > top && !memcmp(window + (bottom - 1) * pitch, pixels + (bottom - 1) * row, bytes)) --bottom;
        for (int y = top; y < bottom; ++y)
        {
            uint32_t *a = window + y * pitch; const uint32_t *b = pixels + y * row;
            int x = 0, end = w;
            while (x < w && a[x] == b[x]) ++x;
            if (x == w) continue;
            while (a[end - 1] == b[end - 1]) --end;
            left = std::min(left, x); right = std::max(right, end);
            memcpy(a + x, b + x, size_t(end - x) * 4);
        }
        return top >= bottom ? SDL_Rect{} : SDL_Rect{left, top, right - left, bottom - top};
    }
};
// What the window shows, when the picture can go straight to it.
inline SDL_Surface *Surface(SDL_Window *window, int width, int height)
{
    SDL_Surface *surface = SDL_GetWindowSurface(window);
    return surface && surface->w == width && surface->h == height && surface->format->BytesPerPixel == 4 && surface->format->Rmask == 0xff0000 ? surface : nullptr;
}
} // namespace LinuxCanvas
