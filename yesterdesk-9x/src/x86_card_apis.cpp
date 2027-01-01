// SPDX-License-Identifier: GPL-2.0-or-later
// The drivers of the 3D interfaces that belong to one maker's cards, as
// native providers on the one rasterizer: METAL.DLL of S3
// (src/metal_context.cpp), REDLINE.DLL and VERITE.DLL of Rendition
// (src/redline_context.cpp). Like GLIDE2X.DLL (src/x86_glide.cpp) they are no
// part of Windows 98, have the route Native in src/dll_routes.h and take the
// place of a copy a program brings along, which drives a real card.
// This file is their Card::Host: guest memory, the display mode, the picture
// on the screen and the vertical blank. NEO98_NO_CARD_APIS=1 hides them.
#include "x86_app.h"
#include "metal_context.h"
#include "redline_context.h"
#include "opengl_context.h"
#include "user.h"
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace X86
{
namespace
{
// Entries: METAL.DLL's export, behind it the methods of its interface, and
// from RedlineFirst on the functions of RRedline.
constexpr unsigned MetalOpen = 0, MetalMethods = 1, RedlineFirst = 0x100;
struct Entry { const char *name; unsigned words; };
const Entry MetalEntries[] = {
    {"mtlOpen", 2},
#define METAL_ENTRY(name, words) {#name, words},
    METAL_METHODS(METAL_ENTRY)
#undef METAL_ENTRY
};
constexpr unsigned MetalEntryCount = sizeof MetalEntries / sizeof *MetalEntries;
} // namespace

struct Application::CardState
{
    std::unique_ptr<Metal::Context> metal;
    unsigned metal_interface = 0;
    std::unique_ptr<RRedline::Context> redline;
    const unsigned char *shown = nullptr;
    int previous_width = 0, previous_height = 0, previous_depth = 0;
    unsigned short previous_ramp[768];
    bool screen = false, ramp = false;
};

class CardHost final : public Card::Host
{
  public:
    CardHost(Application &app, Application::CardState &state, bool quiet = false) : app(app), state(state), quiet(quiet) {}
    bool Read(unsigned address, void *out, unsigned bytes) override { return !bytes || app.Read(address, out, bytes); }
    bool Write(unsigned address, const void *in, unsigned bytes) override { return !bytes || app.Store(address, in, bytes); }
    unsigned Allocate(unsigned bytes) override { return app.Allocate(bytes); }
    void Free(unsigned address) override { app.Free(address); }
    void *Pointer(unsigned address, unsigned bytes) override { return app.cpu->HostPointer(address, bytes); }
    unsigned Call(unsigned function, const unsigned *args, unsigned count) override { return app.Call(function, args, count); }
    bool OpenScreen(int width, int height, int bits) override
    {
        if (!state.screen) User::ScreenMode(state.previous_width, state.previous_height, state.previous_depth);
        if (app.ApplyDisplayMode(width, height, bits, 0) != 0) return false;
        return state.screen = true;
    }
    void CloseScreen() override
    {
        if (!state.screen) return;
        state.screen = false;
        // A process on its way out has no thread left to answer the
        // WM_DISPLAYCHANGE broadcast; the mode goes back without it.
        if (quiet) User::SetScreenMode(state.previous_width, state.previous_height, state.previous_depth);
        else app.ApplyDisplayMode(state.previous_width, state.previous_height, state.previous_depth, 0);
        User::ScreenChanged();
    }
    bool Mode(unsigned index, unsigned *mode) override
    {
        int width = 0, height = 0, depth = 0;
        if (!User::ScreenModeAt(index, width, height, depth)) return false;
        const unsigned values[] = {unsigned(width), unsigned(height), unsigned(depth), 60};
        memcpy(mode, values, sizeof values);
        return true;
    }
    bool Client(unsigned window, int *rect) override
    {
        Gdi::RECT client{};
        if (!User::ClientScreenRect(window, &client)) return false;
        const int values[] = {int(client.left), int(client.top), int(client.right), int(client.bottom)};
        memcpy(rect, values, sizeof values);
        return true;
    }
    void Show(unsigned window, const Gpu::Surface &picture) override
    {
        if (!picture.bits)
        {
            if (state.shown && User::ScanoutBits() == state.shown) User::SettleScanout();
            state.shown = nullptr;
            return;
        }
        state.shown = picture.bits;
        if (!state.screen)
        {
            OpenGL::Picture shown;
            shown.bits = picture.bits;
            shown.width = picture.width;
            shown.height = picture.height;
            shown.pitch = picture.pitch;
            app.OpenGLPresent(window, shown);
            return;
        }
        User::SetScanout(picture.bits, picture.pitch);
        if (!User::DeferScreenRead()) app.gpu_backend->Sync(picture, false);
        User::ScreenChanged();
    }
    // A call through a fast gate cannot wait.
    void Pace() override { if (!app.in_fast_gate) app.PaceFrame(); }
    void Gamma(const unsigned char *ramp) override
    {
        if (!state.ramp) User::GammaRamp(state.previous_ramp);
        state.ramp = ramp != nullptr;
        unsigned short wide[768];
        for (unsigned i = 0; ramp && i < 768; ++i) wide[i] = (unsigned short)(ramp[i] * 257);
        User::SetGammaRamp(ramp ? wide : state.previous_ramp);
    }

  private:
    Application &app;
    Application::CardState &state;
    const bool quiet;
};

const char *Application::CardModule(const char *leaf) 
{
    for (const char *name : {"METAL.DLL", "REDLINE.DLL", "VERITE.DLL"}) if (!strcasecmp(leaf, name)) return name;
    return nullptr;
}
bool Application::CardAvailable() { return gpu_backend != nullptr && !getenv("NEO98_NO_CARD_APIS"); }
unsigned Application::CardEntry(const char *dll, const char *name)
{
    if (strcasecmp(dll, "METAL.DLL"))
    {
        for (unsigned i = 0; i < RRedline::FunctionCount; ++i)
            if (!strcmp(RRedline::Functions[i].name, name)) return RedlineFirst + i;
        return ~0u;
    }
    for (unsigned i = 0; i < MetalEntryCount; ++i)
        if (!strcmp(MetalEntries[i].name, name)) return i;
    return ~0u;
}
// Every one is cdecl.
unsigned Application::CardArgumentCount(const char *dll, const char *name)
{
    const unsigned entry = CardEntry(dll, name);
    return entry == ~0u ? ~0u : 0x80000000u | (entry < RedlineFirst ? MetalEntries[entry].words : RRedline::Functions[entry - RedlineFirst].words);
}
const char *Application::CardExportName(const char *dll, unsigned ordinal)
{
    using namespace RRedline;
    if (!strcasecmp(dll, "METAL.DLL")) return ordinal == 1 ? "mtlOpen" : nullptr;
    const bool verite = !strcasecmp(dll, "VERITE.DLL");
    const unsigned first = verite ? unsigned(FirstOfVerite) : 0, count = verite ? FirstExtension - FirstOfVerite : unsigned(FirstOfVerite);
    return ordinal && ordinal <= count ? Functions[first + ordinal - 1].name : nullptr;
}
// The calls that may wait, change the display mode or draw into a window
// take the ordinary way.
bool Application::CardFastEntry(unsigned entry)
{
    if (entry >= RedlineFirst) return RRedline::Fast(entry - RedlineFirst);
    switch (entry - MetalMethods)
    {
    case Metal::mtlClose: case Metal::mtlSetDisplayModeWindow: case Metal::mtlResizeWindow: case Metal::mtlSetDisplayMode:
    case Metal::mtlCreateBuffers: case Metal::mtlDestroyBuffers: case Metal::mtlSwapBuffers: case Metal::mtlEndDraw:
        return false;
    default:
        return entry != MetalOpen;
    }
}

void Application::CardRelease()
{
    if (!card) return;
    CardHost host(*this, *card, true);
    if (card->metal) card->metal->Close(host);
    if (card->redline) card->redline->Close(host);
    if (card->ramp) host.Gamma(nullptr);
    delete card;
    card = nullptr;
}

unsigned Application::CardApi(unsigned entry, const unsigned *a)
{
    if (!CardAvailable()) return Metal::ErrorNoS3d;
    if (!card) card = new CardState;
    CardHost host(*this, *card);
    if (entry >= RedlineFirst)
    {
        if (!card->redline)
        {
            card->redline.reset(new RRedline::Context(*gpu_backend, process_id | 0x40000000u));
            for (unsigned i = 0; i < 3; ++i)
                NativeProcedure("VERITE.DLL", RRedline::Functions[RRedline::FirstExtension + i].name, 0, &card->redline->extensions[i], false);
        }
        return card->redline->Call(entry - RedlineFirst, a, host);
    }
    if (entry == MetalOpen)
    {
        // MTL_ERROR mtlOpen(void *, MTL_CONTEXT *)
        if (!card->metal_interface)
        {
            const unsigned memory = Allocate(4 + 4 * Metal::MethodCount);
            if (!memory) return Metal::ErrorNoSystemMemory;
            Write32(memory, memory + 4);
            for (unsigned i = 0; i < Metal::MethodCount; ++i)
            {
                unsigned address = 0;
                if (!NativeProcedure("METAL.DLL", MetalEntries[MetalMethods + i].name, 0, &address, false)) return Metal::ErrorInternal;
                Write32(memory + 4 + 4 * i, address);
            }
            card->metal_interface = memory;
        }
        if (!host.Write(a[1], &card->metal_interface, 4)) return Metal::ErrorInternal;
        // The owner keeps the textures apart from those of the other interfaces.
        if (!card->metal) card->metal.reset(new Metal::Context(*gpu_backend, process_id | 0x20000000u));
        return Metal::ErrorNone;
    }
    if (!card->metal) return 0;
    if (entry == MetalMethods + Metal::mtlClose)
    {
        card->metal->Close(host);
        card->metal.reset();
        if (card->ramp) host.Gamma(nullptr);
        return 1;
    }
    return card->metal->Call(entry - MetalMethods, a + 1, host);
}
} // namespace X86
