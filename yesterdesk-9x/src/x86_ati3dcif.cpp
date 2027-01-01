// SPDX-License-Identifier: GPL-2.0-or-later
// ATI3DCIF.DLL, the ATI 3D C Interface of the 3D Rage cards, as a native
// provider on the one rasterizer of the port, like GLIDE2X.DLL
// (src/x86_glide.cpp). docs/ATI-3DCIF.md names the sources of the interface.
// Unlike Glide it owns neither the screen nor its buffers: the program makes
// its surfaces with DirectDraw and hands over their addresses, so a draw goes
// through the Direct3D side of the backend onto the bytes of the HAL's video
// memory. NEO98_NO_ATI3DCIF=1 hides it.
#include "x86_app.h"
#if __has_include(<vector>)
#include "gpu_backend.h"
#include "user.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace X86
{
namespace
{
enum Entry : unsigned
{
    Init, Term, GetInfo, TextureReg, TextureUnreg, PaletteCreate, PaletteDestroy, PaletteAnimate, LoadObject,
    ContextCreate, ContextDestroy, ContextSetState, RenderBegin, RenderEnd, RenderSwitch, PrimStrip, PrimList,
    PrimMesh, IndexedPrim, EntryCount
};
// The function, _ATI3DCIF_<name>@<bytes>, and the variable ATI3DCIF_<name>_lib that points to it.
struct Export { const char *name, *variable; unsigned bytes; };
#define CIF(name, bytes) {"_ATI3DCIF_" #name "@" #bytes, "ATI3DCIF_" #name "_lib", bytes}
constexpr Export exports[EntryCount] = {
    CIF(Init, 0), CIF(Term, 0), CIF(GetInfo, 4), CIF(TextureReg, 8), CIF(TextureUnreg, 4),
    CIF(TexturePaletteCreate, 12), CIF(TexturePaletteDestroy, 4), CIF(TexturePaletteAnimate, 16),
    CIF(LoadObject, 12), CIF(ContextCreate, 0), CIF(ContextDestroy, 4), CIF(ContextSetState, 12),
    CIF(RenderBegin, 4), CIF(RenderEnd, 0), CIF(RenderSwitch, 4), CIF(RenderPrimStrip, 8),
    CIF(RenderPrimList, 8), CIF(RenderPrimMesh, 12), CIF(RenderIndexedPrim, 12)};
#undef CIF

enum Error : unsigned   // C3D_EC
{
    Ok = 0, BadParameter = 3, BadState = 5, NotImplemented = 6, ChipCapability = 8
};
enum StateId : unsigned   // C3D_ERSID
{
    FogColor, VertexType, PrimitiveType, SolidColor, ShadeMode, TextureEnable, TextureSelect, TextureLight,
    Perspective, TextureFilter, TextureOp, BlendSource, BlendDestination, DrawPointer, DrawPitch, DrawFormat,
    Viewport, FogEnable, DitherEnable, ZCompare, ZMode, ZPointer, ZPitch, Scissor, CompositeEnable,
    CompositeSelect, CompositeFunction, CompositeFactor, CompositeFilter, CompositeFactorAlpha, LodBias,
    AlphaTestEnable, AlphaTestFunction, AlphaWriteSelect, AlphaReference, SpecularEnable, EnhancedColorRange,
    StateCount
};
enum TexelOp : unsigned { NoOp, ChromaKey, TexelAlpha, AlphaMask };
enum TexelFormat : unsigned { CI4 = 1, CI8 = 2, RGB1555 = 3, RGB565 = 4, RGB8888 = 6, RGB332 = 7, Y8 = 8, YUV422 = 11, RGB4444 = 15, VQ = 20 };
struct Masks { unsigned bits, r, g, b, a; };
bool MasksOf(unsigned format, Masks &m)
{
    switch (format)
    {
    case RGB1555: m = {16, 0x7c00, 0x3e0, 0x1f, 0x8000}; return true;
    case RGB565: m = {16, 0xf800, 0x7e0, 0x1f, 0}; return true;
    case RGB8888: m = {32, 0xff0000, 0xff00, 0xff, 0xff000000u}; return true;
    case RGB332: m = {8, 0xe0, 0x1c, 0x3, 0}; return true;
    case RGB4444: m = {16, 0xf00, 0xf0, 0xf, 0xf000}; return true;
    default: return false;
    }
}
unsigned Channel(unsigned texel, unsigned mask)
{
    if (!mask) return 255;
    const unsigned low = mask & (0u - mask);
    return (texel & mask) / low * 255 / (mask / low);
}
unsigned Argb(unsigned texel, const Masks &m)
{
    return Channel(texel, m.a) << 24 | Channel(texel, m.r) << 16 | Channel(texel, m.g) << 8 | Channel(texel, m.b);
}
unsigned Swapped(unsigned color) { return (color & 0xff00ff00u) | (color & 255) << 16 | (color >> 16 & 255); }   // C3D_COLOR has red in the low byte
unsigned Byte(float v) { return v > 0 ? v < 255 ? unsigned(v + 0.5f) : 255 : 0; }

struct Palette
{
    unsigned type = 0, generation = 0;
    unsigned colors[256] = {};           // 0xffRRGGBB
    unsigned short codes[256][4] = {};   // VQ: the four 565 texels of a block
};
struct Texture
{
    unsigned levels[11] = {}, level_count = 0, width = 0, height = 0, format = 0, key = 0;
    bool clamp_s = false, clamp_t = false, blend_alpha = false;
    std::shared_ptr<Palette> palette;
    // As the texel operations need it: as it is, keyed by colour, keyed by the low bit of the alpha.
    struct Image
    {
        std::vector<unsigned> texels;
        Gpu::Surface surface;
        unsigned palette_generation = 0;
    } images[3];
};
struct Vertex
{
    float x, y, z, rhw;
    unsigned diffuse, specular;
    float u0, v0, u1, v1;
};
constexpr unsigned VertexFormat = 0x4 | 0x40 | 0x80 | 0x200;   // XYZRHW, DIFFUSE, SPECULAR, TEX2
} // namespace

struct Application::Ati3dcifState
{
    bool initialized = false, context = false, rendering = false, stale = true;
    unsigned value[StateCount] = {};
    int viewport[4] = {}, scissor[4] = {};   // top, left, bottom, right
    bool viewport_set = false, scissor_set = false;
    unsigned next_handle = 1, variables = 0;
    std::unordered_map<unsigned, Texture> textures;
    std::unordered_map<unsigned, std::shared_ptr<Palette>> palettes;
    // The primitives since the last change of state, and what they are drawn with.
    std::vector<Vertex> vertices;
    unsigned primitive = 0;
    Gpu::State state;
    Gpu::Surface target, depth;
    const Gpu::Surface *image[2] = {};
};

const char *Application::Ati3dcifModule() { return "ATI3DCIF.DLL"; }
bool Application::Ati3dcifAvailable() { return gpu_backend != nullptr && !getenv("NEO98_NO_ATI3DCIF"); }
unsigned Application::Ati3dcifEntry(const char *name)
{
    for (unsigned i = 0; i < EntryCount; ++i)
        if (!strcmp(exports[i].name, name)) return i;
    return ~0u;
}
unsigned Application::Ati3dcifArgumentCount(const char *name)
{
    const unsigned entry = Ati3dcifEntry(name);
    return entry < EntryCount ? exports[entry].bytes / 4 : ~0u;
}

// The address of a variable ATI3DCIF_<name>_lib, or 0.
unsigned Application::Ati3dcifVariable(const char *name)
{
    unsigned entry = 0;
    while (entry < EntryCount && strcmp(exports[entry].variable, name)) ++entry;
    if (entry == EntryCount) return 0;
    if (!ati3dcif) ati3dcif = new Ati3dcifState;
    if (!ati3dcif->variables)
    {
        const unsigned block = Allocate(EntryCount * 4);
        for (unsigned i = 0; block && i < EntryCount; ++i)
        {
            unsigned gate = 0;
            if (!NativeProcedure(Ati3dcifModule(), exports[i].name, 0, &gate, false)) return 0;
            Write32(block + i * 4, gate);
        }
        ati3dcif->variables = block;
    }
    return ati3dcif->variables ? ati3dcif->variables + entry * 4 : 0;
}

class Ati3dcif
{
  public:
    Ati3dcif(Application &app, Application::Ati3dcifState &s) : app(app), s(s) {}

    unsigned Call(unsigned entry, const unsigned *a)
    {
        if (entry == Init) { s.initialized = true; return Ok; }
        if (entry == ContextCreate) return Create();
        if (!s.initialized) return BadState;
        switch (entry)
        {
        case Term: Close(); return Ok;
        case GetInfo: return Info(a[0]);
        case TextureReg: return Register(a[0], a[1]);
        case TextureUnreg: return Unregister(a[0]);
        case PaletteCreate: return NewPalette(a[0], a[1], a[2]);
        case PaletteDestroy: return s.palettes.erase(a[0]) ? Ok : BadParameter;
        case PaletteAnimate: return Animate(a[0], a[1], a[2], a[3]);
        case ContextDestroy:
            if (!s.context || a[0] != 1) return BadParameter;
            if (s.rendering) return BadState;
            s.context = false;
            return Ok;
        case ContextSetState: return s.context && a[0] == 1 ? Set(a[1], a[2]) : BadParameter;
        case RenderBegin:
            if (!s.context || a[0] != 1) return BadParameter;
            if (s.rendering) return BadState;
            s.rendering = s.stale = true;
            return Ok;
        case RenderSwitch:
            if (!s.rendering) return BadState;
            return a[0] == 1 ? Ok : BadParameter;
        case RenderEnd:
            if (!s.rendering) return BadState;
            Flush();
            s.rendering = false;
            Show();
            return Ok;
        case PrimStrip: return Strip(a[0], a[1]);
        case PrimList: return List(a[0], 0, a[1]);
        case PrimMesh: return List(a[0], a[1], a[2]);
        default: return NotImplemented;   // LoadObject, RenderIndexedPrim: no public description
        }
    }
    void Close()
    {
        s.vertices.clear();
        for (auto &t : s.textures) Drop(t.second);
        s.textures.clear();
        s.palettes.clear();
        s.initialized = s.context = s.rendering = false;
    }

  private:
    unsigned Create()
    {
        if (!s.initialized || s.context) return 0;
        static const unsigned defaults[StateCount] = {
            0, 3, 1, 0, 3, 0, 0, 0, 3, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 7, 0, 0, 0, 0,
            0, 0, 0, 8, 2, 0, 0, 0, 7, 0, 0, 0, 0};
        memcpy(s.value, defaults, sizeof defaults);
        int width = 0, height = 0, depth = 0;
        User::ScreenMode(width, height, depth);
        s.value[DrawPointer] = User::ScreenGuestAddress();
        s.value[DrawPitch] = unsigned(User::ScreenStride() / std::max(depth / 8, 1));
        s.value[DrawFormat] = depth == 32 ? RGB8888 : RGB1555;
        s.viewport_set = s.scissor_set = false;
        s.context = s.stale = true;
        return 1;
    }
    unsigned Info(unsigned address)
    {
        unsigned info[12] = {};
        if (!app.Read(address, info, 4) || (info[0] != 28 && info[0] != 32 && info[0] != 48)) return BadParameter;
        info[1] = User::ScreenGuestAddress();
        app.HalVideoMemory(info[2], info[3]);
        info[4] = User::ScreenBytes() + info[3];
        info[5] = 0x409;    // a 3D Rage Pro, as an Xpert 98 answers
        info[6] = 0x47ff;
        info[7] = 0x3bb;    // fog, points, Z, CI4, CI8, dithering, perspective levels, scissor
        info[8] = 3;        // compositing, clamping
        return app.Store(address, info, info[0]) ? Ok : BadParameter;
    }

    unsigned NewPalette(unsigned type, unsigned entries, unsigned out)
    {
        if (type < 1 || type > 4) return BadParameter;
        auto palette = std::make_shared<Palette>();
        palette->type = type;
        if (type == 4)
        {
            if (!app.Read(entries, palette->codes, sizeof palette->codes)) return BadParameter;
        }
        else if (!Load(*palette, 0, type == 3 ? 256 : 16, entries, true)) return BadParameter;
        if (!app.Store(out, &s.next_handle, 4)) return BadParameter;
        s.palettes[s.next_handle++] = palette;
        return Ok;
    }
    bool Load(Palette &palette, unsigned first, unsigned count, unsigned address, bool all)
    {
        unsigned entries[256];
        if (first > 256 || count > 256 - first || !app.Read(address, entries, count * 4)) return false;
        for (unsigned i = 0; i < count; ++i)
            if (all || entries[i] >> 24 & 0x40) palette.colors[first + i] = 0xff000000u | (Swapped(entries[i]) & 0xffffff);
        return true;
    }
    unsigned Animate(unsigned handle, unsigned first, unsigned count, unsigned entries)
    {
        const auto found = s.palettes.find(handle);
        if (found == s.palettes.end() || found->second->type == 4) return BadParameter;
        Flush();
        if (!Load(*found->second, first, count, entries, false)) return BadParameter;
        ++found->second->generation;
        s.stale = true;
        return Ok;
    }

    unsigned Register(unsigned address, unsigned out)
    {
        unsigned map[22] = {};
        // The first SDK's C3D_TMAP ends after the colour key; Assault Rigs and WipeOut pass it.
        if (!app.Read(address, map, 4) || map[0] < 68 || !app.Read(address, map, std::min(map[0], 88u))) return BadParameter;
        Texture t;
        if (map[13] > 10 || map[14] > 10) return BadParameter;
        if (map[21]) return ChipCapability;   // tiled
        t.width = 1u << map[13];
        t.height = 1u << map[14];
        t.level_count = map[1] ? std::max(map[13], map[14]) + 1 : 1;
        memcpy(t.levels, map + 2, sizeof t.levels);
        t.format = map[15];
        t.key = Swapped(map[16]);
        t.clamp_s = map[18];
        t.clamp_t = map[19];
        t.blend_alpha = map[20];
        Masks masks;
        if (t.format == CI4 || t.format == CI8 || t.format == VQ)
        {
            const auto found = s.palettes.find(map[17]);
            if (found == s.palettes.end()) return BadParameter;
            t.palette = found->second;
            const unsigned type = t.palette->type;
            if (t.format == VQ ? type != 4 : t.format == CI8 ? type != 3 : type > 2) return BadParameter;
        }
        else if (!MasksOf(t.format, masks) && t.format != Y8 && t.format != YUV422) return BadParameter;
        if (!app.Store(out, &s.next_handle, 4)) return BadParameter;
        s.textures.emplace(s.next_handle++, std::move(t));
        return Ok;
    }
    unsigned Unregister(unsigned handle)
    {
        const auto found = s.textures.find(handle);
        if (found == s.textures.end()) return BadParameter;
        Flush();
        Drop(found->second);
        s.textures.erase(found);
        for (unsigned id : {TextureSelect, CompositeSelect})
            if (s.value[id] == handle) s.value[id] = 0;
        s.stale = true;
        return Ok;
    }
    void Drop(Texture &t)
    {
        for (auto &image : t.images)
            if (!image.texels.empty())
            {
                app.gpu_backend->Release(image.surface.bits, (unsigned long)(image.texels.size() * 4));
                app.gpu_backend->Forget(image.surface.owner, image.surface.handle);
            }
    }

    unsigned Set(unsigned id, unsigned address)
    {
        if (id >= StateCount) return BadParameter;
        if (id == Viewport || id == Scissor)
        {
            int rect[4];
            if (!app.Read(address, rect, sizeof rect)) return BadParameter;
            // The guide calls bottom and right a corner; MechWarrior 2 passes 479 and 639 for its
            // whole screen, so they are inside. It also passes top and bottom the wrong way round.
            if (rect[0] > rect[2]) std::swap(rect[0], rect[2]);
            if (rect[1] > rect[3]) std::swap(rect[1], rect[3]);
            int *const now = id == Viewport ? s.viewport : s.scissor;
            bool &set = id == Viewport ? s.viewport_set : s.scissor_set;
            if (set && !memcmp(now, rect, sizeof rect)) return Ok;
            Flush();
            memcpy(now, rect, sizeof rect);
            set = s.stale = true;
            return Ok;
        }
        unsigned value;
        if (!app.Read(address, &value, 4)) return BadParameter;
        if (value == s.value[id]) return Ok;
        static const unsigned char limits[StateCount] = {
            0, 4, 4, 0, 3, 0, 0, 2, 0, 6, 3, 7, 7, 0, 0, 0, 0, 0, 0, 7, 2, 0, 0, 0, 0, 0, 2, 15, 6, 0, 15, 0, 7, 7, 0, 0, 0};
        if (limits[id] && value > limits[id]) return BadParameter;
        Masks masks;
        if (id == DrawFormat && (!MasksOf(value, masks) || masks.bits < 16 || value == RGB4444)) return ChipCapability;
        if ((id == TextureSelect || id == CompositeSelect) && value && !s.textures.count(value)) return BadParameter;
        if (id == AlphaTestEnable || id == EnhancedColorRange) return NotImplemented;
        Flush();
        s.value[id] = value;
        if (id == CompositeSelect && value) s.value[CompositeFactorAlpha] = s.textures[value].blend_alpha;
        s.stale = true;
        return Ok;
    }

    // One level of a texture as 0xAARRGGBB.
    bool Decode(const Texture &t, unsigned level, unsigned *out)
    {
        const unsigned width = std::max(t.width >> level, 1u), height = std::max(t.height >> level, 1u);
        const bool blocks = t.format == VQ;
        Masks masks = {8, 0, 0, 0, 0};
        MasksOf(t.format, masks);
        const unsigned unit = t.format == YUV422 ? 2 : masks.bits / 8;
        const unsigned columns = blocks ? std::max(width / 2, 1u) : width, rows = blocks ? std::max(height / 2, 1u) : height;
        bytes.resize(size_t(columns) * rows * unit);
        const unsigned address = t.levels[level];
        // A picture the program drew lies on the GPU until somebody reads it.
        app.HalSync(app.HalHostPointer(address, unsigned(bytes.size())), false);
        if (!app.Read(address, bytes.data(), unsigned(bytes.size()))) return false;
        for (unsigned y = 0; y < height; ++y)
            for (unsigned x = 0; x < width; ++x)
            {
                const unsigned char *p = bytes.data() + (size_t(blocks ? y / 2 : y) * columns + (blocks ? x / 2 : x)) * unit;
                unsigned texel = 0;
                memcpy(&texel, p, unit);
                unsigned &color = out[y * width + x];
                switch (t.format)
                {
                case CI8: color = t.palette->colors[texel]; break;
                case CI4: color = t.palette->colors[t.palette->type == 1 ? texel >> 4 : texel & 15]; break;
                case Y8: color = 0xff000000u | texel * 0x10101; break;
                case VQ:
                {
                    Masks rgb;
                    MasksOf(RGB565, rgb);
                    color = Argb(t.palette->codes[texel][(y & 1) * 2 + (x & 1)], rgb);
                    break;
                }
                case YUV422:
                {
                    // U Y0 V Y1, the range of ITU-R BT.601.
                    const unsigned char *pair = p - (x & 1) * 2;
                    const float luma = 1.164f * (float(p[1]) - 16), u = float(pair[0]) - 128, v = float(width > 1 ? pair[2] : 128) - 128;
                    color = 0xff000000u | Byte(luma + 1.596f * v) << 16 | Byte(luma - 0.813f * v - 0.391f * u) << 8 | Byte(luma + 2.018f * u);
                    break;
                }
                default: color = Argb(texel, masks); break;
                }
            }
        return true;
    }
    // shortcut: a texture the program rewrites after it was drawn keeps its picture until it is registered again, when a game does that.
    const Gpu::Surface *ImageOf(unsigned handle, unsigned op)
    {
        Texture &t = s.textures.at(handle);
        const unsigned kind = op == ChromaKey ? 1 : op == AlphaMask ? 2 : 0;
        auto &image = t.images[kind];
        if (!image.texels.empty() && (!t.palette || image.palette_generation == t.palette->generation)) return &image.surface;
        size_t count = 0;
        for (unsigned i = 0; i < t.level_count; ++i) count += size_t(std::max(t.width >> i, 1u)) * std::max(t.height >> i, 1u);
        const bool fresh = image.texels.empty();
        image.texels.resize(count);
        Gpu::Surface &surface = image.surface;
        size_t at = 0;
        Masks masks = {};
        const bool plain = MasksOf(t.format, masks);
        // The card compares the key with the texel in the texture's own format.
        auto keyed = [&](unsigned color) {
            if (!plain) return ((color ^ t.key) & 0xffffff) == 0;
            for (unsigned shift = 0; shift < 24; shift += 8)
            {
                const unsigned mask = shift == 0 ? masks.b : shift == 8 ? masks.g : masks.r;
                const unsigned steps = mask / (mask & (0u - mask));
                if ((color >> shift & 255) != (t.key >> shift & 255) * (steps + 1) / 256 * 255 / steps) return false;
            }
            return true;
        };
        for (unsigned i = 0; i < t.level_count; ++i)
        {
            const unsigned width = std::max(t.width >> i, 1u), height = std::max(t.height >> i, 1u);
            unsigned *const out = image.texels.data() + at;
            if (!Decode(t, i, out)) { image.texels.clear(); return nullptr; }
            for (unsigned j = 0; kind && j < width * height; ++j)
            {
                // The mask is the lowest bit of the alpha, whatever its width.
                const bool gone = kind == 1 ? keyed(out[j]) : masks.a && !((out[j] >> 24) * (masks.a / (masks.a & (0u - masks.a))) / 255 & 1);
                out[j] = (out[j] & 0xffffff) | (gone ? 0 : 0xff000000u);
            }
            at += size_t(width) * height;
        }
        if (fresh)
        {
            surface = {};
            surface.bits = reinterpret_cast<unsigned char *>(image.texels.data());
            surface.width = int(t.width);
            surface.height = int(t.height);
            surface.pitch = surface.width * 4;
            surface.bit_count = 32;
            surface.r_mask = 0xff0000, surface.g_mask = 0xff00, surface.b_mask = 0xff, surface.a_mask = 0xff000000u;
            surface.owner = app.process_id | 0x20000000u;
            surface.handle = handle * 4 + kind;
            surface.color_key = kind != 0;
            surface.key_high = 0xffffff;
            surface.level_count = t.level_count - 1;
            unsigned char *bits = surface.bits;
            for (unsigned i = 0; i < t.level_count; ++i)
            {
                const int width = int(std::max(t.width >> i, 1u)), height = int(std::max(t.height >> i, 1u));
                if (i) surface.levels[i - 1] = {bits, width, height, width * 4, 0};
                bits += size_t(width) * height * 4;
            }
        }
        ++surface.generation;
        if (t.palette) image.palette_generation = t.palette->generation;
        return &surface;
    }

    static void Filter(unsigned *stage, unsigned filter)
    {
        static const unsigned char kinds[7][3] = {{1, 1, 1}, {1, 2, 1}, {2, 2, 1}, {1, 1, 3}, {1, 2, 3}, {2, 2, 3}, {2, 1, 1}};   // min, mag, mip
        stage[17] = kinds[filter][0];
        stage[16] = kinds[filter][1];
        stage[18] = kinds[filter][2];
    }
    // The state of the next primitives, built once after a change.
    unsigned Prepare()
    {
        if (!s.stale) return Ok;
        const unsigned *const v = s.value;
        int width = 0, height = 0, depth = 0;
        User::ScreenMode(width, height, depth);
        Gpu::Surface &target = s.target;
        target = {};
        Masks masks;
        // The 16-bit screen is 555 here. ATI's was 565, and a program that takes that for granted would show wrong colours.
        MasksOf(depth == 16 && v[DrawFormat] == RGB565 ? unsigned(RGB1555) : v[DrawFormat], masks);
        target.bit_count = masks.bits;
        target.r_mask = masks.r, target.g_mask = masks.g, target.b_mask = masks.b;
        // shortcut: the interface names no height, so a target lower than the screen reaches past its end, when a program draws into one.
        target.width = int(std::min(v[DrawPitch], unsigned(width)));
        target.height = height;
        target.pitch = int(std::min(v[DrawPitch], 4096u) * masks.bits / 8);
        target.bits = app.HalHostPointer(v[DrawPointer], unsigned(target.pitch) * unsigned(height));
        if (!target.bits || target.width <= 0) return BadParameter;
        if (v[ZMode])
        {
            Gpu::Surface &z = s.depth;
            z = {};
            z.width = target.width;
            z.height = height;
            z.pitch = int(std::min(v[ZPitch], 4096u) * 2);
            z.bit_count = z.z_bits = 16;
            z.depth = true;
            z.bits = app.HalHostPointer(v[ZPointer], unsigned(z.pitch) * unsigned(height));
            if (!z.bits || z.pitch < z.width * 2) return BadParameter;
        }

        Gpu::State &state = s.state;
        unsigned *const r = state.render;
        r[7] = v[ZMode] != 0;
        r[14] = v[ZMode] == 2;
        static const unsigned char compare[8] = {1, 2, 4, 3, 7, 5, 6, 8};
        r[23] = compare[v[ZCompare]];
        r[8] = 3;    // solid
        r[22] = 1;   // no culling
        r[26] = v[DitherEnable] != 0;
        r[28] = v[FogEnable] != 0;
        r[29] = v[SpecularEnable] != 0;
        r[34] = Swapped(v[FogColor]);
        static const unsigned char source[8] = {1, 2, 9, 10, 5, 6, 7, 8};
        r[19] = source[v[BlendSource]];
        r[20] = v[BlendDestination] + 1;
        // Fog takes the alpha of the vertices, so it excludes blending.
        r[27] = !v[FogEnable] && (v[BlendSource] != 1 || v[BlendDestination] != 0);
        r[168] = 7;
        int clip[4] = {0, 0, target.height, target.width};
        for (unsigned i = 0; i < 2; ++i)
        {
            const int *const rect = i ? s.scissor : s.viewport;
            if (!(i ? s.scissor_set : s.viewport_set)) continue;
            clip[0] = std::max(clip[0], rect[0]);
            clip[1] = std::max(clip[1], rect[1]);
            clip[2] = std::min(clip[2], rect[2] < 1 << 20 ? rect[2] + 1 : 1 << 20);
            clip[3] = std::min(clip[3], rect[3] < 1 << 20 ? rect[3] + 1 : 1 << 20);
        }
        r[174] = 1;
        state.scissor[0] = clip[1], state.scissor[1] = clip[0], state.scissor[2] = clip[3], state.scissor[3] = clip[2];

        // D3DTA_ DIFFUSE 0, CURRENT 1, TEXTURE 2; D3DTOP_ below.
        enum { Off = 1, First = 2, Second = 3, Modulate = 4, Add = 7, BlendTexel = 13, BlendFactor = 14, BlendCurrent = 16 };
        auto stage = [&](unsigned i, unsigned op, unsigned arg1, unsigned arg2, unsigned alpha_op, unsigned alpha_arg) {
            unsigned *const t = state.stage[i];
            t[1] = op, t[2] = arg1, t[3] = arg2;
            t[4] = alpha_op, t[5] = alpha_arg, t[6] = 0;
            t[11] = i;
        };
        auto address = [&](unsigned i, const Texture &t) {
            state.stage[i][13] = t.clamp_s ? 3 : 1;
            state.stage[i][14] = t.clamp_t ? 3 : 1;
        };
        const unsigned light = v[TextureLight], selected = v[TextureEnable] ? v[TextureSelect] : 0;
        const bool texel_alpha = v[TextureOp] == TexelAlpha;
        s.image[0] = s.image[1] = nullptr;
        r[41] = v[TextureOp] == ChromaKey || v[TextureOp] == AlphaMask;
        for (unsigned i = 0; i < 4; ++i) stage(i, Off, 2, 1, Off, 2);
        if (!selected) stage(0, First, 0, 0, First, 0);
        else
        {
            if (!(s.image[0] = ImageOf(selected, v[TextureOp]))) return BadParameter;
            address(0, s.textures.at(selected));
            Filter(state.stage[0], v[TextureFilter]);
            const float bias = -std::log2(1.0f + float(v[LodBias]) / 16);
            memcpy(&state.stage[0][19], &bias, 4);
            const unsigned lit = light == 1 ? Modulate : light == 2 ? BlendTexel : First;
            if (!v[CompositeEnable] || !v[CompositeSelect]) stage(0, lit, 2, 0, First, texel_alpha ? 2 : 0);
            else
            {
                if (!(s.image[1] = ImageOf(v[CompositeSelect], NoOp))) return BadParameter;
                address(1, s.textures.at(v[CompositeSelect]));
                Filter(state.stage[1], v[CompositeFilter]);
                const unsigned function = v[CompositeFunction];
                stage(0, function == 2 ? unsigned(Modulate) : unsigned(First), 2, 0, First, texel_alpha || light == 2 ? 2 : 0);
                stage(1, function == 2 ? Add : function == 1 ? Modulate : v[CompositeFactorAlpha] ? BlendTexel : BlendFactor, 2, 1, First, 1);
                r[60] = v[CompositeFactor] * 255 / 16 << 24;
                if (function != 2 && light)
                    stage(2, light == 1 ? Modulate : BlendCurrent, 1, 0, First, texel_alpha ? 1 : 0);
            }
        }
        s.stale = false;
        return Ok;
    }

    void Flush()
    {
        if (s.vertices.empty()) return;
        auto &gpu = *app.gpu_backend;
        if (gpu.Begin(s.target, s.value[ZMode] ? &s.depth : nullptr))
        {
            for (unsigned i = 0; i < 2; ++i) gpu.SetTexture(i, s.image[i]);
            Gpu::Draw draw;
            draw.primitive = s.primitive;
            draw.fvf = VertexFormat;
            draw.stride = sizeof(Vertex);
            draw.vertices = reinterpret_cast<const unsigned char *>(s.vertices.data());
            draw.vertex_count = unsigned(s.vertices.size());
            draw.primitive_count = draw.vertex_count / (s.primitive == Gpu::TriangleList ? 3 : s.primitive == Gpu::LineList ? 2 : 1);
            gpu.Draw(draw, s.state);
            gpu.End();
        }
        s.vertices.clear();
    }
    // What was drawn straight into the picture on the monitor.
    void Show()
    {
        if (!s.target.bits || s.target.bits != User::ScanoutBits()) return;
        app.HalSync(s.target.bits, false);
        User::ScreenChanged();
    }

    bool Fetch(unsigned address, Vertex &out)
    {
        static const unsigned char sizes[5] = {12, 28, 24, 40, 44};   // VF, VCF, VTF, VTCF, TLVERTEX
        const unsigned type = s.value[VertexType];
        float f[11] = {};
        if (!app.Read(address, f, sizes[type])) return false;
        const float left = s.viewport_set ? float(s.viewport[1]) : 0, top = s.viewport_set ? float(s.viewport[0]) : 0;
        if (!std::isfinite(f[0]) || !std::isfinite(f[1])) return false;
        out = {f[0] + left, f[1] + top, f[2] > 0 ? std::min(f[2] / 65535, 1.0f) : 0, 1, 0xffffffffu, 0xff000000u, 0, 0, 0, 0};
        if (type == 4)
        {
            if (f[3] > 0) out.rhw = f[3];
            memcpy(&out.diffuse, f + 4, 4);
            memcpy(&out.specular, f + 5, 4);
            out.u0 = f[6], out.v0 = f[7], out.u1 = f[9], out.v1 = f[10];
        }
        else
        {
            if (type >= 2)
            {
                if (f[5] > 0) out.rhw = f[5];
                out.u0 = out.u1 = f[3] / out.rhw;
                out.v0 = out.v1 = f[4] / out.rhw;
            }
            if (const float *const c = type == 1 ? f + 3 : type == 3 ? f + 6 : nullptr)
                out.diffuse = Byte(c[3]) << 24 | Byte(c[0]) << 16 | Byte(c[1]) << 8 | Byte(c[2]);
        }
        if (s.value[ShadeMode] == 1) out.diffuse = Swapped(s.value[SolidColor]);
        out.specular = (out.specular & 0xffffff) | (out.diffuse & 0xff000000u);   // the fog factor
        return true;
    }
    // `corners` vertices from `v` on: a triangle, a quadrilateral, a line or a point.
    void Emit(const Vertex *v, unsigned corners)
    {
        const size_t first = s.vertices.size();
        for (unsigned i = 0; i < std::min(corners, 3u); ++i) s.vertices.push_back(v[i]);
        if (corners == 4) for (unsigned i : {0u, 2u, 3u}) s.vertices.push_back(v[i]);
        if (s.value[ShadeMode] == 2)
            for (size_t i = first; i < s.vertices.size(); ++i)
                s.vertices[i].diffuse = v[corners - 1].diffuse, s.vertices[i].specular = (s.vertices[i].specular & 0xffffff) | (v[corners - 1].diffuse & 0xff000000u);
        // A picture's worth of small draws is one batch; its end is a state change or this.
        if (s.vertices.size() > 30000) Flush();
    }
    unsigned Start(unsigned count, unsigned &corners)
    {
        if (!s.rendering) return BadState;
        if (count > 1000000) return BadParameter;
        static const unsigned char vertices[5] = {2, 3, 4, 0, 1};
        // No public text says which corners a rectangle takes.
        if (!(corners = vertices[s.value[PrimitiveType]])) return NotImplemented;
        const unsigned error = Prepare();
        s.primitive = corners == 1 ? Gpu::PointList : corners == 2 ? Gpu::LineList : Gpu::TriangleList;
        return error;
    }
    unsigned List(unsigned pointers, unsigned indices, unsigned count)
    {
        unsigned corners;
        if (const unsigned error = Start(count, corners)) return error;
        Vertex v[4];
        for (unsigned i = 0; i + corners <= count; i += corners)
        {
            for (unsigned j = 0; j < corners; ++j)
            {
                unsigned at = i + j, vertex;
                if (indices && !app.Read(indices + at * 4, &at, 4)) return BadParameter;
                if (!app.Read(pointers + at * 4, &vertex, 4) || !Fetch(vertex, v[j])) return BadParameter;
            }
            Emit(v, corners);
        }
        return Ok;
    }
    unsigned Strip(unsigned address, unsigned count)
    {
        unsigned corners;
        if (const unsigned error = Start(count, corners)) return error;
        if (corners == 4) return NotImplemented;   // nor the order of a strip of quadrilaterals
        static const unsigned char sizes[5] = {12, 28, 24, 40, 44};
        Vertex v[3];
        for (unsigned i = 0; i < count; ++i)
        {
            for (unsigned j = 1; j < corners; ++j) v[j - 1] = v[j];
            if (!Fetch(address + i * sizes[s.value[VertexType]], v[corners - 1])) return BadParameter;
            if (i + 1 >= corners) Emit(v, corners);
        }
        return Ok;
    }

    Application &app;
    Application::Ati3dcifState &s;
    std::vector<unsigned char> bytes;
};

void Application::Ati3dcifRelease()
{
    if (!ati3dcif) return;
    Ati3dcif(*this, *ati3dcif).Close();
    delete ati3dcif;
    ati3dcif = nullptr;
}
unsigned Application::Ati3dcifApi(unsigned entry, const unsigned *a)
{
    if (!ati3dcif) ati3dcif = new Ati3dcifState;
    return Ati3dcif(*this, *ati3dcif).Call(entry, a);
}
} // namespace X86
#else
namespace X86
{
struct Application::Ati3dcifState {};
const char *Application::Ati3dcifModule() { return "ATI3DCIF.DLL"; }
bool Application::Ati3dcifAvailable() { return false; }
unsigned Application::Ati3dcifEntry(const char *) { return ~0u; }
unsigned Application::Ati3dcifArgumentCount(const char *) { return ~0u; }
unsigned Application::Ati3dcifVariable(const char *) { return 0; }
void Application::Ati3dcifRelease() {}
unsigned Application::Ati3dcifApi(unsigned, const unsigned *) { return 0; }
} // namespace X86
#endif
