// SPDX-License-Identifier: GPL-2.0-or-later
// S3 MeTaL, the interface of the Savage cards, on Gpu::Backend. See
// docs/S3-METAL.md. It knows neither the CPU nor the guest address space;
// those are Card::Host's.
#pragma once
#include "card_host.h"
#include <map>
#include <memory>
#include <vector>

namespace Metal
{
// The slots of the interface mtlOpen hands out, in the order of S3's metal.h,
// with their stack words, the interface pointer included.
#define METAL_METHODS(X) \
    X(mtlClose, 1) X(mtlGetError, 1) X(mtlSetDisplayModeWindow, 6) X(mtlMoveWindow, 3) X(mtlResizeWindow, 4) \
    X(mtlSetDisplayMode, 3) X(mtlInitAutoscaleMode, 6) X(mtlCreateBuffers, 2) X(mtlSetRenderBuffer, 2) \
    X(mtlSwapBuffers, 1) X(mtlSetEraseValueBuffers, 2) X(mtlEraseBuffers, 2) X(mtlDestroyBuffers, 1) \
    X(mtlCreateVertexbuffer, 4) X(mtlLockVertexbuffer, 3) X(mtlUnlockVertexbuffer, 2) X(mtlDestroyVertexbuffer, 2) \
    X(mtlCreatePalette, 4) X(mtlReadPalette, 5) X(mtlWritePalette, 5) X(mtlDestroyPalette, 2) X(mtlCreateTexture, 9) \
    X(mtlCreateRenderTexture, 5) X(mtlUpdateTexture, 11) X(mtlCopyTexture, 3) X(mtlSetRenderTexture, 2) \
    X(mtlDestroyTexture, 2) X(mtlBeginDraw, 1) X(mtlEndDraw, 1) X(mtlPrimitiveDraw, 4) X(mtlIndexedDraw, 5) \
    X(mtlVBPrimitiveDraw, 5) X(mtlVBIndexedDraw, 5) X(mtlSetState, 3) X(mtlSetStateEx, 3) X(mtlGetState, 3) \
    X(mtlGetCaps, 2) X(mtlXenterCritical, 1) X(mtlXleaveCritical, 1) X(mtlXsetRegister, 4) X(mtlXwriteBCI, 3) \
    X(mtlXgetMMIOptr, 2) X(mtlGamma, 2) X(mtlCRCTexture, 2)
enum Method : unsigned
{
#define METAL_NAME(name, words) name,
    METAL_METHODS(METAL_NAME)
#undef METAL_NAME
    MethodCount
};
enum Error : unsigned
{
    ErrorNone, ErrorNoS3d, ErrorUnsupportedMode, ErrorNoSystemMemory, ErrorNoVideoMemory, ErrorInvalidState,
    ErrorVertexBufferInUse, ErrorLostTexture, ErrorInternal, ErrorInactive
};

class Context
{
  public:
    Context(Gpu::Backend &gpu, unsigned owner);
    ~Context();   // after Close
    // One method with its stack words after the interface pointer.
    unsigned Call(unsigned method, const unsigned *args, Card::Host &host);
    void Close(Card::Host &host);

  private:
    static constexpr unsigned Stages = 8, StateCount = 0x10c;
    struct Buffer
    {
        std::vector<unsigned> pixels;
        Gpu::Surface surface;
    };
    struct Palette
    {
        unsigned format = 0, count = 0, colors[256] = {}, entries[256] = {};   // as written, and as the card reads them
        unsigned generation = 0;
    };
    struct Texture
    {
        Gpu::Surface surface;
        std::vector<unsigned char> bytes;
        unsigned format = 0, palette = 0, card_bytes = 0;
        unsigned shown_palette = 0, shown_generation = 0, shown_key = ~0u;   // what the surface was last sampled with
    };
    struct Combine { unsigned words[8] = {}; bool set = false; };

    bool Fail(unsigned code) { error = code; return false; }
    bool SetMode(int new_width, int new_height, bool screen, Card::Host &host);
    void MakeBuffer(Buffer &b);
    void DropBuffers(Card::Host &host);
    void Begin();
    void EndBatch();
    bool Erase(unsigned buffers);
    bool SetState(unsigned id, unsigned value, Card::Host &host);
    bool GetState(unsigned id, unsigned out, Card::Host &host);
    bool Draw(unsigned primitive, unsigned count, unsigned vertices, unsigned indices, Card::Host &host);
    void Flush();
    void Prepare();
    bool StageStates(unsigned stage, bool textured);
    const Gpu::Surface *Bind(unsigned stage);
    unsigned Decode(unsigned format, const unsigned char *p) const;
    static unsigned Native(unsigned format, unsigned argb);
    bool CreateTexture(const unsigned *a, Card::Host &host);
    bool Upload(Texture &t, unsigned format, unsigned x, unsigned y, unsigned w, unsigned stride, unsigned h,
                unsigned level, unsigned count, unsigned address, Card::Host &host);
    void Layout(Texture &t, unsigned fourcc, unsigned bits);
    void Expand(Texture &t);
    void DropTexture(Texture &t);
    bool Gamma(unsigned address, Card::Host &host);

    Gpu::Backend &gpu;
    unsigned owner, error = 0, next_handle = 1;
    int width = 0, height = 0;
    unsigned window = 0;
    bool fullscreen = false, batch = false;
    Buffer color[2];
    unsigned front = 0, render_buffer = 1, render_texture = 0, depth_word = 0;
    Gpu::Surface depth;
    std::map<unsigned, std::unique_ptr<Texture>> textures;
    std::map<unsigned, Palette> palettes;
    std::map<unsigned, unsigned> vertex_buffers;   // the guest address and the vertices it holds
    unsigned last_palette = 0, texture_bytes = 0;

    unsigned states[StateCount] = {};
    // The texture states are kept for each stage, by the same numbers.
    unsigned stage_states[Stages][72] = {};
    Combine combine[Stages];
    bool palette_waits[Stages] = {};   // MTL_ST_TEX_PAL was set and nothing drawn since
    unsigned stage = 0;
    unsigned char ramp[768];

    bool dirty = true;
    Gpu::State state;
    unsigned used_stages = 0, pending_primitive = 0;
    std::vector<unsigned char> guest;
    std::vector<unsigned short> guest_indices, indices;
    std::vector<float> vertices;
};
} // namespace Metal
