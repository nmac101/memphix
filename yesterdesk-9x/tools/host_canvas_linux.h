// SPDX-License-Identifier: GPL-2.0-or-later
// The picture of a desktop session on its window: only what changed is drawn,
// and X copies it.
#pragma once
#include "../src/same_pixels.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
namespace LinuxCanvas
{
// The picture to stretch over the renderer. At a scale between whole ones it is
// first enlarged to the next whole one and shrunk smoothly from there: even, and
// sharper than smoothing alone.
inline SDL_Texture *Enlarge(SDL_Renderer *renderer, SDL_Texture *picture, std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> &enlarged, int width, int height)
{
    float across = 1, down = 1;
    SDL_RenderGetScale(renderer, &across, &down);
    const int times = int(std::ceil(std::min(across, down)));
    if (times < 1 || std::min(across, down) == float(times)) return picture;
    int w = 0, h = 0;
    if (enlarged) SDL_QueryTexture(enlarged.get(), nullptr, nullptr, &w, &h);
    if (w != width * times || h != height * times)
    {
        enlarged.reset(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, width * times, height * times));
        if (enlarged) SDL_SetTextureScaleMode(enlarged.get(), SDL_ScaleModeLinear);
    }
    if (!enlarged || SDL_SetRenderTarget(renderer, enlarged.get())) return picture;
    SDL_RenderCopy(renderer, picture, nullptr, nullptr);
    SDL_SetRenderTarget(renderer, nullptr);
    return enlarged.get();
}
// The smallest rectangle around the pixels that differ from the last picture.
// Only those inside `box` can, when it is the same buffer again. The last
// picture is that of `window` when it keeps one, with `pitch` pixels a row.
struct Changes
{
    std::vector<uint32_t> last;
    int width = 0, height = 0;
    const uint32_t *source = nullptr;
    uint32_t *target = nullptr;
    bool known = false;
    void Forget() { known = false; }
    struct Box { int left, top, right, bottom; };
    SDL_Rect Next(const uint32_t *pixels, int w, int h, Box box, uint32_t *window = nullptr, size_t pitch = 0)
    {
        if (pixels != source) { box = {0, 0, w, h}; source = pixels; }
        const size_t row = size_t(w);
        if (!window) { last.resize(row * h); window = last.data(); pitch = row; }
        if (window != target || w != width || h != height) known = false;
        target = window; width = w; height = h;
        if (!known)
        {
            for (int y = 0; y < h; ++y) memcpy(window + y * pitch, pixels + y * row, row * 4);
            known = true;
            return {0, 0, w, h};
        }
        const int first = std::max(box.left, 0), last = std::min(box.right, w);
        int top = std::max(box.top, 0), bottom = first < last ? std::min(box.bottom, h) : top, left = w, right = 0;
        const auto same = [&](int y) { return !memcmp(window + y * pitch + first, pixels + y * row + first, size_t(last - first) * 4); };
        while (top < bottom && same(top)) ++top;
        while (bottom > top && same(bottom - 1)) --bottom;
        for (int y = top; y < bottom; ++y)
        {
            uint32_t *a = window + y * pitch; const uint32_t *b = pixels + y * row;
            const int x = SameFromLeft(a, b, first, last);
            if (x == last) continue;
            const int end = SameFromRight(a, b, x, last);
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
