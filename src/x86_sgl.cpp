// SPDX-License-Identifier: GPL-2.0-or-later
// SGL.DLL, the PowerSGL Direct interface of the PowerVR PCX1 and PCX2 cards,
// as a native provider on the one rasterizer of the port, like GLIDE2X.DLL
// (src/x86_glide.cpp). docs/POWERVR-SGL.md names the sources of the interface.
// The card sorts a whole picture before it draws, so the primitives are
// collected from sgltri_startofframe to sgltri_render and drawn there: the
// opaque ones, then the translucent ones. In DirectDraw mode the driver owns
// the screen; it opens it through the program's own DDRAW.DLL, because the
// program's 2D callback expects real DirectDraw objects. NEO98_NO_SGL=1 hides
// it.
#include "x86_app.h"
#if __has_include(<vector>)
#include "gpu_backend.h"
#include "user.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

namespace X86
{
namespace
{
enum Entry : unsigned
{
    CreateDevice, CreateTexture, DeleteTextures, DeleteDevice, DeleteTexture, DirectSetTexture, FreePixels, GetDevice,
    GetErrors, GetFreeMemory, GetFreeMemoryInfo, GetIniInt, GetIniString, GetVersions, GetWinVersions, Preprocess, Rand,
    SetTexture, SetTextureExtended, Srand, TextureSize, UseAddressMode, UseDirectDrawMode, UseEndOfRender,
    IsRenderComplete, Lines, Points, Quads, Render, Rerender, Shadow, Sprites, StartOfFrame, Triangles, EntryCount
};
// The functions of PowerSGL Direct with their ordinals in SGL.DLL 4.1.1.5. All of them are __cdecl.
struct Export { const char *name; unsigned ordinal, arguments; };
constexpr Export exports[EntryCount] = {
    {"sgl_create_screen_device", 31, 5}, {"sgl_create_texture", 33, 6}, {"sgl_delete_all_textures", 36, 0},
    {"sgl_delete_device", 37, 1}, {"sgl_delete_texture", 42, 1}, {"sgl_direct_set_texture", 46, 12},
    {"sgl_free_pixels", 48, 1}, {"sgl_get_device", 51, 6}, {"sgl_get_errors", 52, 2}, {"sgl_get_free_texture_mem", 54, 0},
    {"sgl_get_free_texture_mem_info", 55, 1}, {"sgl_get_ini_int", 56, 4}, {"sgl_get_ini_string", 57, 5},
    {"sgl_get_versions", 58, 0}, {"sgl_get_win_versions", 61, 0}, {"sgl_preprocess_texture", 76, 7}, {"sgl_rand", 86, 0},
    {"sgl_set_texture", 113, 5}, {"sgl_set_texture_extended", 115, 7}, {"sgl_srand", 119, 1}, {"sgl_texture_size", 123, 1},
    {"sgl_use_address_mode", 127, 2}, {"sgl_use_ddraw_mode", 128, 2}, {"sgl_use_eor_callback", 129, 1},
    {"sgltri_isrendercomplete", 132, 2}, {"sgltri_lines", 133, 4}, {"sgltri_points", 134, 3}, {"sgltri_quads", 135, 4},
    {"sgltri_render", 136, 1}, {"sgltri_rerender", 138, 1}, {"sgltri_shadow", 139, 5}, {"sgltri_sprites", 140, 4},
    {"sgltri_startofframe", 141, 1}, {"sgltri_triangles", 142, 4}};

enum Error : int   // sgl_err_
{
    Ok = 0, NoMemory = -255, BadName = -253, BadParameter = -252, FailedInit = -245, BadDevice = -244, TextureMemoryFull = -243,
    IllegalAddress = -1019, InAddressCallback = -1004
};
enum Flag : unsigned   // SGLTT_
{
    Gouraud = 1, Textured = 2, Highlight = 4, GlobalTrans = 0x20, WrapU = 0x40, WrapV = 0x80, VertexTrans = 0x200,
    MipmapOffset = 0x400, FacesInD3dFormat = 0x800, DisableZBuffer = 0x2000, AverageColor = 0x4000, VertexFog = 0x8000,
    NewPassPerTriangle = 0x20000, OpaquePass = 0x40000, NonPerspective = 0x200000, BogusInvZProvided = 0x400000,
    DisableDithering = 0x800000, SelectTransSort = 0x8000000, DepthBias = 0x10000000
};
struct Context   // SGLCONTEXT
{
    unsigned fog_on;
    float fog[3];
    unsigned fog_density, cull, flags;
    int texture;
    unsigned reserved, clipping;
    float background[3];
    unsigned shadow_mode, shadow, flip_u, flip_v, uv_times_inv_w;
    int regions[4];
    float region_scale[2];
    unsigned global_trans;
    int mipmap_offset;
    unsigned render_regions, filter, line_width;
    float bogus_inv_z;
    unsigned reserved1, trans_sort, depth_bias, reserved3[3];
};
static_assert(sizeof(Context) == 144, "SGLCONTEXT");
struct SglVertex { float x, y, z, inv_w; unsigned color, specular; float u, v; };
static_assert(sizeof(SglVertex) == 32, "SGLVERTEX");
struct Map { unsigned char id[4]; int width, height; unsigned pixels; };   // sgl_intermediate_map

constexpr float DepthScale = 0.01f, DepthStep = 1.0f / 2147483648.0f;   // INVZ_SCALE_VALUE, BOGUSINVZ_INCREMENT
constexpr unsigned TextureMemory = 4u << 20;   // of the PCX2 cards
constexpr int RegionSize = 32;

// Bit i of v at bit 2i: a texel's offset interleaves x and y, y in the lower bits.
unsigned Spread(unsigned v)
{
    unsigned out = 0;
    for (unsigned i = 0; i < 9; ++i) out |= (v >> i & 1) << (2 * i);
    return out;
}
unsigned Twiddled(unsigned x, unsigned y) { return Spread(x) << 1 | Spread(y); }
unsigned Channel(unsigned texel, unsigned mask)
{
    if (!mask) return 255;
    const unsigned low = mask & (0u - mask);
    return unsigned((unsigned long long)((texel & mask) / low) * 255 / (mask / low));
}
bool Mipmapped(unsigned type) { return type == 1 || type == 4; }
bool Translucent(unsigned type) { return type >= 3; }
// The bytes of a map on the card; a mip map starts with a pad of one texel.
unsigned MapBytes(unsigned type, unsigned size)
{
    const unsigned edge = 32u << size;
    return type == 2 ? edge * edge : Mipmapped(type) ? ((edge * edge * 4 - 1) / 3 + 1) * 2 : edge * edge * 2;
}
unsigned Byte(float v) { return v > 0 ? v < 1 ? unsigned(v * 255) : 255 : 0; }
unsigned Rgb(const float *c) { return Byte(c[0]) << 16 | Byte(c[1]) << 8 | Byte(c[2]); }

void Describe(Gpu::Surface &s, void *bits, int width, int height, int pitch, unsigned depth)
{
    s.bits = static_cast<unsigned char *>(bits);
    s.width = width, s.height = height, s.pitch = pitch, s.bit_count = depth;
    const bool deep = depth > 16;
    // The 16-bit screen is 555 here.
    s.r_mask = deep ? 0xff0000 : 0x7c00, s.g_mask = deep ? 0xff00 : 0x3e0, s.b_mask = deep ? 0xff : 0x1f;
}

struct Texture
{
    explicit Texture(Gpu::Backend &gpu) : gpu(gpu) {}
    Texture(const Texture &) = delete;
    ~Texture()
    {
        gpu.Release(surface.bits, (unsigned long)(texels.size() * 4));
        gpu.Forget(surface.owner, surface.handle);
    }
    Gpu::Backend &gpu;
    unsigned type = 0, size = 0;
    bool translucent = false;
    std::vector<unsigned> texels;   // 0xAARRGGBB, the largest level first
    Gpu::Surface surface;
    unsigned Edge() const { return 32u << size; }
    unsigned Levels() const { return Mipmapped(type) ? size + 6 : 1; }
    unsigned *Level(unsigned level) { return level ? reinterpret_cast<unsigned *>(surface.levels[level - 1].bits) : texels.data(); }
};
struct Vertex
{
    float x, y, z, rhw;
    unsigned diffuse, specular;
    float u, v, fog_u, fog_v;
};
constexpr unsigned VertexFormat = 0x4 | 0x40 | 0x80 | 0x200;   // XYZRHW, DIFFUSE, SPECULAR, TEX2
struct Style
{
    std::shared_ptr<Texture> texture;
    unsigned flags = 0;   // Highlight, VertexFog, DisableDithering, OpaquePass
    bool fog = false, blend = false, flip_u = false, flip_v = false;
    int bias = 0;
    bool operator==(const Style &o) const
    {
        return texture == o.texture && flags == o.flags && fog == o.fog && blend == o.blend && flip_u == o.flip_u && flip_v == o.flip_v && bias == o.bias;
    }
};
struct Batch
{
    Style style;
    size_t first = 0, count = 0;
    float nearness = 0;   // of its farthest vertex, for the order of the translucent ones
};
} // namespace

struct Application::SglState
{
    int earliest = 0, latest = 0;
    unsigned seed = 0, next_name = 1;
    std::map<int, std::shared_ptr<Texture>> textures;
    // The screen.
    int device = 0, width = 0, height = 0;
    unsigned mode = 0, double_buffer = 0;
    bool address_mode = false;
    unsigned window = 0, callback_2d = 0, callback_address = 0, callback_end = 0, status = 0;
    unsigned scratch = 0, versions = 0, win_versions = 0;
    unsigned direct_draw = 0, front = 0, back = 0;
    // The picture that is being collected.
    Context frame = {};
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    float bogus = 0;
    bool fog_used = false;
    // What it is drawn with.
    std::vector<Vertex> drawn;
    std::vector<unsigned char> copy;
    Gpu::State state;
    Gpu::Surface target, depth, fog_surface;
    unsigned fog_texels[1024] = {}, fog_density = ~0u, fog_color = 0;
    float fog_range = 1;
};

const char *Application::SglModule() { return "SGL.DLL"; }
bool Application::SglAvailable() { return gpu_backend != nullptr && !getenv("NEO98_NO_SGL"); }
unsigned Application::SglEntry(const char *name)
{
    for (unsigned i = 0; i < EntryCount; ++i)
        if (!strcmp(exports[i].name, name)) return i;
    return ~0u;
}
unsigned Application::SglArgumentCount(const char *name)
{
    const unsigned entry = SglEntry(name);
    return entry < EntryCount ? 0x80000000u | exports[entry].arguments : ~0u;
}
const char *Application::SglExportName(unsigned ordinal)
{
    for (const Export &item : exports)
        if (item.ordinal == ordinal) return item.name;
    return nullptr;
}

class Sgl
{
  public:
    Sgl(Application &app, Application::SglState &s) : app(app), s(s) {}

