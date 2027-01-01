// SPDX-License-Identifier: GPL-2.0-or-later
// A flip chain of three, whose memory moves from surface to surface: the
// pictures stay on the card, without a byte of guest memory read or written,
// and the monitor shows the same pixels as the way through that memory.
#include "../src/gpu_backend.h"
#include "host_opengl.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#define CHECK(what) do { if (!(what)) { fprintf(stderr, "OPENGL PRESENT FAIL line %d: %s\n", __LINE__, #what); exit(1); } } while (0)
// What the way through guest memory shows of a pixel (Win98DisplayModes::Pixel).
static unsigned Expected(const unsigned char *at, unsigned bits)
{
    unsigned v = 0;
    memcpy(&v, at, bits / 8);
    if (bits == 32) return v & 0xffffff;
    const auto wide = [](unsigned five) { return (five * 255 + 15) / 31; };
    return wide(v >> 10 & 31) << 16 | wide(v >> 5 & 31) << 8 | wide(v & 31);
}
// A picture that was drawn becomes a texture on the card: its bytes stay as they
// were until somebody reads them, and a read in between hides no new picture.
static void Textures(Gpu::Backend &gpu, unsigned bits)
{
    std::vector<unsigned char> memory[2];
    Gpu::Surface s[2];
    for (unsigned i = 0; i < 2; ++i)
    {
        memory[i].assign(64 * 64 * bits / 8, 0xa5);
        s[i].bits = memory[i].data(); s[i].width = s[i].height = 64; s[i].pitch = int(64 * bits / 8); s[i].bit_count = bits; s[i].handle = 50 + i;
        s[i].r_mask = bits == 16 ? 0x7c00 : 0xff0000; s[i].g_mask = bits == 16 ? 0x3e0 : 0xff00; s[i].b_mask = bits == 16 ? 31 : 255;
    }
    struct Vertex { float x, y, z, w; unsigned color; float u, v; };
    const Vertex triangle[] = {{0, 0, 0, 1, 0xffffffff, 0, 0}, {128, 0, 0, 1, 0xffffffff, 2, 0}, {0, 128, 0, 1, 0xffffffff, 0, 2}};
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList; draw.fvf = 0x144; draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(triangle); draw.vertex_count = 3; draw.primitive_count = 1;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; state.stage[0][1] = 2; state.stage[0][2] = 2;
    const unsigned colors[] = {0xff0000, 0x00ff00, 0x0000ff, 0xffffff};
    for (unsigned round = 0; round < 4; ++round)
    {
        CHECK(gpu.Begin(s[0], nullptr));
        gpu.Clear(1, colors[round], 1, 0, nullptr, 0, state);   // no alpha: this layout has none, so it must read as opaque
        const int half[] = {0, 32, 64, 64};
        gpu.Clear(1, 0, 1, 0, half, 1, state);
        gpu.End();
        if (round == 2) gpu.CpuAccess(s[0].bits, false);
        CHECK(gpu.Begin(s[1], nullptr));
        gpu.Clear(1, 0x808080, 1, 0, nullptr, 0, state);
        gpu.SetTexture(0, &s[0]);
        Gpu::State blended = state;
        blended.render[27] = 1; blended.render[19] = 5; blended.render[20] = 6;   // by the alpha of the texture
        blended.stage[0][4] = 2; blended.stage[0][5] = 2;
        gpu.Draw(draw, blended);
        gpu.End();
        if (round < 2) for (unsigned char byte : memory[0]) CHECK(byte == 0xa5);
        gpu.Sync(s[1], false);
        CHECK(Expected(memory[1].data() + (8 * 64 + 8) * bits / 8, bits) == colors[round]);
        CHECK(Expected(memory[1].data() + (48 * 64 + 8) * bits / 8, bits) == 0);
    }
    for (auto &one : s) gpu.Release(one.bits, 64 * 64 * bits / 8);
}
// The window once the renderer's own thread has shown its last picture.
static void Settle(Gpu::Backend &gpu, Display *display)
{
    const unsigned *full;
    const unsigned short *written;
    gpu.FullColor(nullptr, 0, 0, 0, full, written);
    XSync(display, False);
}
int main()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display) return 77;
    const auto window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 256, 256, 0, 0, 0);
    XMapWindow(display, window); XSync(display, False);
    auto *gpu = HostOpenGL::Install();
    if (!gpu || !HostOpenGL::AttachX11(window)) return 77;
    for (unsigned bits : {16u, 32u})
    {
        Textures(*gpu, bits);
        const unsigned bytes = bits / 8;
        std::vector<unsigned char> memory[3];
        Gpu::Surface surfaces[3];
        for (unsigned i = 0; i < 3; ++i)
        {
            memory[i].assign(256 * 256 * bytes, 0xa5);
            auto &s = surfaces[i];
            s.width = s.height = 256; s.pitch = int(256 * bytes); s.bit_count = bits; s.owner = bits; s.handle = i + 1; s.generation = 10 * i + 1;
            s.r_mask = bits == 16 ? 0x7c00 : 0xff0000; s.g_mask = bits == 16 ? 0x3e0 : 0xff00; s.b_mask = bits == 16 ? 31 : 255;
        }
        Gpu::State state; state.viewport_width = state.viewport_height = 256;
        for (unsigned frame = 0; frame < 9; ++frame)
        {
            auto &back = surfaces[1];   // the program draws with one surface, wherever its memory is
            back.bits = memory[frame % 3].data();
            CHECK(gpu->Begin(back, nullptr));
            // From the second round on only a corner is new.
            for (unsigned x = 0; x < 256 && frame < 3; ++x)
            {
                const int rect[] = {int(x), 0, int(x + 1), 200};
                gpu->Clear(1, 0xff000000 | x << 16 | (255 - x) << 8 | (x ^ (0x55 + frame)), 1, 0, rect, 1, state);
            }
            const int corner[] = {0, 200, 256, 256};
            gpu->Clear(1, 0xff102030 + frame * 0x181818, 1, 0, corner, 1, state);
            gpu->End();
            CHECK(HostOpenGL::CanPresent(back.bits) && HostOpenGL::Present(back.bits, 256, 256));
        }
        for (const auto &m : memory) for (unsigned char byte : m) CHECK(byte == 0xa5);
        Settle(*gpu, display);
        XImage *image = XGetImage(display, window, 0, 0, 256, 256, AllPlanes, ZPixmap);
        CHECK(image);
        gpu->Sync(surfaces[1], false);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x)
                CHECK((XGetPixel(image, x, y) & 0xffffff) == Expected(memory[2].data() + (y * 256 + x) * bytes, bits));
        XDestroyImage(image);
        // What the CPU wrote is shown from memory, and taken in by the next drawing.
        gpu->Sync(surfaces[1], true);
        CHECK(!HostOpenGL::CanPresent(memory[2].data()));
        memory[2][0] = memory[2][1] = memory[2][2] = 0;
        CHECK(gpu->Begin(surfaces[1], nullptr));
        const int corner[] = {8, 8, 9, 9};
        gpu->Clear(1, 0xffffffff, 1, 0, corner, 1, state);
        gpu->End();
        CHECK(HostOpenGL::Present(memory[2].data(), 256, 256));
        Settle(*gpu, display);
        image = XGetImage(display, window, 0, 0, 256, 256, AllPlanes, ZPixmap);
        CHECK(image && !(XGetPixel(image, 0, 0) & 0xffff00) && (XGetPixel(image, 8, 8) & 0xffffff) == 0xffffff);
        XDestroyImage(image);
        for (auto &m : memory) gpu->Release(m.data(), m.size());
    }
    // 100 x 100 fits twice and a half: twice when only whole multiples are wanted.
    std::vector<unsigned> small(100 * 100);
    Gpu::Surface s;
    s.bits = reinterpret_cast<unsigned char *>(small.data()); s.width = s.height = 100; s.pitch = 400; s.bit_count = 32;
    s.r_mask = 0xff0000; s.g_mask = 0xff00; s.b_mask = 0xff;
    Gpu::State state; state.viewport_width = state.viewport_height = 100;
    for (const bool whole : {true, false})
    {
        CHECK(gpu->Begin(s, nullptr));
        gpu->Clear(1, 0xffffffff, 1, 0, nullptr, 0, state);
        gpu->End();
        CHECK(HostOpenGL::Present(s.bits, 256, 256, whole));
        Settle(*gpu, display);
        XImage *image = XGetImage(display, window, 0, 0, 256, 256, AllPlanes, ZPixmap);
        CHECK(image && (XGetPixel(image, 128, 128) & 0xffffff) == 0xffffff && (XGetPixel(image, 30, 30) & 0xffffff) == 0xffffff);
        CHECK((XGetPixel(image, 10, 128) & 0xffffff) == (whole ? 0u : 0xffffffu));
        XDestroyImage(image);
    }
    // A copy of a picture is made on the card: the source goes on alone, and the bytes come when they are asked for.
    {
        std::vector<unsigned> copied(100 * 100, 0x123456);
        Gpu::Surface front = s;
        front.bits = reinterpret_cast<unsigned char *>(copied.data());
        CHECK(!gpu->CopyColor(front, s));   // nothing of it is on the card
        CHECK(gpu->Begin(s, nullptr));
        gpu->Clear(1, 0xffff0000, 1, 0, nullptr, 0, state);
        gpu->End();
        CHECK(gpu->CopyColor(s, front) && copied[0] == 0x123456 && HostOpenGL::CanPresent(front.bits));
        CHECK(gpu->Begin(s, nullptr));
        gpu->Clear(1, 0xff00ff00, 1, 0, nullptr, 0, state);
        gpu->End();
        gpu->Sync(front, false);
        gpu->Sync(s, false);
        CHECK((copied[0] & 0xffffff) == 0xff0000 && (copied[9999] & 0xffffff) == 0xff0000 && (small[0] & 0xffffff) == 0xff00);
        gpu->Release(front.bits, 40000);
        small[0] = 0;
    }
    // The screen of a Glide program is another picture under a gamma; its bytes are written when somebody asks.
    static unsigned char screen[4];
    static unsigned reads = 0;
    CHECK(gpu->Begin(s, nullptr));
    gpu->Clear(1, 0xff406080, 1, 0, nullptr, 0, state);
    gpu->End();
    CHECK(!HostOpenGL::CanPresent(screen));
    HostOpenGL::SetGamma(1.2f);
    CHECK(gpu->ShowAs(screen, &s, 1.3f, [](void *) { ++reads; }, nullptr) && HostOpenGL::Present(screen, 256, 256));
    Settle(*gpu, display);
    XImage *image = XGetImage(display, window, 0, 0, 256, 256, AllPlanes, ZPixmap);
    CHECK(image && !reads);
    for (unsigned shift : {0u, 8u, 16u})
        CHECK(std::fabs(std::pow((0x406080 >> shift & 255) / 255.0, 1 / 1.3 / 1.2) * 255 - double(XGetPixel(image, 128, 128) >> shift & 255)) <= 1);
    XDestroyImage(image);
    // A picture that is there already is not drawn again, unless the window lost it.
    Window root, parent, *children = nullptr;
    unsigned count = 0;
    CHECK(XQueryTree(display, window, &root, &parent, &children, &count) && count == 1);
    XSetWindowBackground(display, children[0], 0);
    XClearWindow(display, children[0]);
    Settle(*gpu, display);
    for (const bool again : {false, true})
    {
        CHECK(HostOpenGL::Present(screen, 256, 256, false, again));
        Settle(*gpu, display);
        image = XGetImage(display, window, 0, 0, 256, 256, AllPlanes, ZPixmap);
        CHECK(image && ((XGetPixel(image, 128, 128) & 0xffffff) != 0) == again);
        XDestroyImage(image);
    }
    XFree(children);
    HostOpenGL::ReadScanout(screen);
    CHECK(reads == 1 && !small[0]);
    gpu->Release(s.bits, 40000);
    CHECK(!HostOpenGL::CanPresent(screen));
    HostOpenGL::Hide();
    HostOpenGL::Detach();
    puts("OPENGL PRESENT PASS: three flipped pictures of 16 and 32 bits, shown without guest memory, CPU writes taken in, drawn textures, a screen that is another picture under a gamma");
}
