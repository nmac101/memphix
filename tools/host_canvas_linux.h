// SPDX-License-Identifier: GPL-2.0-or-later
// The picture of a desktop session on its window: only what changed is drawn,
// and without a graphics driver X copies it, not an OpenGL in software.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
namespace LinuxCanvas
{
// The smallest rectangle around the pixels that differ from the last picture.
// Only rows top to bottom can, when it is the same buffer again.
struct Changes
{
    std::vector<uint32_t> last;
    int width = 0, height = 0;
    const uint32_t *source = nullptr;
    void Forget() { last.clear(); }
    SDL_Rect Next(const uint32_t *pixels, int w, int h, int top, int bottom)
    {
        if (pixels != source) { top = 0; bottom = h; source = pixels; }
        const size_t row = size_t(w), bytes = row * 4;
        if (last.empty() || w != width || h != height)
        {
            last.assign(pixels, pixels + row * h);
            width = w; height = h;
            return {0, 0, w, h};
        }
        top = std::max(top, 0); bottom = std::min(bottom, h);
        int left = w, right = 0;
        while (top < bottom && !memcmp(&last[top * row], pixels + top * row, bytes)) ++top;
        while (bottom > top && !memcmp(&last[(bottom - 1) * row], pixels + (bottom - 1) * row, bytes)) --bottom;
        for (int y = top; y < bottom; ++y)
        {
            const uint32_t *a = &last[y * row], *b = pixels + y * row;
            if (!memcmp(a, b, bytes)) continue;
            int x = 0;
            while (x < left && a[x] == b[x]) ++x;
            left = std::min(left, x);
            for (x = w; x > right && a[x - 1] == b[x - 1];) --x;
            right = std::max(right, x);
            memcpy(&last[y * row], b, bytes);
        }
        return top >= bottom ? SDL_Rect{} : SDL_Rect{left, top, right - left, bottom - top};
    }
};
// An OpenGL that draws with the processor.
inline bool SoftwareGl(SDL_Renderer *renderer)
{
    SDL_RendererInfo info{};
    if (SDL_GetRendererInfo(renderer, &info) || strncmp(info.name, "opengl", 6)) return false;
    using GetString = const unsigned char *(*)(unsigned);
    const auto get = reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
    const auto *name = get ? reinterpret_cast<const char *>(get(0x1f01)) : nullptr; // GL_RENDERER
    return name && (strstr(name, "llvmpipe") || strstr(name, "softpipe") || strstr(name, "Software"));
}
// The part of the picture straight to the window; false when that cannot be.
inline bool Copy(SDL_Window *window, const uint32_t *pixels, int width, int height, SDL_Rect part)
{
    SDL_Surface *surface = SDL_GetWindowSurface(window);
    if (!surface || surface->w != width || surface->h != height || surface->format->BytesPerPixel != 4 || surface->format->Rmask != 0xff0000) return false;
    for (int y = part.y; y < part.y + part.h; ++y)
        memcpy(static_cast<uint8_t *>(surface->pixels) + size_t(y) * surface->pitch + part.x * 4, pixels + size_t(y) * width + part.x, size_t(part.w) * 4);
    return !SDL_UpdateWindowSurfaceRects(window, &part, 1);
}
} // namespace LinuxCanvas