    unsigned Call(unsigned entry, const unsigned *a)
    {
        switch (entry)
        {
        case CreateDevice: return unsigned(Create(a));
        case DeleteDevice:
            if (!s.device || int(a[0]) != s.device) return void(Report(BadName)), 0;
            CloseScreen();
            return void(Report(Ok)), 0;
        case GetDevice:
        {
            if (!s.device || int(a[0]) != s.device) return unsigned(Report(BadName));
            const unsigned values[5] = {0, unsigned(s.width), unsigned(s.height), s.mode, s.double_buffer};
            for (unsigned i = 0; i < 5; ++i)
                if (a[i + 1] && !app.Store(a[i + 1], values + i, 4)) return unsigned(Report(BadParameter));
            return unsigned(Report(Ok));
        }
        case GetErrors:
            if (a[0]) app.Store(a[0], &s.earliest, 4);
            if (a[1]) app.Store(a[1], &s.latest, 4);
            s.earliest = s.latest = 0;
            return 0;
        case UseDirectDrawMode:
            s.address_mode = false;
            s.window = a[0];
            if (a[1]) s.callback_2d = a[1];
            return 0;
        case UseAddressMode:
            if (!a[0] || !a[1]) return unsigned(Report(BadParameter));
            if (!s.status && !(s.status = app.Allocate(4))) return unsigned(Report(NoMemory));
            app.Write32(s.status, 0);
            if (!app.Store(a[1], &s.status, 4)) return unsigned(Report(BadParameter));
            s.address_mode = true;
            s.callback_address = a[0];
            return 0;
        case UseEndOfRender: s.callback_end = a[0]; return 0;
        case GetIniInt:
            if (!a[0]) return 0;
            app.Store(a[0], a + 1, 4);
            return 1;
        case GetIniString:
            if (a[0] && int(a[1]) > 0)
            {
                char text[256];
                snprintf(text, sizeof text, "%s", a[2] ? app.ReadString(a[2]) : "");
                app.PutString(a[0], text, a[1]);
            }
            return 0;
        case GetVersions: return Versions();
        case GetWinVersions: return WinVersions();
        case Rand: s.seed = 1664525u * s.seed + 1013904223u; return s.seed & 0x7fffffff;
        case Srand: s.seed = a[0]; return 0;

        case CreateTexture: return unsigned(NewTexture(a[0], a[1], a[2], a[4], a[5]));
        case SetTexture:
        {
            const auto found = s.textures.find(int(a[0]));
            if (!a[3]) return void(Report(BadParameter)), 0;
            if (found == s.textures.end()) return void(Report(BadName)), 0;
            return void(Report(Load(*found->second, a[1], a[3], a[4]))), 0;
        }
        case SetTextureExtended: return unsigned(Extended(a));
        case DirectSetTexture: return void(Report(Direct(a))), 0;
        case DeleteTexture: return void(Report(s.textures.erase(int(a[0])) ? Ok : BadName)), 0;
        case DeleteTextures: s.textures.clear(); return void(Report(Ok)), 0;
        case Preprocess: return unsigned(Process(a));
        case FreePixels:
        {
            Map map;
            if (!app.Read(a[0], &map, sizeof map)) return void(Report(BadParameter)), 0;
            if (map.pixels) app.Free(map.pixels);
            app.Write32(a[0] + 12, 0);
            return void(Report(Ok)), 0;
        }
        case TextureSize:
        {
            Map map;
            if (!app.Read(a[0], &map, sizeof map)) return unsigned(Report(BadParameter));
            if (Plain(map))
                return map.width > 0 && map.height > 0 ? unsigned(map.width) * unsigned(map.height) * 4 : unsigned(Report(BadParameter));
            return Processed(map) ? MapBytes(map.id[2], map.id[3]) : unsigned(Report(BadParameter));
        }
        case GetFreeMemory: return void(Report(Ok)), Left();
        case GetFreeMemoryInfo:
        {
            struct { unsigned size; unsigned short maps[12]; unsigned other, largest; } info = {36, {}, Left(), Left()};
            for (unsigned i = 0; i < 4; ++i)
                for (unsigned kind = 0; kind < 3; ++kind)
                    info.maps[kind * 4 + i] = (unsigned short)(Left() / MapBytes(kind == 0 ? 2 : kind - 1, i));
            return void(Report(app.Store(a[0], &info, sizeof info) ? Ok : BadParameter)), 0;
        }

        case StartOfFrame: Start(a[0]); return 0;
        case Triangles: Polygons(a[0], a[1], a[2], a[3], 3); return 0;
        case Quads: Polygons(a[0], a[1], a[2], a[3], 4); return 0;
        case Points: Dots(a[0], a[1], a[2]); return 0;
        case Lines: Pairs(a[0], a[1], a[2], a[3], true); return 0;
        case Sprites: Pairs(a[0], a[1], a[2], a[3], false); return 0;
        case Shadow:
            // The card ignores the volumes of a picture that was started without them.
            Report(s.frame.shadow_mode ? FailedInit : Ok);
            return 0;
        case Render: case Rerender: Finish(a[0]); return 0;
        case IsRenderComplete: return 0;   // the picture is ready when sgltri_render returns
        default: return 0;
        }
    }
    void Close()
    {
        CloseScreen();
        if (s.fog_surface.bits)
        {
            app.gpu_backend->Release(s.fog_surface.bits, sizeof s.fog_texels);
            app.gpu_backend->Forget(s.fog_surface.owner, s.fog_surface.handle);
        }
    }

