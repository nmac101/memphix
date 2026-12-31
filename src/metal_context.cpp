// SPDX-License-Identifier: GPL-2.0-or-later
// S3 MeTaL on Gpu::Backend: see src/metal_context.h and docs/S3-METAL.md.
#include "metal_context.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Metal
{
namespace
{
using U = unsigned;
// MTL_STATE, the ones the driver acts on.
enum : U
{
    TexFilter = 4, TexMipmap = 5, TexMipmapBias = 6, TexAddress = 9, TexEnable = 10, TexPalette = 11, TexSelect = 12,
    ColorKey = 15, AlphaTexture = 17, BlendSource = 18, BlendDestination = 19, AlphaCompare = 20, AlphaTest = 21,
    AlphaReference = 22, FogColor = 23, FogEnable = 25, FogVertex = 26, LightShade = 27, LightSpecular = 28,
    TexBlending = 29, DestinationUpdate = 36, ZCompare = 37, ZUpdate = 38, ZEnable = 39, ClipLeft = 45, ClipTop = 46,
    ClipRight = 47, ClipBottom = 48, Dithering = 49, CullMode = 50, EraseColor = 53, EraseZ = 54, AutoscaleX = 56,
    AutoscaleY = 57, TexUvOffset = 59, ColorKeyEnable = 60, SubtractBlend = 62, TexFactor = 63, TexAddressU = 64,
    TexAddressV = 65, DepthType = 68, TexStage = 69, TexBlend = 70, StencilEnable = 71, StencilCompare = 72,
    StencilReference = 73, StencilReadMask = 74, StencilWriteMask = 75, StencilFail = 76, StencilZFail = 77,
    StencilPass = 78, StencilClear = 80, FogTable = 0x101, BufferFront = 0x104, BufferOverlay = 0x108,
    VertexFormat = 0x109, ChipId = 0x10a, VideoMemory = 0x10b
};
constexpr U FormatS3tc = 0, FormatPalette = 1, Format565 = 2, Format8888 = 3, Format1555 = 4, Format4444 = 5,
            FormatIntensity = 6, FormatLuminance = 7, FormatAlpha = 8, Formats = 9;
// The PCI device of the Savage4, the card MeTaL is known for.
constexpr U Savage4 = 0x8a22, CardMemory = 32u << 20, TextureMemory = 64u << 20;
constexpr U Dxt1 = 0x31545844;
constexpr U VertexX = 1, VertexY = 2, VertexZ = 4, VertexRhw = 8, VertexDiffuse = 0x10, VertexSpecular = 0x20;

bool StageState(U id)
{
    return (id >= TexFilter && id <= TexSelect) || id == ColorKey || id == TexBlending || id == TexUvOffset ||
           id == ColorKeyEnable || (id >= TexAddressU && id <= 66) || id == TexBlend;
}
// The registers of the chip behind MeTaL: addresses, strides and formats of
// memory this driver does not have.
bool ChipRegister(U id)
{
    return id < TexFilter || id == 13 || id == 14 || (id >= 30 && id <= 35) || (id >= 42 && id <= 44) || id == 52 ||
           (id >= 86 && id < 0x100) || (id > 0x100 && id < VertexFormat);
}
float Float(U bits) { float f; memcpy(&f, &bits, 4); return f; }
U Bits(float f) { U u; memcpy(&u, &f, 4); return u; }
U Expand5(U v) { return v << 3 | v >> 2; }
U Argb(U a, U r, U g, U b) { return a << 24 | r << 16 | g << 8 | b; }
U From565(U v) { return Argb(255, Expand5(v >> 11 & 31), (v >> 5 & 63) << 2 | (v >> 9 & 3), Expand5(v & 31)); }

// The sixteen pixels of an S3TC block of 8 bytes.
void DecodeBlock(const unsigned char *p, U (&out)[16])
{
    const U a = p[0] | p[1] << 8, b = p[2] | p[3] << 8;
    U c[4] = {From565(a), From565(b), 0, 0};
    auto mix = [&](U wa, U wb, U sum) {
        U v = 0xff000000u;
        for (U s = 0; s < 24; s += 8) v |= ((c[0] >> s & 255) * wa + (c[1] >> s & 255) * wb) / sum << s;
        return v;
    };
    c[2] = a > b ? mix(2, 1, 3) : mix(1, 1, 2);
    c[3] = a > b ? mix(1, 2, 3) : 0;
    for (U i = 0; i < 16; ++i) out[i] = c[p[4 + i / 4] >> (i % 4 * 2) & 3];
}
} // namespace

Context::Context(Gpu::Backend &gpu, unsigned owner) : gpu(gpu), owner(owner)
{
    for (U i = 0; i < 768; ++i) ramp[i] = (unsigned char)i;
    states[AlphaTexture] = states[DestinationUpdate] = states[ZUpdate] = states[ZEnable] = 1;
    states[BlendSource] = 1;
    states[AlphaCompare] = 7;
    states[ZCompare] = 3;
    states[LightShade] = 1u << 4;
    states[CullMode] = 1u << 2;
    states[EraseZ] = Bits(1.0f);
    states[DepthType] = 1;
    states[TexFactor] = ~0u;
    states[StencilCompare] = 7;
    states[StencilReadMask] = states[StencilWriteMask] = 255;
    states[VertexFormat] = 0xff;   // MTL_VERTEX
    states[ChipId] = Savage4;
    states[VideoMemory] = CardMemory;
    for (auto &s : stage_states)
    {
        s[TexFilter] = s[TexMipmap] = 1;
        s[TexBlending] = 3u << 26;
    }
}
Context::~Context()
{
    for (auto &t : textures) DropTexture(*t.second);
}

void Context::MakeBuffer(Buffer &b)
{
    b.pixels.assign(size_t(width) * size_t(height), 0xff000000u);
    b.surface = Gpu::Surface{};
    b.surface.bits = reinterpret_cast<unsigned char *>(b.pixels.data());
    b.surface.width = width;
    b.surface.height = height;
    b.surface.pitch = width * 4;
    b.surface.bit_count = 32;
    b.surface.r_mask = 0xff0000;
    b.surface.g_mask = 0xff00;
    b.surface.b_mask = 0xff;
    b.surface.a_mask = 0xff000000u;
    b.surface.owner = owner;
    b.surface.handle = next_handle++;
    gpu.Sync(b.surface, true);
}
void Context::DropBuffers(Card::Host &host)
{
    EndBatch();
    host.Show(window, Gpu::Surface{});
    for (auto &b : color)
    {
        if (b.pixels.empty()) continue;
        gpu.Release(b.surface.bits, b.pixels.size() * 4);
        std::vector<unsigned>().swap(b.pixels);
        b.surface = Gpu::Surface{};
    }
    if (depth.bits) gpu.Forget(owner, depth.handle);
    depth = Gpu::Surface{};
}
bool Context::SetMode(int new_width, int new_height, bool screen, Card::Host &host)
{
    if (new_width <= 0 || new_height <= 0 || new_width > 4096 || new_height > 4096) return Fail(ErrorUnsupportedMode);
    if (screen && !host.OpenScreen(new_width, new_height, 32)) return Fail(ErrorUnsupportedMode);
    if (!screen && fullscreen) host.CloseScreen();
    DropBuffers(host);
    fullscreen = screen;
    width = new_width;
    height = new_height;
    states[ClipLeft] = states[ClipTop] = 0;
    states[ClipRight] = states[AutoscaleX] = U(width);
    states[ClipBottom] = states[AutoscaleY] = U(height);
    --states[ClipRight], --states[ClipBottom];
    dirty = true;
    return true;
}
void Context::Close(Card::Host &host)
{
    DropBuffers(host);
    if (fullscreen) host.CloseScreen();
    fullscreen = false;
    for (const auto &b : vertex_buffers) host.Free(b.first);
    vertex_buffers.clear();
}

void Context::Begin()
{
    if (batch) return;
    const auto texture = textures.find(render_texture);
    const bool into = texture != textures.end();
    const Gpu::Surface &target = into ? texture->second->surface : color[render_buffer ? front ^ 1 : front].surface;
    batch = target.bits && gpu.Begin(target, depth.bits && !into ? &depth : nullptr);
    dirty = true;
}
void Context::EndBatch()
{
    Flush();
    if (batch) gpu.End();
    batch = false;
}
bool Context::Erase(unsigned buffers)
{
    EndBatch();
    // MTL_BUF_FRONT 1, _BACK 2, _Z16 10h, _Z24 20h, _STENCIL 40h.
    const U aspects = (buffers & 0x30 ? 2u : 0) | (buffers & 0x40 && depth.stencil_bits ? 4u : 0);
    Gpu::State whole;
    whole.viewport_width = width;
    whole.viewport_height = height;
    bool cleared = false;
    for (U back = 0; back < 2; ++back)
    {
        const bool paint = buffers & (1u << back);
        if (!paint && !(back && aspects && !cleared)) continue;
        Buffer &b = color[back ? front ^ 1 : front];
        if (b.pixels.empty() || !gpu.Begin(b.surface, depth.bits ? &depth : nullptr)) return Fail(ErrorInternal);
        gpu.Clear((paint ? 1u : 0) | (depth.bits ? aspects : 0), states[EraseColor], std::min(std::max(Float(states[EraseZ]), 0.0f), 1.0f),
                  states[StencilClear], nullptr, 0, whole);
        gpu.End();
        cleared = true;
    }
    return true;
}

bool Context::SetState(unsigned id, unsigned value, Card::Host &host)
{
    if (id >= StateCount || ChipRegister(id) || id >= ChipId) return Fail(ErrorInvalidState);
    if (id == TexStage)
    {
        if (value >= Stages) return Fail(ErrorInvalidState);
        stage = states[id] = value;
        return true;
    }
    if (id == TexSelect && value && !textures.count(value)) return Fail(ErrorInvalidState);
    if (id == TexPalette && value && !palettes.count(value)) return Fail(ErrorInvalidState);
    unsigned &kept = StageState(id) ? stage_states[stage][id] : states[id];
    const auto texture = textures.find(stage_states[stage][TexSelect]);
    Combine block;
    if (id == TexBlend)
    {
        // Another combination may stand behind the same address.
        if (!(block.set = host.Read(value, block.words, sizeof block.words))) return Fail(ErrorInvalidState);
        if (combine[stage].set && !memcmp(combine[stage].words + 2, block.words + 2, 24)) return true;
    }
    else if (id == TexPalette)
    {
        palette_waits[stage] = true;
        if (kept == value && (texture == textures.end() || texture->second->palette == value)) return true;
    }
    else if (kept == value) return true;
    Flush();
    kept = value;
    dirty = true;
    switch (id)
    {
    case TexBlend: combine[stage] = block; break;
    case TexBlending: combine[stage].set = false; break;
    case TexAddress: stage_states[stage][TexAddressU] = stage_states[stage][TexAddressV] = value; break;
    case TexPalette:
        if (texture != textures.end()) texture->second->palette = value;
        break;
    case TexSelect:
    {
        // Unreal's driver sets the palette first and the texture after it.
        const auto selected = textures.find(value);
        if (selected == textures.end()) break;
        if (palette_waits[stage]) selected->second->palette = stage_states[stage][TexPalette];
        else stage_states[stage][TexPalette] = selected->second->palette;
        break;
    }
    }
    return true;
}
bool Context::GetState(unsigned id, unsigned out, Card::Host &host)
{
    if (id >= BufferFront && id <= BufferOverlay)
    {
        // There is no DirectDraw surface behind the buffers.
        const U none = 0;
        host.Write(out, &none, 4);
        return Fail(ErrorInvalidState);
    }
    if (id >= StateCount || ChipRegister(id)) return Fail(ErrorInvalidState);
    const U value = StageState(id) ? stage_states[stage][id] : states[id];
    return host.Write(out, &value, 4) || Fail(ErrorInternal);
}

// One texture stage in Direct3D's terms.
bool Context::StageStates(unsigned at, bool textured)
{
    enum : U { ColorOp = 1, ColorArg1, ColorArg2, AlphaOp, AlphaArg1, AlphaArg2, Disable = 1, Select1, Select2, Modulate,
               Add = 7, AddSigned = 8, BlendTexture = 13, Diffuse = 0, Current = 1, Texel = 2 };
    U *s = state.stage[at];
    const U *own = stage_states[at];
    const Combine &c = combine[at];
    memset(s, 0, sizeof state.stage[at]);
    s[ColorOp] = Disable;
    s[AlphaOp] = Disable;
    if (!textured && !c.set && at) return true;
    auto set = [&](U color, U color1, U color2, U alpha, U alpha1, U alpha2) {
        s[ColorOp] = color, s[ColorArg1] = color1, s[ColorArg2] = color2;
        s[AlphaOp] = alpha, s[AlphaArg1] = alpha1, s[AlphaArg2] = alpha2;
    };
    const U before = at ? Current : Diffuse;
    if (!textured && !at) set(Select1, Diffuse, 0, Select1, Diffuse, 0);
    else if (!c.set) switch (own[TexBlending] >> 26)
    {
    case 0: set(Select1, Texel, before, Select2, Texel, before); break;        // DECAL
    case 1: set(Modulate, Texel, before, Select1, Texel, before); break;       // MODULATE
    case 2: set(BlendTexture, Texel, before, Select2, Texel, before); break;   // DECAL_ALPHA
    case 3: set(Modulate, Texel, before, Modulate, Texel, before); break;      // MODULATE_ALPHA
    case 6: set(Select1, Texel, before, Select1, Texel, before); break;        // COPY
    default: return Fail(ErrorInvalidState);
    }
    else
        for (U alpha = 0; alpha < 2; ++alpha)
        {
            const U *w = c.words + 2 + alpha * 3, op = w[2] & ~0x80u;   // MTL_TEXOP_CLAMP, which every result is
            static const U sources[] = {Texel, Diffuse, 3, Current, 4};    // MTL_TEXARG, in D3DTA_
            if ((w[0] & 255) > 3 || (w[1] & 255) > 4) return Fail(ErrorInvalidState);
            U *to = s + (alpha ? AlphaOp : ColorOp);
            for (U i = 0; i < 2; ++i) to[1 + i] = sources[w[i] & 255] | (w[i] & 0x100 ? 16 : 0) | (w[i] & 0x200 ? 32 : 0);
            // The first operand times the second or 255, plus nothing or the second.
            const U scale = op >> 20 & 3, sum = op & ~(3u << 20);
            if (sum == 0 && scale < 3) to[0] = Modulate + scale;
            else if (scale) return Fail(ErrorInvalidState);
            else if (sum == 4) to[0] = Select1;
            else if ((sum & 1 || (sum & 6) == 2) && (sum & ~7u) == 8) to[0] = Select2;
            else if (sum == 12) to[0] = Add;
            else if (sum == (12 | 1u << 19)) to[0] = AddSigned;
            else return Fail(ErrorInvalidState);
        }
    s[11] = at;
    auto address = [](U model) { const U m = model >> 14 & 3; return m == 0 ? 1u : m == 1 ? 3u : 2u; };
    s[13] = address(own[TexAddressU]);
    s[14] = address(own[TexAddressV]);
    const U filter = own[TexFilter], mipmap = own[TexMipmap];
    s[16] = s[17] = filter ? 2 : 1;
    s[18] = mipmap == 1 ? 1 : mipmap == 2 || filter == 3 ? 3 : 2;
    s[19] = Bits(float((signed char)own[TexMipmapBias]) / 16.0f);
    return true;
}
// The texture of a stage as the backend samples it now.
const Gpu::Surface *Context::Bind(unsigned at)
{
    const U *own = stage_states[at];
    const auto found = textures.find(own[TexSelect]);
    if (!own[TexEnable] || found == textures.end()) return nullptr;
    Texture &t = *found->second;
    Gpu::Surface &s = t.surface;
    const bool keyed = own[ColorKeyEnable] && (t.format == FormatPalette || t.format == Format565);
    const auto palette = palettes.find(t.palette);
    const bool indexed = t.format == FormatPalette && palette != palettes.end();
    const U key = keyed ? own[ColorKey] & 0xffff : ~0u, generation = indexed ? palette->second.generation : 0;
    if (t.shown_key != key || t.shown_palette != t.palette || t.shown_generation != generation)
    {
        t.shown_key = key;
        t.shown_palette = t.palette;
        t.shown_generation = generation;
        ++s.generation;
        s.color_key = keyed;
        s.key_low = s.key_high = From565(key & 0xffff);
        if (indexed)
        {
            s.palette = palette->second.entries;
            s.palette_alpha = palette->second.format != 0;
            const U *first = palette->second.entries, *last = first + 256, wanted = s.key_low;
            const U *hit = std::find_if(first, last, [&](U c) { return !((c ^ wanted) & 0xf8fcf8); });
            s.color_key = keyed && hit != last;
            s.key_low = s.key_high = U(hit - first);
        }
    }
    if (t.format == FormatPalette && !indexed) return nullptr;
    return &s;
}
void Context::Prepare()
{
    dirty = false;
    U *r = state.render;
    r[7] = states[ZEnable] && depth.bits;
    r[14] = states[ZEnable] && states[ZUpdate];
    r[23] = (states[ZCompare] & 7) + 1;
    r[8] = states[LightShade] & (1u << 6) ? 2 : 3;
    r[9] = states[LightShade] & (1u << 5) ? 1 : 2;
    r[15] = states[AlphaTest] != 0;
    r[24] = states[AlphaReference] & 255;
    r[25] = (states[AlphaCompare] & 7) + 1;
    static const U source[] = {1, 2, 9, 10, 5, 6, 7, 8}, destination[] = {1, 2, 3, 4, 5, 6, 7, 8};   // D3DBLEND_
    r[19] = source[states[BlendSource] & 7];
    r[20] = destination[states[BlendDestination] & 7];
    r[171] = 1;
    if (states[SubtractBlend]) r[19] = r[20] = 2, r[171] = 3;
    r[27] = r[19] != 2 || r[20] != 1;
    r[22] = std::max(states[CullMode] >> 2 & 3, 1u);
    r[26] = states[Dithering] != 0;
    // shortcut: fog from the table (MTL_ST_FOG_TABLE) is not drawn, as no published text says which end of it is clear; when a program that uses it is at hand.
    r[28] = states[FogEnable] && states[FogVertex];
    r[34] = states[FogColor];
    r[29] = states[LightSpecular] != 0;
    r[60] = states[TexFactor];
    r[168] = states[DestinationUpdate] ? 15 : 0;
    r[52] = states[StencilEnable] != 0;
    r[53] = (states[StencilFail] & 7) + 1;
    r[54] = (states[StencilZFail] & 7) + 1;
    r[55] = (states[StencilPass] & 7) + 1;
    r[56] = (states[StencilCompare] & 7) + 1;
    r[57] = states[StencilReference];
    r[58] = states[StencilReadMask];
    r[59] = states[StencilWriteMask];
    r[41] = 0;
    const auto target = textures.find(render_texture);
    state.viewport_width = target == textures.end() ? width : target->second->surface.width;
    state.viewport_height = target == textures.end() ? height : target->second->surface.height;
    r[174] = 1;
    state.scissor[0] = int(states[ClipLeft]);
    state.scissor[1] = int(states[ClipTop]);
    state.scissor[2] = int(states[ClipRight]) + 1;
    state.scissor[3] = int(states[ClipBottom]) + 1;
    used_stages = 0;
    for (U i = 0; i < Stages; ++i)
    {
        const Gpu::Surface *texture = Bind(i);
        Gpu::Surface opaque;
        if (texture && !states[AlphaTexture])
        {
            // The same texture without its alpha is another one to the backend.
            opaque = *texture;
            opaque.handle |= 0x80000000u;
            opaque.palette_alpha = false;
            opaque.a_mask = 0;
            texture = &opaque;
        }
        gpu.SetTexture(i, texture);
        if (texture && texture->color_key) r[41] = 1;
        if (!StageStates(i, texture != nullptr)) memset(state.stage[i], 0, sizeof state.stage[i]);
        if (state.stage[i][1] <= 1) break;
        used_stages = i + 1;
        palette_waits[i] = false;
    }
}

bool Context::Draw(unsigned primitive, unsigned count, unsigned address, unsigned index_address, Card::Host &host)
{
    primitive &= 0xff;
    const U format = states[VertexFormat];
    if (primitive > 3 || count > 65535 || (format & 11) != 11 || format >> 22) return Fail(ErrorInternal);
    if (count < (primitive == 3 ? 2u : 3u)) return true;
    // The fields of a vertex lie in the order of their bits.
    int field[22];
    U words = 0;
    for (U i = 0; i < 22; ++i) field[i] = format & (1u << i) ? int(words++) : -1;
    U vertex_count = count;
    guest_indices.clear();
    if (index_address)
    {
        guest_indices.resize(count);
        if (!host.Read(index_address, guest_indices.data(), count * 2)) return Fail(ErrorInternal);
        vertex_count = *std::max_element(guest_indices.begin(), guest_indices.end()) + 1u;
    }
    guest.resize(size_t(vertex_count) * words * 4);
    if (!host.Read(address, guest.data(), vertex_count * words * 4)) return Fail(ErrorInternal);
    const U kind = primitive == 3 ? Gpu::LineList : Gpu::TriangleList;
    if (kind != pending_primitive || (!vertices.empty() && vertices.size() / 14 + vertex_count > 65535)) Flush();
    if (dirty) Flush();
    Begin();
    if (!batch) return Fail(ErrorInactive);
    if (dirty) Prepare();
    pending_primitive = kind;
    // The layout the backends take without a conversion has two textures.
    const U sets = std::max(used_stages, 2u), floats = 6 + sets * 4, first = U(vertices.size() / floats);
    vertices.resize(vertices.size() + size_t(vertex_count) * floats);
    float *to = vertices.data() + size_t(first) * floats;
    const float xscale = 2.0f / float(state.viewport_width), yscale = 2.0f / float(state.viewport_height);
    const bool by_w = field[2] < 0 || !states[DepthType];
    float half[Stages][2] = {};
    for (U s = 0; s < used_stages; ++s)
        if (stage_states[s][TexUvOffset])
            if (const auto t = textures.find(stage_states[s][TexSelect]); t != textures.end())
                half[s][0] = 0.5f / float(t->second->surface.width), half[s][1] = 0.5f / float(t->second->surface.height);
    for (U i = 0; i < vertex_count; ++i, to += floats)
    {
        const unsigned char *p = guest.data() + size_t(i) * words * 4;
        auto value = [&](int at) { float f; memcpy(&f, p + at * 4, 4); return f; };
        const float rhw = value(field[3]), w = rhw > 0 ? 1.0f / rhw : 1.0f;
        // Without a Z the card compares W; 1 - 1/w has the same order and is straight on the screen.
        // shortcut: a W below 1 counts as 1, the near plane of Unreal's scenes; when a program draws nearer.
        const float z = std::min(std::max(by_w ? 1.0f - rhw : value(field[2]), 0.0f), 1.0f);
        to[0] = ((value(field[0]) + 0.5f) * xscale - 1.0f) * w;
        to[1] = (1.0f - (value(field[1]) + 0.5f) * yscale) * w;
        to[2] = z * w;
        to[3] = w;
        const U white = ~0u, black = 0xff000000u;
        memcpy(to + 4, field[4] >= 0 ? p + field[4] * 4 : reinterpret_cast<const unsigned char *>(&white), 4);
        memcpy(to + 5, field[5] >= 0 ? p + field[5] * 4 : reinterpret_cast<const unsigned char *>(&black), 4);
        for (U s = 0; s < sets; ++s)
        {
            float *t = to + 6 + s * 4;
            const int u = field[6 + s * 2], v = field[7 + s * 2];
            t[0] = u >= 0 ? value(u) + half[s][0] : 0.0f;
            t[1] = v >= 0 ? value(v) + half[s][1] : 0.0f;
            t[2] = 0.0f;
            t[3] = 1.0f;
        }
    }
    auto index = [&](U i) { indices.push_back((unsigned short)(first + (index_address ? guest_indices[i] : i))); };
    if (primitive == 0 || primitive == 3)
        for (U i = 0, end = count - count % (primitive ? 2 : 3); i < end; ++i) index(i);
    else
        for (U i = 0; i + 2 < count; ++i)
        {
            const bool fan = primitive == 2, odd = !fan && i & 1;
            index(fan ? 0 : i + odd);
            index(fan ? i + 1 : i + !odd);
            index(i + 2);
        }
    return true;
}
void Context::Flush()
{
    if (batch && !indices.empty())
    {
        const U sets = std::max(used_stages, 2u);
        Gpu::Draw draw;
        draw.primitive = pending_primitive;
        draw.fvf = 0x4002 | 0x40 | 0x80 | sets << 8;   // clip space, both colours, the textures
        for (U i = 0; i < sets; ++i) draw.fvf |= 2u << (16 + 2 * i);
        draw.stride = 24 + 16 * sets;
        draw.vertices = reinterpret_cast<const unsigned char *>(vertices.data());
        draw.vertex_count = U(vertices.size() * 4 / draw.stride);
        draw.indices = indices.data();
        draw.index_count = U(indices.size());
        draw.primitive_count = draw.index_count / (pending_primitive == Gpu::LineList ? 2 : 3);
        gpu.Draw(draw, state);
    }
    vertices.clear();
    indices.clear();
}

// A source pixel of a MTL_LOGTEX_ format as ARGB; the format is one Upload took.
unsigned Context::Decode(unsigned format, const unsigned char *p) const
{
    const U v = p[0] | p[1] << 8;
    switch (format)
    {
    case 3: return From565(v);
    case 4: return Argb(p[3], p[2], p[1], p[0]);
    case 5: return Argb(v & 0x8000 ? 255 : 0, Expand5(v >> 10 & 31), Expand5(v >> 5 & 31), Expand5(v & 31));
    case 6: return Argb((v >> 12) * 17, (v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17);
    case 7: return p[0] * 0x01010101u;
    case 9: return Argb(p[3], p[0], p[1], p[2]);
    case 10: return 0xff000000u | p[0] * 0x010101u;
    default: return U(p[0]) << 24 | 0xffffff;
    }
}
// What is left of a colour in a texture of the card's format.
unsigned Context::Native(unsigned format, unsigned argb)
{
    switch (format)
    {
    case Format565: return argb | 0xff000000u;
    case Format1555: return (argb & 0xffffff) | (argb >> 31 ? 0xff000000u : 0);
    case FormatIntensity: return (argb >> 16 & 255) * 0x01010101u;
    case FormatLuminance: return 0xff000000u | (argb >> 16 & 255) * 0x010101u;
    case FormatAlpha: return argb | 0xffffff;
    default: return argb;
    }
}
// Gives a texture the bytes for all its levels; the levels are counted.
void Context::Layout(Texture &t, unsigned fourcc, unsigned bits)
{
    Gpu::Surface &s = t.surface;
    s.fourcc = fourcc;
    s.bit_count = bits;
    s.indexed = bits == 8;
    s.r_mask = bits == 32 ? 0xff0000 : 0;
    s.g_mask = bits == 32 ? 0xff00 : 0;
    s.b_mask = bits == 32 ? 0xff : 0;
    s.a_mask = bits == 32 ? 0xff000000u : 0;
    size_t at[Gpu::Surface::MaxLevels + 1], total = 0;
    int pitches[Gpu::Surface::MaxLevels + 1];
    for (U i = 0; i <= s.level_count; ++i)
    {
        const int w = std::max(s.width >> i, 1), h = std::max(s.height >> i, 1);
        at[i] = total;
        pitches[i] = fourcc ? (w + 3) / 4 * 8 : w * int(bits / 8);
        total += size_t(pitches[i]) * size_t(fourcc ? (h + 3) / 4 : h);
    }
    t.bytes.assign(total, 0);
    s.bits = t.bytes.data();
    s.pitch = pitches[0];
    for (U i = 1; i <= s.level_count; ++i)
        s.levels[i - 1] = {t.bytes.data() + at[i], std::max(s.width >> i, 1), std::max(s.height >> i, 1), pitches[i], 0};
}
// An S3TC texture that gets pixels of another kind keeps them all as ARGB.
void Context::Expand(Texture &t)
{
    const Gpu::Surface old = t.surface;
    const std::vector<unsigned char> blocks = std::move(t.bytes);
    gpu.Release(old.bits, blocks.size());
    Layout(t, 0, 32);
    size_t from = 0;
    for (U level = 0; level <= old.level_count; ++level)
    {
        const int w = std::max(old.width >> level, 1), h = std::max(old.height >> level, 1);
        U *to = reinterpret_cast<U *>(level ? t.surface.levels[level - 1].bits : t.surface.bits);
        for (int y = 0; y < h; y += 4)
            for (int x = 0; x < w; x += 4, from += 8)
            {
                U pixels[16];
                DecodeBlock(blocks.data() + from, pixels);
                for (int i = 0; i < 16; ++i)
                    if (x + i % 4 < w && y + i / 4 < h) to[size_t(y + i / 4) * w + x + i % 4] = pixels[i];
            }
    }
}
bool Context::CreateTexture(const unsigned *a, Card::Host &host)
{
    // (format, width, stride, height, levels, source format, data, handle)
    const U format = a[0] & 0xffff, count = a[4];
    U size[2] = {2, 2};
    for (U i = 0; i < 2; ++i)
        while (size[i] < a[i ? 3 : 1] && size[i] < 4096) size[i] <<= 1;
    U levels = 1;
    while (std::max(size[0], size[1]) >> levels) ++levels;
    if (format >= Formats || size[0] > 2048 || size[1] > 2048 || !count || count > levels) return Fail(ErrorInternal);
    static const U bits[Formats] = {4, 8, 16, 32, 16, 16, 8, 8, 8};
    const U card_bytes = size[0] * size[1] * bits[format] / 8 * (count > 1 ? 4 : 3) / 3;
    if (texture_bytes + card_bytes > TextureMemory) return Fail(ErrorNoVideoMemory);
    auto made = std::make_unique<Texture>();
    Texture &t = *made;
    t.format = format;
    t.card_bytes = card_bytes;
    t.palette = format == FormatPalette ? last_palette : 0;
    t.surface.width = int(size[0]);
    t.surface.height = int(size[1]);
    t.surface.level_count = count - 1;
    t.surface.owner = owner;
    t.surface.handle = next_handle;
    Layout(t, format == FormatS3tc && gpu.CompressedTextures() ? Dxt1 : 0, format == FormatPalette ? 8 : format == FormatS3tc && gpu.CompressedTextures() ? 0 : 32);
    if (a[6] && !Upload(t, a[5], 0, 0, a[1], a[2], a[3], 0, a[5] & 0x80000000u ? 1 : count, a[6], host)) return false;
    if (!host.Write(a[7], &next_handle, 4)) return Fail(ErrorInternal);
    texture_bytes += card_bytes;
    textures[next_handle++] = std::move(made);
    return true;
}
bool Context::Upload(Texture &t, unsigned format, unsigned x, unsigned y, unsigned w, unsigned stride, unsigned h,
                     unsigned level, unsigned count, unsigned address, Card::Host &host)
{
    const bool automatic = format & 0x80000000u;
    const U source = format >> 4 & 15;
    static const U bytes[16] = {0, 0, 1, 2, 4, 2, 2, 1, 0, 4, 1, 1};
    const bool blocks = source == 1;
    // shortcut: MTL_LOGTEX_INTENSITY_ALPHA is refused, no published text says where its alpha lies; when a program uses it.
    if ((!blocks && !bytes[source]) || !address || !w || !h || w > 2048 || h > 2048) return Fail(ErrorInternal);
    if (!count || level > t.surface.level_count || count > t.surface.level_count + 1 - level) return Fail(ErrorInternal);
    if ((t.format == FormatPalette) != (source == 2) && t.format == FormatPalette) return Fail(ErrorInternal);
    if (automatic && t.format == FormatPalette && level + count <= t.surface.level_count) return Fail(ErrorInternal);
    if (blocks && (x | y) & 3) return Fail(ErrorInternal);
    Flush();
    dirty = true;
    if (t.surface.fourcc && (!blocks || automatic)) Expand(t);
    const auto palette = palettes.find(t.palette ? t.palette : last_palette);
    if (source == 2 && t.format != FormatPalette && palette == palettes.end()) return Fail(ErrorInternal);
    Gpu::Surface &s = t.surface;
    ++s.generation;
    auto view = [&](U at) { return at ? s.levels[at - 1] : Gpu::Surface::Level{s.bits, s.width, s.height, s.pitch, 0}; };
    const U last = level + count;
    for (; level < last; ++level)
    {
        const auto to = view(level);
        const U tight = blocks ? (w + 3) / 4 * 8 : w * bytes[source], rows = blocks ? (h + 3) / 4 : h;
        // The stride is that of one line of pixels, for blocks as well.
        const U pitch = std::max(blocks ? stride * 4 : stride, tight);
        const U edge = blocks ? 3 : 0;
        if (x + w > ((U(to.width) + edge) & ~edge) || y + h > ((U(to.height) + edge) & ~edge)) return Fail(ErrorInternal);
        guest.resize(tight);
        for (U row = 0; row < rows; ++row)
        {
            if (!host.Read(address + row * pitch, guest.data(), tight)) return Fail(ErrorInternal);
            if (s.fourcc) memcpy(to.bits + size_t(y / 4 + row) * to.pitch + x / 4 * 8, guest.data(), tight);
            else if (s.indexed) memcpy(to.bits + size_t(y + row) * to.pitch + x, guest.data(), tight);
            else if (blocks)
                for (U column = 0; column < w; column += 4)
                {
                    U pixels[16];
                    DecodeBlock(guest.data() + column * 2, pixels);
                    for (U i = 0; i < 16; ++i)
                    {
                        const U px = x + column + i % 4, py = y + row * 4 + i / 4;
                        if (px < U(to.width) && py < U(to.height))
                            reinterpret_cast<U *>(to.bits + size_t(py) * to.pitch)[px] = Native(t.format, pixels[i]);
                    }
                }
            else
            {
                U *line = reinterpret_cast<U *>(to.bits + size_t(y + row) * to.pitch) + x;
                for (U column = 0; column < w; ++column)
                {
                    const unsigned char *p = guest.data() + column * bytes[source];
                    // Decode reads two bytes even of a pixel of one.
                    unsigned char pixel[4] = {};
                    memcpy(pixel, p, bytes[source]);
                    line[column] = Native(t.format, source == 2 ? palette->second.entries[*p] : Decode(source, pixel));
                }
            }
        }
        address += pitch * rows;
        x /= 2, y /= 2, stride /= 2;
        w = std::max(w / 2, 1u), h = std::max(h / 2, 1u);
    }
    for (; automatic && level <= s.level_count; ++level)
    {
        const auto from = view(level - 1), to = view(level);
        for (int row = 0; row < to.height; ++row)
            for (int column = 0; column < to.width; ++column)
            {
                U sum[4] = {};
                for (int i = 0; i < 4; ++i)
                {
                    const int px = std::min(column * 2 + (i & 1), from.width - 1), py = std::min(row * 2 + (i >> 1), from.height - 1);
                    const U c = reinterpret_cast<const U *>(from.bits + size_t(py) * from.pitch)[px];
                    for (U j = 0; j < 4; ++j) sum[j] += c >> (8 * j) & 255;
                }
                U c = 0;
                for (U j = 0; j < 4; ++j) c |= (sum[j] + 2) / 4 << (8 * j);
                reinterpret_cast<U *>(to.bits + size_t(row) * to.pitch)[column] = c;
            }
    }
    return true;
}
void Context::DropTexture(Texture &t)
{
    gpu.Release(t.surface.bits, t.bytes.size());
    gpu.Forget(owner, t.surface.handle);
    gpu.Forget(owner, t.surface.handle | 0x80000000u);
    texture_bytes -= t.card_bytes;
}

bool Context::Gamma(unsigned address, Card::Host &host)
{
    // MTL_GAMMA_CONTROL: the ramp to set, the place for the one in use, and
    // the exponents that count without a ramp.
    U control[5], colors[256];
    if (!host.Read(address, control, sizeof control)) return Fail(ErrorInternal);
    if (control[0])
    {
        if (!host.Read(control[0], colors, sizeof colors)) return Fail(ErrorInternal);
        for (U i = 0; i < 768; ++i) ramp[i] = (unsigned char)(colors[i % 256] >> (16 - i / 256 * 8));
    }
    else
        for (U c = 0; c < 3; ++c)
        {
            const float value = Float(control[2 + c]);
            for (U i = 0; i < 256 && value > 0; ++i)
                ramp[c * 256 + i] = (unsigned char)(std::pow(float(i) / 255.0f, 1.0f / value) * 255.0f + 0.5f);
        }
    host.Gamma(ramp);
    for (U i = 0; i < 256; ++i) colors[i] = Argb(255, ramp[i], ramp[256 + i], ramp[512 + i]);
    return !control[1] || host.Write(control[1], colors, sizeof colors) || Fail(ErrorInternal);
}

unsigned Context::Call(unsigned method, const unsigned *a, Card::Host &host)
{
    auto texture = [&](U handle) { const auto t = textures.find(handle); return t == textures.end() ? nullptr : t->second.get(); };
    switch (method)
    {
    case mtlGetError: return error;
    case mtlSetDisplayModeWindow:
        window = a[0];
        return SetMode(int(a[3]), int(a[4]), false, host);
    case mtlMoveWindow: return 1;   // the picture goes where the window is
    case mtlResizeWindow:
    {
        if (a[2] & 1) return 1;   // minimised
        const bool had = depth.bits != nullptr;
        if (fullscreen || !SetMode(int(a[0]), int(a[1]), false, host)) return Fail(ErrorUnsupportedMode);
        const unsigned again[] = {had ? 0x63u : 3u};
        return Call(mtlCreateBuffers, again, host);
    }
    case mtlSetDisplayMode:
    {
        // MTL_MODE, 16 and 32 bits alike: the buffers always have 32.
        static const unsigned short modes[26][2] = {
            {320, 200}, {512, 384}, {640, 400}, {640, 480}, {800, 600}, {320, 200}, {512, 384}, {640, 400}, {640, 480},
            {1024, 768}, {800, 600}, {320, 240}, {320, 240}, {400, 300}, {400, 300}, {1024, 768}, {1152, 864}, {1152, 864},
            {1280, 1024}, {1280, 1024}, {1600, 1200}, {1600, 1200}, {720, 480}, {720, 480}, {720, 576}, {720, 576}};
        window = a[0];
        return a[1] < 26 ? SetMode(modes[a[1]][0], modes[a[1]][1], true, host) : Fail(ErrorUnsupportedMode);
    }
    case mtlInitAutoscaleMode: return 1;   // the area shrinks for a slow card only
    case mtlCreateBuffers:
        if (!width || !(a[0] & 1)) return Fail(ErrorUnsupportedMode);
        DropBuffers(host);
        for (auto &b : color) MakeBuffer(b);
        front = 0;
        render_buffer = a[0] & 6 ? 1 : 0;
        render_texture = 0;
        if (a[0] & 0x30)
        {
            depth.depth = depth.gpu_only_depth = true;
            depth.bits = reinterpret_cast<unsigned char *>(&depth_word);
            depth.width = width;
            depth.height = height;
            depth.pitch = width * 4;
            depth.bit_count = 32;
            depth.z_bits = 24;
            depth.stencil_bits = 8;
            depth.owner = owner;
            depth.handle = next_handle++;
        }
        return 1;
    case mtlSetRenderBuffer:
        EndBatch();
        render_buffer = a[0] == 1;
        render_texture = 0;
        return 1;
    case mtlSwapBuffers:
        EndBatch();
        if (color[0].pixels.empty()) return Fail(ErrorInternal);
        if (fullscreen) front ^= 1;
        host.Show(window, color[fullscreen ? front : front ^ 1].surface);
        host.Pace();
        return 1;
    case mtlSetEraseValueBuffers: states[EraseZ] = a[0]; return 1;
    case mtlEraseBuffers: return Erase(a[0]);
    case mtlDestroyBuffers: DropBuffers(host); return 1;
    case mtlCreateVertexbuffer:
    {
        const U bytes = a[1] && a[1] <= 65536 ? a[1] * 88 : 0, address = bytes ? host.Allocate(bytes) : 0;
        if (!address) return Fail(ErrorNoVideoMemory);
        vertex_buffers[address] = a[1];
        return host.Write(a[2], &address, 4) || Fail(ErrorInternal);
    }
    case mtlLockVertexbuffer: return (vertex_buffers.count(a[0]) && host.Write(a[1], &a[0], 4)) || Fail(ErrorInternal);
    case mtlUnlockVertexbuffer: return vertex_buffers.count(a[0]) || Fail(ErrorInternal);
    case mtlDestroyVertexbuffer:
        if (!vertex_buffers.erase(a[0])) return Fail(ErrorInternal);
        host.Free(a[0]);
        return 1;
    case mtlCreatePalette:
    {
        if (a[0] > 2 || !a[1] || a[1] > 256) return Fail(ErrorInternal);
        if (!host.Write(a[2], &next_handle, 4)) return Fail(ErrorInternal);
        Palette &p = palettes[next_handle];
        p.format = a[0];
        p.count = a[1];
        std::fill(std::begin(p.entries), std::end(p.entries), 0xff000000u);
        last_palette = next_handle++;
        return 1;
    }
    case mtlReadPalette:
    case mtlWritePalette:
    {
        const auto found = palettes.find(a[0]);
        if (found == palettes.end() || a[1] >= found->second.count || a[2] > found->second.count - a[1]) return Fail(ErrorInternal);
        Palette &p = found->second;
        if (method == mtlReadPalette) return host.Write(a[3], p.colors + a[1], a[2] * 4) || Fail(ErrorInternal);
        Flush();
        dirty = true;
        ++p.generation;
        if (!host.Read(a[3], p.colors + a[1], a[2] * 4)) return Fail(ErrorInternal);
        for (U i = a[1]; i < a[1] + a[2]; ++i)
            p.entries[i] = Native(p.format == 0 ? Format565 : p.format == 1 ? Format1555 : Format4444, p.colors[i]);
        return 1;
    }
    case mtlDestroyPalette:
        Flush();
        dirty = true;
        if (last_palette == a[0]) last_palette = 0;
        return palettes.erase(a[0]) ? 1 : Fail(ErrorInternal);
    case mtlCreateTexture: return CreateTexture(a, host);
    case mtlCreateRenderTexture:
    {
        const unsigned create[] = {Format8888, a[0], 0, a[1], 1, 0, 0, a[3]};
        return CreateTexture(create, host);
    }
    case mtlUpdateTexture:
        if (Texture *t = texture(a[0])) return Upload(*t, a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], host);
        return Fail(ErrorInternal);
    case mtlCopyTexture:
    {
        Texture *to = texture(a[0]), *from = texture(a[1]);
        if (!to || !from || to->format != from->format || to->surface.width != from->surface.width ||
            to->surface.height != from->surface.height || to->surface.level_count != from->surface.level_count ||
            to->surface.fourcc != from->surface.fourcc) return Fail(ErrorInternal);
        EndBatch();
        gpu.Sync(from->surface, false);
        gpu.Sync(to->surface, true);
        std::copy(from->bytes.begin(), from->bytes.end(), to->bytes.begin());
        ++to->surface.generation;
        dirty = true;
        return 1;
    }
    case mtlSetRenderTexture:
        if (!texture(a[0]) || texture(a[0])->surface.bit_count != 32) return Fail(ErrorInternal);
        EndBatch();
        render_texture = a[0];
        return 1;
    case mtlDestroyTexture:
    {
        Texture *t = texture(a[0]);
        if (!t) return Fail(ErrorInternal);
        if (render_texture == a[0]) EndBatch(), render_texture = 0;
        Flush();
        dirty = true;
        for (U i = 0; i < Stages; ++i)
            if (stage_states[i][TexSelect] == a[0]) stage_states[i][TexSelect] = 0, gpu.SetTexture(i, nullptr);
        DropTexture(*t);
        textures.erase(a[0]);
        return 1;
    }
    case mtlBeginDraw:
        if (color[0].pixels.empty()) return Fail(ErrorInactive);
        return 1;
    case mtlEndDraw:
        EndBatch();
        if (!render_buffer && !render_texture && !color[0].pixels.empty()) host.Show(window, color[front].surface);
        return 1;
    case mtlPrimitiveDraw: return Draw(a[0], a[1], a[2], 0, host);
    case mtlIndexedDraw: return a[2] ? Draw(a[0], a[1], a[3], a[2], host) : Fail(ErrorInternal);
    case mtlVBPrimitiveDraw:
    {
        U words = 0;
        for (U format = states[VertexFormat]; format; format &= format - 1) ++words;
        const auto b = vertex_buffers.find(a[3]);
        if (b == vertex_buffers.end() || a[1] > b->second || a[2] > b->second - a[1]) return Fail(ErrorInternal);
        return Draw(a[0], a[2], a[3] + a[1] * words * 4, 0, host);
    }
    case mtlVBIndexedDraw: return a[2] && vertex_buffers.count(a[3]) ? Draw(a[0], a[1], a[3], a[2], host) : Fail(ErrorInternal);
    case mtlSetState: return SetState(a[0], a[1], host);
    case mtlSetStateEx:
        for (U i = 0; i < a[0]; ++i)
        {
            unsigned pair[2];
            if (!host.Read(a[1] + i * 8, pair, 8)) return Fail(ErrorInternal);
            if (!SetState(pair[0], pair[1], host)) return 0;
        }
        return 1;
    case mtlGetState: return GetState(a[0], a[1], host);
    case mtlGetCaps:
    {
        // The name of the chip only: the bits of the other fields were never published.
        U caps[11] = {};
        if (!host.Read(a[0], caps, 4) || caps[0] < sizeof caps) return Fail(ErrorInternal);
        memcpy(caps + 1, "SAVAGE4", 8);
        return host.Write(a[0], caps, sizeof caps) || Fail(ErrorInternal);
    }
    case mtlXenterCritical: return 1;
    case mtlXleaveCritical: return 0;
    case mtlGamma: return Gamma(a[0], host);
    default: return Fail(ErrorInternal);   // the chip's registers and command queue
    }
}
} // namespace Metal