  private:
    int Report(int error)
    {
        s.latest = error;
        if (!s.earliest) s.earliest = error;
        return error;
    }

    // The screen.
    int Create(const unsigned *a)
    {
        const int width = int(a[1]), height = int(a[2]);
        if (s.device || a[0] || width < 1 || height < 1 || width > 1024 || height > 1024 || a[3] > 1) return Report(BadDevice);
        if (!s.scratch && !(s.scratch = app.Allocate(128))) return Report(NoMemory);
        s.width = width, s.height = height;
        s.mode = a[3];
        s.double_buffer = a[4] != 0;
        if (!s.address_mode && !OpenScreen())
        {
            CloseScreen();
            return Report(BadDevice);
        }
        Report(Ok);
        return s.device = int(s.next_name++);
    }
    // The method in slot `slot` of a COM object.
    unsigned Method(unsigned object, unsigned slot, std::initializer_list<unsigned> arguments)
    {
        unsigned a[8] = {object}, count = 1;
        for (const unsigned value : arguments) a[count++] = value;
        return app.Call(app.Read32(app.Read32(object) + slot * 4), a, count);
    }
    enum Slot { ReleaseObject = 2, CreateSurface = 6, SetCooperativeLevel = 20, SetDisplayMode = 21, Flip = 11, GetAttached = 12, IsLost = 24, Lock = 25, Restore = 27, Unlock = 32 };
    bool OpenScreen()
    {
        app.PutString(s.scratch, "DDRAW.DLL");
        const unsigned name[] = {s.scratch};
        const unsigned library = app.Api("LoadLibraryA", name);
        if (!library) return false;
        app.PutString(s.scratch, "DirectDrawCreate");
        const unsigned lookup[] = {library, s.scratch};
        const unsigned create = app.Api("GetProcAddress", lookup), out[] = {0, s.scratch, 0};
        if (!create || app.Call(create, out, 3)) return false;
        s.direct_draw = app.Read32(s.scratch);
        if (Method(s.direct_draw, SetCooperativeLevel, {s.window, 0x11}) ||   // DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN
            Method(s.direct_draw, SetDisplayMode, {unsigned(s.width), unsigned(s.height), s.mode ? 32u : 16u})) return false;
        unsigned surface[27] = {108, s.double_buffer ? 0x21u : 1u};   // DDSD_CAPS | DDSD_BACKBUFFERCOUNT
        surface[5] = s.double_buffer;
        surface[26] = s.double_buffer ? 0x218 : 0x200;   // DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX
        app.Store(s.scratch, surface, sizeof surface);
        if (Method(s.direct_draw, CreateSurface, {s.scratch, s.scratch + 112, 0})) return false;
        s.front = s.back = app.Read32(s.scratch + 112);
        if (!s.double_buffer) return true;
        app.Write32(s.scratch, 4);   // DDSCAPS_BACKBUFFER
        if (Method(s.front, GetAttached, {s.scratch, s.scratch + 112})) return false;
        s.back = app.Read32(s.scratch + 112);
        return true;
    }
    void CloseScreen()
    {
        if (s.back && s.back != s.front) Method(s.back, ReleaseObject, {});
        if (s.front) Method(s.front, ReleaseObject, {});
        if (s.direct_draw) Method(s.direct_draw, ReleaseObject, {});
        s.device = 0;
        s.direct_draw = s.front = s.back = 0;
        s.vertices.clear();
        s.batches.clear();
    }

    unsigned Text(unsigned &at, const char *text)
    {
        const unsigned here = at;
        app.PutString(at, text);
        at += unsigned(strlen(text)) + 1;
        return here;
    }
    unsigned Versions()
    {
        if (!s.versions && (s.versions = app.Allocate(64)))
        {
            unsigned at = s.versions + 8;
            app.Write32(s.versions, Text(at, "4.1.1.5"));
            app.Write32(s.versions + 4, Text(at, "1.33"));
        }
        return s.versions;
    }
    unsigned WinVersions()
    {
        if (!s.win_versions && !(s.win_versions = app.Allocate(256))) return 0;
        // The header, the VxD, the bridge (vendor, device, revision, interrupt, address), the TSP and its MB, the ISP, the mode, a status, a build.
        const char *const texts[13] = {"1.33", "4.1.1.5", "0x1033", "0x0046", "0", "0", "0", "0", "4", "0", s.address_mode ? "passive" : "active", "", ""};
        unsigned at = s.win_versions + sizeof texts / sizeof *texts * 4;
        for (unsigned i = 0; i < 13; ++i) app.Write32(s.win_versions + i * 4, Text(at, texts[i]));
        return s.win_versions;
    }

    // The textures.
    static bool Plain(const Map &map) { return !memcmp(map.id, "IMAP", 4); }
    static bool Processed(const Map &map) { return map.id[0] == 'P' && map.id[1] == 'T' && map.id[2] <= 4 && map.id[3] <= 3; }
    unsigned Left() const
    {
        unsigned used = 0;
        for (const auto &t : s.textures) used += MapBytes(t.second->type, t.second->size);
        return TextureMemory > used ? TextureMemory - used : 0;
    }
    std::shared_ptr<Texture> Empty(int name, unsigned type, unsigned size)
    {
        auto t = std::make_shared<Texture>(*app.gpu_backend);
        t->type = type, t->size = size;
        t->translucent = Translucent(type);
        size_t count = 0;
        for (unsigned i = 0; i < t->Levels(); ++i) count += size_t(t->Edge() >> i) * (t->Edge() >> i);
        t->texels.resize(count, 0xff000000u);
        Gpu::Surface &surface = t->surface;
        Describe(surface, t->texels.data(), int(t->Edge()), int(t->Edge()), int(t->Edge() * 4), 32);
        surface.a_mask = 0xff000000u;
        surface.owner = app.process_id | 0x60000000u;
        surface.handle = unsigned(name);
        surface.level_count = t->Levels() - 1;
        unsigned char *bits = surface.bits;
        for (unsigned i = 1; i < t->Levels(); ++i)
        {
            const int edge = int(t->Edge() >> i);
            bits += size_t(edge) * edge * 16;
            surface.levels[i - 1] = {bits, edge, edge, edge * 4, 0};
        }
        return t;
    }
    int NewTexture(unsigned type, unsigned size, unsigned generate, unsigned map, unsigned filtered)
    {
        if (map)
        {
            // A processed map says itself what it is.
            Map given;
            if (!app.Read(map, &given, sizeof given)) return Report(BadParameter);
            if (Processed(given)) type = given.id[2], size = given.id[3];
        }
        if (type > 4 || size > 3) return Report(BadParameter);
        if (MapBytes(type, size) > Left()) return Report(TextureMemoryFull);
        const int name = int(s.next_name++);
        const auto t = Empty(name, type, size);
        if (map)
            if (const int error = Load(*t, generate, map, filtered)) return Report(error);
        s.textures[name] = t;
        Report(Ok);
        return name;
    }
    int Extended(const unsigned *a)
    {
        const auto found = s.textures.find(int(a[0]));
        if (!a[5]) return Report(BadParameter);
        if (found == s.textures.end()) return Report(BadName);
        Map given;
        if (!app.Read(a[5], &given, sizeof given)) return Report(BadParameter);
        const bool processed = Processed(given);
        const unsigned type = processed ? given.id[2] : a[1], size = processed ? given.id[3] : a[2];
        if (type > 4 || size > 3) return Report(BadParameter);
        if (MapBytes(type, size) > Left() + MapBytes(found->second->type, found->second->size)) return Report(TextureMemoryFull);
        const auto t = Empty(int(s.next_name++), type, size);
        if (const int error = Load(*t, a[3], a[5], a[6])) return Report(error);
        found->second = t;
        return Report(Ok);
    }
    // An IMAP picture as a square of `edge` texels: black where it is smaller, cut where it is larger.
    bool Picture(unsigned *out, unsigned edge, const Map &map, bool translucent)
    {
        std::fill(out, out + size_t(edge) * edge, 0xff000000u);
        if (map.width < 1 || map.height < 1) return false;
        const unsigned width = std::min(edge, unsigned(map.width)), height = std::min(edge, unsigned(map.height));
        for (unsigned y = 0; y < height; ++y)
        {
            unsigned *const row = out + size_t(y) * edge;
            if (!app.Read(map.pixels + y * unsigned(map.width) * 4, row, width * 4)) return false;
            // Bytes red, green, blue, and an alpha of which 0 is opaque.
            for (unsigned x = 0; x < width; ++x)
                row[x] = (translucent ? ~row[x] & 0xff000000u : 0xff000000u) | (row[x] & 255) << 16 | (row[x] & 0xff00) | (row[x] >> 16 & 255);
        }
        return true;
    }
    // shortcut: the 4x4 filter is answered with the 2x2 one, when somebody has compared the two on a card.
    static void Halve(const unsigned *from, unsigned *to, unsigned edge)
    {
        for (unsigned y = 0; y < edge; ++y)
            for (unsigned x = 0; x < edge; ++x)
            {
                const unsigned *const p = from + size_t(y) * edge * 4 + x * 2;
                unsigned color = 0;
                for (unsigned shift = 0; shift < 32; shift += 8)
                    color |= ((p[0] >> shift & 255) + (p[1] >> shift & 255) + (p[edge * 2] >> shift & 255) + (p[edge * 2 + 1] >> shift & 255) + 2) / 4 << shift;
                to[size_t(y) * edge + x] = color;
            }
    }
    int Load(Texture &t, unsigned generate, unsigned address, unsigned filtered)
    {
        Map map;
        if (!app.Read(address, &map, sizeof map)) return BadParameter;
        if (Plain(map))
        {
            if (!Picture(t.texels.data(), t.Edge(), map, t.translucent)) return BadParameter;
            for (unsigned i = 1; i < t.Levels(); ++i)
            {
                // The program's own levels are counted from the one of 1x1 texel on.
                const unsigned level = !generate && filtered ? app.Read32(filtered + (t.Levels() - 1 - i) * 4) : 0;
                Map own;
                if (!level) Halve(t.Level(i - 1), t.Level(i), t.Edge() >> i);
                else if (!app.Read(level, &own, sizeof own) || !Plain(own) || !Picture(t.Level(i), t.Edge() >> i, own, t.translucent)) return BadParameter;
            }
        }
        else
        {
            if (!Processed(map) || map.id[2] != t.type || map.id[3] != t.size) return BadParameter;
            std::vector<unsigned short> words(MapBytes(t.type, t.size) / 2);
            if (!app.Read(map.pixels, words.data(), unsigned(words.size() * 2))) return BadParameter;
            for (unsigned i = 0; i < t.Levels(); ++i)
            {
                const unsigned edge = t.Edge() >> i;
                const unsigned short *const level = words.data() + (Mipmapped(t.type) ? (edge * edge - 1) / 3 + 1 : 0);
                for (unsigned y = 0; y < edge; ++y)
                    for (unsigned x = 0; x < edge; ++x)
                        t.Level(i)[size_t(y) * edge + x] = Unpack(level, x, y, t.type);
            }
        }
        ++t.surface.generation;
        return Ok;
    }
    static unsigned Unpack(const unsigned short *level, unsigned x, unsigned y, unsigned type)
    {
        const unsigned word = level[type == 2 ? Twiddled(x / 2, y) : Twiddled(x, y)];
        if (type == 2)
        {
            const unsigned texel = x & 1 ? word & 255 : word >> 8;
            return 0xff000000u | Channel(texel, 0xe0) << 16 | Channel(texel, 0x1c) << 8 | Channel(texel, 3);
        }
        if (Translucent(type)) return (255 - Channel(word, 0xf000)) << 24 | Channel(word, 0xf00) << 16 | Channel(word, 0xf0) << 8 | Channel(word, 0xf);
        return 0xff000000u | Channel(word, 0x7c00) << 16 | Channel(word, 0x3e0) << 8 | Channel(word, 0x1f);
    }
    // sgl_preprocess_texture: the map as the card holds it.
    int Process(const unsigned *a)
    {
        if (a[0] > 4 || a[1] > 3 || !a[4] || !a[6]) return Report(BadParameter);
        const auto t = Empty(int(s.next_name++), a[0], a[1]);
        Map map;
        if (!app.Read(a[4], &map, sizeof map) || !Plain(map)) return Report(BadParameter);
        if (const int error = Load(*t, a[2], a[4], a[5])) return Report(error);
        const unsigned bytes = MapBytes(t->type, t->size);
        std::vector<unsigned short> words(bytes / 2);
        for (unsigned i = 0; i < t->Levels(); ++i)
        {
            const unsigned edge = t->Edge() >> i;
            unsigned short *const level = words.data() + (Mipmapped(t->type) ? (edge * edge - 1) / 3 + 1 : 0);
            for (unsigned y = 0; y < edge; ++y)
                for (unsigned x = 0; x < edge; ++x)
                {
                    const unsigned c = t->Level(i)[size_t(y) * edge + x];
                    if (t->type == 2)
                        level[Twiddled(x / 2, y)] |= (unsigned short)(((c >> 16 & 0xe0) | (c >> 11 & 0x1c) | (c >> 6 & 3)) << (x & 1 ? 0 : 8));
                    else
                        level[Twiddled(x, y)] = (unsigned short)(t->translucent ? (~c >> 16 & 0xf000) | (c >> 12 & 0xf00) | (c >> 8 & 0xf0) | (c >> 4 & 0xf)
                                                                                : (c >> 9 & 0x7c00) | (c >> 6 & 0x3e0) | (c >> 3 & 0x1f));
                }
        }
        map = {{'P', 'T', (unsigned char)t->type, (unsigned char)t->size}, int(t->Edge()), int(t->Edge()), app.Allocate(bytes)};
        if (!map.pixels) return Report(NoMemory);
        if (!app.Store(map.pixels, words.data(), bytes) || !app.Store(a[6], &map, sizeof map)) return Report(BadParameter);
        Report(Ok);
        return int(bytes);
    }
    int Direct(const unsigned *a)
    {
        const unsigned source = a[3], pixels = a[6], keyed = a[9], key = a[10];
        if (!pixels) return BadParameter;
        const auto found = s.textures.find(int(a[0]));
        if (found == s.textures.end()) return BadName;
        Texture &t = *found->second;
        unsigned format[10] = {};   // sgl_direct_pixformat_struct
        if (source > 8 || t.type == 2 || (a[8] && !app.Read(a[8], format, sizeof format)) || (!a[8] && !source)) return BadParameter;
        const bool palette = source >= 7;
        static const unsigned masks[9][4] = {{}, {0xf00, 0xf0, 0xf, 0xf000}, {0x7c00, 0x3e0, 0x1f, 0}, {0x7c00, 0x3e0, 0x1f, 0x8000},
                                             {0x7c00, 0x3e0, 0x1f, 0}, {0xf800, 0x7e0, 0x1f, 0}, {0xf800, 0x7e0, 0x1f, 0},
                                             {0xf00, 0xf0, 0xf, 0xf000}, {0x7c00, 0x3e0, 0x1f, 0}};
        const unsigned *const m = source ? masks[source] : format + 1;
        const unsigned bytes = palette ? 1 : source ? 2 : format[0];
        if (!source && ((bytes != 2 && bytes != 4) || (t.translucent ? !m[3] && !keyed : m[3] != 0))) return BadParameter;
        if ((source == 1 || source == 7) && !t.translucent) return BadParameter;
        if ((source == 2 || source == 5 || source == 8) && t.translucent) return BadParameter;
        const bool by_key = source == 4 || source == 6 || (keyed && (source == 0 || source == 7));
        if ((source == 4 || source == 6) && !keyed) return BadParameter;
        unsigned level = 0;
        if (Mipmapped(t.type))
        {
            if (a[1] >= t.Levels()) return BadParameter;
            level = t.Levels() - 1 - a[1];
        }
        unsigned short colors[256] = {};
        if (palette && !app.Read(a[11], colors, sizeof colors)) return BadParameter;
        const unsigned edge = t.Edge() >> level, pitch = palette ? a[7] : edge * bytes;
        std::vector<unsigned char> row(edge * bytes);
        for (unsigned y = 0; y < edge; ++y)
        {
            if (!app.Read(pixels + y * pitch, row.data(), edge * bytes)) return BadParameter;
            for (unsigned x = 0; x < edge; ++x)
            {
                unsigned texel = 0;
                memcpy(&texel, row.data() + x * bytes, bytes);
                const bool gone = by_key && texel == key;
                if (palette) texel = colors[texel];
                unsigned alpha = m[3] ? Channel(texel, m[3]) : 255;
                if (m[3] && format[9]) alpha = 255 - alpha;   // Alpha0IsOpaque
                t.Level(level)[size_t(y) * edge + x] = (gone ? 0 : alpha) << 24 | Channel(texel, m[0]) << 16 | Channel(texel, m[1]) << 8 | Channel(texel, m[2]);
            }
        }
        // The keyed formats turn an opaque map into one with an alpha.
        if (by_key || source == 3) t.translucent = true;
        ++t.surface.generation;
        return Ok;
    }

    // The picture.
    void Start(unsigned address)
    {
        s.vertices.clear();
        s.batches.clear();
        s.bogus = 0;
        s.fog_used = false;
        if (!app.Read(address, &s.frame, sizeof s.frame)) { s.frame = {}; Report(BadParameter); return; }
        s.fog_used = s.frame.fog_on;
        const int regions[4] = {0, (s.width + RegionSize - 1) / RegionSize - 1, 0, (s.height + RegionSize - 1) / RegionSize - 1};
        const float scale[2] = {1.0f / RegionSize, 1.0f / RegionSize};
        app.Store(address + offsetof(Context, regions), regions, sizeof regions);
        app.Store(address + offsetof(Context, region_scale), scale, sizeof scale);
        Report(Ok);
    }
    // What a call draws with; false when there is nothing to draw or an argument is bad.
    bool Begin(unsigned address, unsigned count, unsigned a, unsigned b)
    {
        if (!count) return Report(Ok), false;
        if (int(count) < 0 || count > 1000000 || !a || !b || !app.Read(address, &c, sizeof c)) return Report(BadParameter), false;
        style = {};
        style.flags = c.flags & (Highlight | VertexFog | DisableDithering);
        if (c.flags & Textured)
        {
            const auto found = s.textures.find(c.texture);
            if (found != s.textures.end()) style.texture = found->second;
        }
        const bool global = (c.flags & GlobalTrans) && c.global_trans < 0xf0;
        opacity = global ? c.global_trans : 255;
        style.blend = global || (c.flags & VertexTrans) || (style.texture && style.texture->translucent);
        if (style.blend) style.flags |= c.flags & OpaquePass;
        style.fog = c.fog_on && !(c.flags & VertexFog);
        style.flip_u = c.flip_u, style.flip_v = c.flip_v;
        if (c.flags & MipmapOffset) style.bias = c.mipmap_offset;
        if (style.fog) s.fog_used = true;
        fresh = true;
        return true;
    }
    Batch &Open()
    {
        const bool sorted = style.blend && !(style.flags & OpaquePass);
        if (s.batches.empty() || !(s.batches.back().style == style) || (sorted && (fresh || c.flags & NewPassPerTriangle)))
        {
            Batch batch;
            batch.style = style;
            batch.first = s.vertices.size();
            batch.nearness = 1;
            s.batches.push_back(batch);
        }
        fresh = false;
        return s.batches.back();
    }
    // A fan of three or four corners.
    void Emit(const SglVertex *in, unsigned corners)
    {
        for (unsigned i = 0; i < corners; ++i)
            if (!std::isfinite(in[i].x) || !std::isfinite(in[i].y) || !std::isfinite(in[i].inv_w)) return;
        const bool smooth = c.flags & Gouraud;
        unsigned flat = in[0].color;
        if (!smooth && c.flags & AverageColor)
        {
            flat = 0;
            for (unsigned shift = 0; shift < 32; shift += 8)
                flat |= ((in[0].color >> shift & 255) + (in[1].color >> shift & 255) + (in[2].color >> shift & 255)) / 3 << shift;
        }
        float layer = 0;
        if (c.flags & DisableZBuffer)
        {
            layer = c.flags & BogusInvZProvided ? c.bogus_inv_z * DepthScale : s.bogus;
            s.bogus += DepthStep;
        }
        Batch &batch = Open();
        Vertex v[4];
        for (unsigned i = 0; i < corners; ++i)
        {
            const SglVertex &p = in[i];
            const float inv_w = std::max(p.inv_w, 1e-6f);
            Vertex &o = v[i];
            // SGL has pixel centres at a half, the backend at whole numbers.
            o.x = p.x - 0.5f, o.y = p.y - 0.5f;
            o.z = c.flags & DisableZBuffer ? layer : p.inv_w * DepthScale;
            if (c.flags & DepthBias) o.z += float(c.depth_bias) * DepthStep;
            o.z = std::clamp(o.z, 0.0f, 0.1f);
            o.rhw = c.flags & NonPerspective ? 1 : inv_w;
            const unsigned color = smooth ? p.color : flat;
            const unsigned alpha = (c.flags & VertexTrans ? color >> 24 : 255) * opacity / 255;
            o.diffuse = alpha << 24 | (color & 0xffffff);
            o.specular = (c.flags & VertexFog ? p.specular & 0xff000000u : 0xff000000u) | ((smooth ? p : in[0]).specular & 0xffffff);
            o.u = c.uv_times_inv_w ? p.u : p.u / inv_w;
            o.v = c.uv_times_inv_w ? p.v : p.v / inv_w;
            o.fog_u = 1 / inv_w, o.fog_v = 0.5f;
            if (i && c.uv_times_inv_w)
            {
                // The shorter way round, as Direct3D wraps.
                if (c.flags & WrapU) o.u -= std::round(o.u - v[0].u);
                if (c.flags & WrapV) o.v -= std::round(o.v - v[0].v);
            }
            batch.nearness = std::min(batch.nearness, o.z);
        }
        for (unsigned i = 1; i + 1 < corners; ++i)
        {
            s.vertices.push_back(v[0]);
            s.vertices.push_back(v[i]);
            s.vertices.push_back(v[i + 1]);
        }
        batch.count = s.vertices.size() - batch.first;
    }
    bool Fetch(unsigned address, const std::vector<unsigned> &indices)
    {
        unsigned last = 0;
        for (const unsigned i : indices) last = std::max(last, i);
        if (last >= 1u << 20) return false;
        source.resize(last + 1);
        return app.Read(address, source.data(), unsigned(source.size() * sizeof(SglVertex)));
    }
    void Polygons(unsigned address, unsigned count, unsigned faces, unsigned vertices, unsigned corners)
    {
        if (!Begin(address, count, faces, vertices)) return;
        std::vector<unsigned> indices(size_t(count) * corners);
        bool good;
        if (c.flags & FacesInD3dFormat && corners == 3)
        {
            std::vector<unsigned short> packed(size_t(count) * 4);   // D3DTRIANGLE
            good = app.Read(faces, packed.data(), unsigned(packed.size() * 2));
            for (size_t i = 0; i < indices.size(); ++i) indices[i] = packed[i / 3 * 4 + i % 3];
        }
        else good = app.Read(faces, indices.data(), unsigned(indices.size() * 4));
        if (!good || !Fetch(vertices, indices)) { Report(BadParameter); return; }
        for (size_t i = 0; i < indices.size(); i += corners)
        {
            SglVertex v[4];
            for (unsigned j = 0; j < corners; ++j) v[j] = source[indices[i + j]];
            // Counter-clockwise on the screen is the back.
            if (c.cull && (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y) < 0) continue;
            Emit(v, corners);
        }
        Report(Ok);
    }
    void Rectangle(const SglVertex &from, float left, float top, float right, float bottom, float u, float v)
    {
        SglVertex corners[4] = {from, from, from, from};
        corners[1].x = corners[2].x = right, corners[2].y = corners[3].y = bottom;
        corners[0].x = corners[3].x = left, corners[0].y = corners[1].y = top;
        corners[1].u = corners[2].u = u, corners[2].v = corners[3].v = v;
        Emit(corners, 4);
    }
    float Width() const { return float(std::clamp(c.line_width, 1u, 64u)); }
    void Dots(unsigned address, unsigned count, unsigned vertices)
    {
        if (!Begin(address, count, vertices, vertices)) return;
        source.resize(count);
        if (!app.Read(vertices, source.data(), unsigned(count * sizeof(SglVertex)))) { Report(BadParameter); return; }
        for (const SglVertex &v : source) Rectangle(v, v.x, v.y, v.x + Width(), v.y + Width(), v.u, v.v);
        Report(Ok);
    }
    void Pairs(unsigned address, unsigned count, unsigned pairs, unsigned vertices, bool lines)
    {
        if (!Begin(address, count, pairs, vertices)) return;
        std::vector<unsigned short> packed(size_t(count) * 2);
        if (!app.Read(pairs, packed.data(), unsigned(packed.size() * 2)) || !Fetch(vertices, {packed.begin(), packed.end()})) { Report(BadParameter); return; }
        for (size_t i = 0; i < packed.size(); i += 2)
        {
            const SglVertex a = source[packed[i]], b = source[packed[i + 1]];
            if (!lines) { Rectangle(a, a.x, a.y, b.x, b.y, b.u, b.v); continue; }
            const float dx = b.x - a.x, dy = b.y - a.y, length = std::sqrt(dx * dx + dy * dy);
            if (!(length >= 0.7f)) continue;   // the driver drops what is shorter
            const float across = -dy / length * Width() / 2, down = dx / length * Width() / 2;
            SglVertex v[4] = {a, b, b, a};
            v[0].x -= across, v[0].y -= down, v[1].x -= across, v[1].y -= down;
            v[2].x += across, v[2].y += down, v[3].x += across, v[3].y += down;
            Emit(v, 4);
        }
        Report(Ok);
    }

    // The table of the card: the fog halves with every 128 steps of the depth, whose
    // unit doubles with the density. 1/w is linear on the screen but the fog is not,
    // so it is a texture over w, which the backend interpolates exactly.
    void Fog(unsigned density, unsigned color)
    {
        if (s.fog_density == density && s.fog_color == color) return;
        s.fog_density = density;
        s.fog_color = color;
        const float half = DepthScale / DepthStep / 128 / float(1u << density);   // the w that halves it once
        s.fog_range = 32 * half;
        for (unsigned i = 0; i < 1024; ++i)
        {
            const float w = (float(i) + 0.5f) / 1024 * s.fog_range;
            s.fog_texels[i] = unsigned(255 * std::exp2(-half / w) + 0.5f) << 24 | color;
        }
        Gpu::Surface &f = s.fog_surface;
        Describe(f, s.fog_texels, 1024, 1, 4096, 32);
        f.a_mask = 0xff000000u;
        f.owner = app.process_id | 0x60000000u;
        f.handle = 0x7fffffff;
        ++f.generation;
    }

    void Finish(unsigned address)
    {
        Context now;
        if (!app.Read(address, &now, sizeof now)) { Report(BadParameter); return; }
        if (!s.device) { Report(BadDevice); return; }
        unsigned memory = 0, pitch = 0, bits = s.mode ? 32 : 16;
        if (s.address_mode)
        {
            app.Write32(s.scratch, 0);
            const unsigned a[] = {s.scratch};
            if (app.Call(s.callback_address, a, 1)) { Report(InAddressCallback); return; }
            unsigned char answer[7];   // CALLBACK_ADDRESS_PARAMS, packed
            app.Read(s.scratch, answer, sizeof answer);
            memcpy(&memory, answer, 4);
            pitch = answer[4] | answer[5] << 8;
            bits = answer[6] == 15 ? 16 : answer[6];
        }
        else
        {
            if (Method(s.front, IsLost, {}) && Method(s.front, Restore, {})) return;   // another program has the screen
            app.Write32(s.scratch, 108);
            // DDLOCK_WAIT: the address of the buffer whose turn it is.
            if (Method(s.back, Lock, {0, s.scratch, 1, 0})) return;
            memory = app.Read32(s.scratch + 36), pitch = app.Read32(s.scratch + 16), bits = app.Read32(s.scratch + 84);
            Method(s.back, Unlock, {0});
        }
        if (!memory || (bits != 16 && bits != 24 && bits != 32) || pitch < unsigned(s.width) * bits / 8 || pitch > 65535) { Report(IllegalAddress); return; }
        const unsigned size = pitch * unsigned(s.height);
        unsigned char *host = app.HalHostPointer(memory, size);
        const bool own = !host;
        if (own)
        {
            s.copy.resize(size);
            host = s.copy.data();
            if (!app.Read(memory, host, size)) { Report(IllegalAddress); return; }
            app.gpu_backend->Release(host, size);
        }
        s.target = {};
        Describe(s.target, host, s.width, s.height, int(pitch), bits);
        Draw(now);
        if (own)
        {
            app.HalSync(host, false);
            app.Store(memory, host, size);
        }
        if (s.callback_end) app.Call(s.callback_end, nullptr, 0);
        if (!s.address_mode && s.callback_2d)
        {
            app.HalSync(host, true);
            // CALLBACK_SURFACE_PARAMS, packed.
            unsigned char p[22];
            const unsigned objects[3] = {s.direct_draw, s.back, memory};
            const unsigned short depth = (unsigned short)bits, width = (unsigned short)s.width, height = (unsigned short)s.height;
            memcpy(p, objects, 12), memcpy(p + 12, &depth, 2), memcpy(p + 14, &pitch, 4), memcpy(p + 18, &width, 2), memcpy(p + 20, &height, 2);
            app.Store(s.scratch, p, sizeof p);
            const unsigned a[] = {s.scratch};
            app.Call(s.callback_2d, a, 1);
        }
        if (s.front != s.back) Method(s.front, Flip, {0, 1});   // DDFLIP_WAIT
        else if (host == User::ScanoutBits())
        {
            app.HalSync(host, false);
            User::ScreenChanged();
        }
        Report(Ok);
    }
    // The rectangles of the card's regions that something lies in.
    std::vector<int> Regions() const
    {
        const int columns = (s.width + RegionSize - 1) / RegionSize, rows = (s.height + RegionSize - 1) / RegionSize;
        std::vector<bool> used(size_t(columns) * rows);
        for (size_t i = 0; i + 2 < s.vertices.size(); i += 3)
        {
            const Vertex *const v = s.vertices.data() + i;
            auto region = [](float at, int count) { return int(std::clamp(at, 0.0f, float(count * RegionSize - 1))) / RegionSize; };
            const float left = std::min({v[0].x, v[1].x, v[2].x}), right = std::max({v[0].x, v[1].x, v[2].x});
            const float top = std::min({v[0].y, v[1].y, v[2].y}), bottom = std::max({v[0].y, v[1].y, v[2].y});
            if (right < 0 || bottom < 0 || left >= float(s.width) || top >= float(s.height)) continue;
            for (int y = region(top, rows); y <= region(bottom, rows); ++y)
                for (int x = region(left, columns); x <= region(right, columns); ++x) used[size_t(y) * columns + x] = true;
        }
        std::vector<int> rects;
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < columns; ++x)
                if (used[size_t(y) * columns + x])
                    rects.insert(rects.end(), {x * RegionSize, y * RegionSize, (x + 1) * RegionSize, (y + 1) * RegionSize});
        return rects;
    }
    void Draw(const Context &now)
    {
        const bool valid = now.fog_density <= 31 && std::all_of(now.fog, now.fog + 3, [](float v) { return v >= 0 && v <= 1; });
        const unsigned fog = valid ? Rgb(now.fog) : 0;
        if (s.fog_used) Fog(valid ? now.fog_density : 0, fog);

        std::vector<const Batch *> order, late;
        for (const Batch &b : s.batches) (b.style.blend && !(b.style.flags & OpaquePass) ? late : order).push_back(&b);
        const unsigned sort = s.frame.flags & SelectTransSort ? s.frame.trans_sort : 3;
        if (sort == 2) std::reverse(late.begin(), late.end());
        else if (sort != 1) std::stable_sort(late.begin(), late.end(), [](const Batch *a, const Batch *b) { return a->nearness < b->nearness; });
        order.insert(order.end(), late.begin(), late.end());

        // The card keeps 1/w in 32 bits; the picture's own range makes the most of the 24 here.
        float nearest = 0;
        for (const Vertex &v : s.vertices) nearest = std::max(nearest, v.z);
        const float scale = nearest > 0 ? 1 / nearest : 1;

        auto &gpu = *app.gpu_backend;
        s.depth = {};
        Describe(s.depth, &s.depth, s.width, s.height, s.width * 4, 32);
        s.depth.depth = s.depth.gpu_only_depth = true;
        s.depth.z_bits = 24;
        s.depth.owner = app.process_id | 0x60000000u;
        s.depth.handle = 0x7ffffffe;
        if (!gpu.Begin(s.target, &s.depth)) return;
        const unsigned background = s.frame.fog_on ? fog : Rgb(s.frame.background);
        gpu.Clear(2, 0, 0, 0, nullptr, 0, s.state);
        if (now.render_regions != 1 || (s.fog_used && fog != Rgb(s.frame.background))) gpu.Clear(1, background, 0, 0, nullptr, 0, s.state);
        else if (const std::vector<int> rects = Regions(); !rects.empty()) gpu.Clear(1, background, 0, 0, rects.data(), unsigned(rects.size() / 4), s.state);

        for (size_t i = 0; i < order.size();)
        {
            const Style &with = order[i]->style;
            s.drawn.clear();
            for (; i < order.size() && order[i]->style == with; ++i)
                s.drawn.insert(s.drawn.end(), s.vertices.begin() + long(order[i]->first), s.vertices.begin() + long(order[i]->first + order[i]->count));
            for (Vertex &v : s.drawn) v.z *= scale, v.fog_u /= s.fog_range;
            Prepare(with, fog);
            Gpu::Draw draw;
            draw.primitive = Gpu::TriangleList;
            draw.fvf = VertexFormat;
            draw.stride = sizeof(Vertex);
            draw.vertices = reinterpret_cast<const unsigned char *>(s.drawn.data());
            draw.vertex_count = unsigned(s.drawn.size());
            draw.primitive_count = draw.vertex_count / 3;
            gpu.Draw(draw, s.state);
        }
        gpu.End();
    }
    void Prepare(const Style &with, unsigned fog)
    {
        auto &gpu = *app.gpu_backend;
        unsigned *const r = s.state.render;
        const bool late = with.blend && !(with.flags & OpaquePass);
        r[7] = 1;
        r[14] = !late;
        r[23] = 7;   // greater or equal: 1/w grows towards the viewer
        r[8] = 3;    // solid
        r[22] = 1;   // no culling
        r[26] = !(with.flags & DisableDithering);
        r[27] = with.blend;
        r[19] = 5, r[20] = 6;   // source alpha
        r[28] = (with.flags & VertexFog) != 0;
        r[34] = fog;
        r[168] = 7;
        // D3DTA_ DIFFUSE 0, CURRENT 1, TEXTURE 2, SPECULAR 4.
        enum { Off = 1, First = 2, Second = 3, Modulate = 4, Add = 7, BlendTexel = 13 };
        unsigned count = 0;
        auto stage = [&](unsigned op, unsigned arg1, unsigned arg2, unsigned alpha_op, const Gpu::Surface *image, unsigned coordinates) {
            unsigned *const t = s.state.stage[count];
            t[1] = op, t[2] = arg1, t[3] = arg2;
            t[4] = alpha_op, t[5] = arg1, t[6] = arg2;
            t[11] = coordinates;
            t[13] = t[14] = coordinates ? 3 : 1;
            t[16] = t[17] = 2, t[18] = 1, t[19] = 0;
            gpu.SetTexture(count++, image);
        };
        if (with.texture)
        {
            unsigned *const t = s.state.stage[0];
            stage(Modulate, 2, 0, Modulate, &with.texture->surface, 0);
            if (with.flip_u) t[13] = 2;
            if (with.flip_v) t[14] = 2;
            if (!s.frame.filter) t[16] = t[17] = 1;   // sgl_tf_point_sample, for the whole picture
            if (with.texture->surface.level_count) t[18] = 2;
            const float bias = float(with.bias);
            memcpy(t + 19, &bias, 4);
        }
        else stage(First, 0, 0, First, nullptr, 0);
        if (with.flags & Highlight) stage(Add, 1, 4, First, nullptr, 0);
        if (with.fog) stage(BlendTexel, 2, 1, Second, &s.fog_surface, 1);
        for (; count < 4; ) stage(Off, 2, 1, Off, nullptr, 0);
    }

    Application &app;
    Application::SglState &s;
    Context c = {};
    Style style;
    unsigned opacity = 255;
    bool fresh = false;
    std::vector<SglVertex> source;
};

void Application::SglRelease()
{
    if (!sgl) return;
    // The process is gone, and its DirectDraw objects with it.
    sgl->front = sgl->back = sgl->direct_draw = 0;
    Sgl(*this, *sgl).Close();
    delete sgl;
    sgl = nullptr;
}
unsigned Application::SglApi(unsigned entry, const unsigned *a)
{
    if (!sgl) sgl = new SglState;
    return Sgl(*this, *sgl).Call(entry, a);
}
} // namespace X86
#else
namespace X86
{
struct Application::SglState {};
const char *Application::SglModule() { return "SGL.DLL"; }
bool Application::SglAvailable() { return false; }
unsigned Application::SglEntry(const char *) { return ~0u; }
unsigned Application::SglArgumentCount(const char *) { return ~0u; }
const char *Application::SglExportName(unsigned) { return nullptr; }
void Application::SglRelease() {}
unsigned Application::SglApi(unsigned, const unsigned *) { return 0; }
} // namespace X86
#endif
