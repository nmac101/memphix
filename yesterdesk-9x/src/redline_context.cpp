// SPDX-License-Identifier: GPL-2.0-or-later
// RRedline on Gpu::Backend: see src/redline_context.h and docs/RREDLINE.md.
// A program builds lists of packets, by hand or through the functions of
// REDLINE.DLL, which write the same packets here; a list draws when it is
// issued. The memory of the board is guest memory, so a locked buffer is it.
#include "redline_context.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace RRedline
{
#define REDLINE_INFO(name, words, routine) {#name, words, routine},
const FunctionInfo Functions[FunctionCount] = {REDLINE_EXPORTS(REDLINE_INFO) VERITE_EXPORTS(REDLINE_INFO) REDLINE_EXTENSIONS(REDLINE_INFO)};
#undef REDLINE_INFO
namespace
{
using U = unsigned;
enum : U
{
    Success = 500, ParameterError = 501, AllocationFailed = 502, BufferAvailable = 504, BufferTooSmall = 505,
    CannotIssue = 509, CannotGetBoard = 512, NoError = 514, CannotSetMode = 523, CannotBlit = 547, BadFormat = 550,
    InvalidBuffer = 552, CannotGetDc = 554, CannotReleaseDc = 555, OutOfVideoMemory = 561, FullscreenOnly = 625,
    VlSuccess = 600, VlParameterError = 601, VlAllocationFailed = 602, VlBadFormat = 603, VlAddFailed = 624,
    VlRequiresBackBuffer = 627, VlNoError = 629, VlOpenFailed = 630, VlFailed = 634
};
const struct { U code; const char *name; } Codes[] = {
    {500, "V_SUCCESS"}, {501, "V_PARAM_ERROR"}, {502, "V_ALLOC_FAILED"}, {503, "V_CMDBUFFER_INUSE"}, {504, "V_CMDBUFFER_AVAIL"},
    {505, "V_CMDBUFFER_TOO_SMALL"}, {506, "V_CMDBUFFER_NO_DMAENTRIES"}, {508, "V_LOCK_PAGES_FAILED"},
    {509, "V_CANNOT_ISSUE_COMMANDS"}, {510, "V_CANNOT_SWAP_WINDOWED_SURFACES"}, {511, "V_CANNOT_LOAD_UCODE"},
    {512, "V_CANNOT_GET_BOARDINFO"}, {514, "V_NO_ERROR"}, {518, "V_FAILED"}, {523, "V_DD_SETDISPLAYMODE"},
    {547, "V_DD_BLT"}, {550, "V_BAD_PIXFMT"}, {552, "V_INVALID_BUFFER"}, {554, "V_DD_GETDC"}, {555, "V_DD_RELEASEDC"},
    {561, "V_OUT_OF_VIDEO_MEMORY"}, {625, "V_FULLSCREEN_MODE_ONLY"},
    {600, "VL_SUCCESS"}, {601, "VL_PARAM_ERROR"}, {602, "VL_ALLOC_FAILED"}, {603, "VL_BAD_PIXFMT"}, {624, "VL_ADDTOCMDLIST_FAILED"},
    {625, "VL_FULLSCREEN_MODE_ONLY"}, {627, "VL_REQUIRES_BACK_BUFFER"}, {629, "VL_NO_ERROR"}, {630, "VL_OPEN_FAILED"},
    {632, "VL_CANNOT_GET_HANDLE"}, {634, "VL_FAILED"}};

// V_PIXFMT_.
enum : U { Rgb332 = 1, Index8 = 2, Alpha8 = 3, Rgb565 = 4, Argb4444 = 5, Argb1555 = 6, Palette4 = 8, Argb8888 = 12 };
constexpr U ZBufferMask = 1, PrimaryMask = 2, WordPort = 0, BytePort = 1, ShortPort = 3;
constexpr U LinearStride = 0x80000000u, WholeTexture = ~0u;

// The registers of the chip by number.
enum : U
{
    SrcBase = 0, DstBase = 4, DstFormat = 6, PlaneMask = 7, Pattern = 8, PatternOffset = 13, ScissorX = 14, ScissorY = 15,
    ZBase = 16, DitherOffset = 17, Foreground = 19, Background = 20, FogColor = 21, DstColor = 22, ChromaColor = 23,
    ChromaMask = 26, AlphaThreshold = 29, UMultiplier = 40, VMultiplier = 41, SOffset = 42, TOffset = 43, SrcFormat = 48,
    SrcFunction = 49, SrcFilter = 50, SrcNoPad = 51, SwapUv = 52, ChromaKey = 53, ZScissor = 54, SrcBgr = 55, UMask = 56,
    VMask = 57, SrcStride = 58, DstStride = 59, ZStride = 60, UClamp = 62, VClamp = 63, AluMode = 64, BlendSource = 65,
    BlendDestination = 66, ZMode = 67, ZWrite = 68, YuvToRgb = 69, BlendEnable = 70, DitherEnable = 71, FogEnable = 72,
    DstReadDisable = 74, DstBgr = 75, AlphaReject = 76, PatternLength = 80, PatternEnable = 81, PatternOpaque = 82,
    DrawZ = 84, DrawA = 85, DrawR = 86, DrawV = 87, DrawG = 88, DrawB = 89, DrawU = 90, DrawF = 91
};
constexpr U Header(U op, U reg, U shift) { return op << 12 | shift << 7 | reg; }
const struct { U header, most; } Fields[] = {
    {Header(1, SrcBase, 0), ~0u}, {Header(1, DstBase, 0), ~0u}, {Header(1, DstFormat, 0), 6}, {Header(1, PlaneMask, 0), ~0u},
    {Header(1, Pattern, 0), ~0u}, {Header(1, PatternOffset, 0), 31}, {Header(1, ScissorX, 0), ~0u},
    {Header(1, ScissorY, 0), ~0u}, {Header(1, ZBase, 0), ~0u}, {Header(1, DitherOffset, 0), ~0u},
    {Header(3, Foreground, 0), ~0u}, {Header(1, Background, 0), ~0u}, {Header(1, FogColor, 0), ~0u},
    {Header(1, DstColor, 0), ~0u}, {Header(1, ChromaColor, 0), ~0u}, {Header(1, ChromaMask, 0), ~0u},
    {Header(1, AlphaThreshold, 0), 255}, {Header(5, UMultiplier, 0), ~0u}, {Header(5, VMultiplier, 0), ~0u},
    {Header(6, SOffset, 0), ~0u}, {Header(6, TOffset, 0), ~0u}, {Header(1, SrcFormat, 0), 10}, {Header(1, SrcFunction, 4), 3},
    {Header(1, SrcFilter, 7), 1}, {Header(1, SrcNoPad, 9), 1}, {Header(1, SwapUv, 10), 1}, {Header(1, ChromaKey, 11), 1},
    {Header(1, ZScissor, 12), 1}, {Header(1, SrcBgr, 13), 1}, {Header(1, UMask, 0), ~0u}, {Header(1, VMask, 16), ~0u},
    {Header(1, SrcStride, 0), ~0u}, {Header(1, DstStride, 8), ~0u}, {Header(1, ZStride, 16), ~0u}, {Header(1, UClamp, 15), 1},
    {Header(1, VClamp, 16), 1}, {Header(1, AluMode, 0), 15}, {Header(1, BlendSource, 4), 9}, {Header(1, BlendDestination, 8), 7},
    {Header(1, ZMode, 12), 6}, {Header(1, ZWrite, 16), 1}, {Header(9, YuvToRgb, 18), 1}, {Header(8, BlendEnable, 19), 1},
    {Header(10, DitherEnable, 20), 1}, {Header(1, FogEnable, 21), 1}, {Header(1, DstReadDisable, 23), 1}, {Header(1, DstBgr, 24), 1},
    {Header(1, AlphaReject, 25), 1}, {Header(1, PatternLength, 0), 31}, {Header(1, PatternEnable, 16), 1},
    {Header(1, PatternOpaque, 17), 1}, {Header(2, DrawZ, 0), ~0u}, {Header(2, DrawA, 0), ~0u}, {Header(2, DrawR, 0), ~0u},
    {Header(2, DrawV, 0), ~0u}, {Header(2, DrawG, 0), ~0u}, {Header(2, DrawB, 0), ~0u}, {Header(2, DrawU, 0), ~0u},
    {Header(2, DrawF, 0), ~0u}};
constexpr U CurrentTexture = Header(4, 0, 0), TexturePalette = Header(7, 32, 0);
const decltype(&Fields[0]) Field(U reg)
{
    for (const auto &f : Fields) if ((f.header & 127) == reg) return &f;
    return nullptr;
}
// The packets that are no register; the last three are this driver's own.
enum : U
{
    PacketInit = 2, PacketDisplay = 4, PacketStereoDisplay = 5, PacketWaitDisplay = 6, PacketSync = 8, PacketMemWrite = 9,
    PacketMemWriteRect = 10, PacketMemClearRect = 13, PacketSprite = 14, PacketDot = 15, PacketLine = 16, PacketPolyline = 17,
    PacketIntLine = 18, PacketIntPolyline = 19, PacketAALine = 20, PacketSpan = 21, PacketSquare = 22, PacketRectangle = 23,
    PacketTriangle = 24, PacketAAEdge = 25, PacketTristrip = 26, PacketTrifan = 27, PacketAffine = 28, PacketWarp = 29,
    PacketBitblt = 30, PacketBitfill = 31, PacketPalette = 33, PacketFrameMarker = 35, PacketComposite = 36, PacketParticles = 37,
    PacketTriangleFill = 38, PacketQSpan = 39, PacketBitbltMem = 41, PacketLookup = 42, PacketSurfaceFill = 0x100, PacketSurfaceCopy = 0x101,
    PacketPaletteEntries = 0x102
};
constexpr U QSpanEnd = 0x80000000u, MostTriangles = 65536;

// How a function that sets one register turns its value into the packet's.
enum Convert { Plain, Bgr, Bgra, Rgb, LessOne, Chroma, Byte };
const struct { U function, reg; Convert convert; } Setters[] = {
    {VL_SetALUMode, AluMode, Plain}, {VL_SetPMask, PlaneMask, Plain}, {VL_SetPat, Pattern, Plain},
    {VL_SetPatOffset, PatternOffset, Plain}, {VL_SetPatOpaque, PatternOpaque, Plain}, {VL_SetPatEnable, PatternEnable, Plain},
    {VL_SetPatLength, PatternLength, LessOne}, {VL_SetFGColorARGB, Foreground, Plain}, {VL_SetFGColorABGR, Foreground, Bgra},
    {VL_SetBGColorARGB, Background, Plain}, {VL_SetBGColorABGR, Background, Bgra}, {VL_SetDstColorARGB, DstColor, Plain},
    {VL_SetDstColorABGR, DstColor, Bgra}, {VL_SetFogColorRGB, FogColor, Rgb}, {VL_SetFogColorBGR, FogColor, Bgr},
    {VL_SetDstRdDisable, DstReadDisable, Plain}, {VL_SetDstBGR, DstBgr, Plain}, {VL_SetSrcBGR, SrcBgr, Plain},
    {VL_SetSrcColorNoPad, SrcNoPad, Plain}, {VL_SetSwapUV, SwapUv, Plain}, {VL_SetYUV2RGB, YuvToRgb, Plain},
    {VL_SetU, DrawU, Plain}, {VL_SetV, DrawV, Plain}, {VL_SetR, DrawR, Plain}, {VL_SetG, DrawG, Plain}, {VL_SetB, DrawB, Plain},
    {VL_SetA, DrawA, Plain}, {VL_SetF, DrawF, Plain}, {VL_SetZ, DrawZ, Plain}, {VL_SetSOffset, SOffset, Plain},
    {VL_SetTOffset, TOffset, Plain}, {VL_SetUMask, UMask, Plain}, {VL_SetVMask, VMask, Plain},
    {VL_SetUMultiplier, UMultiplier, Plain}, {VL_SetVMultiplier, VMultiplier, Plain}, {VL_SetZScissorEnable, ZScissor, Plain},
    {VL_SetUClamp, UClamp, Plain}, {VL_SetVClamp, VClamp, Plain}, {VL_SetSrcFunc, SrcFunction, Plain},
    {VL_SetSrcFilter, SrcFilter, Plain}, {VL_SetBlendEnable, BlendEnable, Plain}, {VL_SetBlendSrcFunc, BlendSource, Plain},
    {VL_SetBlendDstFunc, BlendDestination, Plain}, {VL_SetScissorX, ScissorX, Plain}, {VL_SetScissorY, ScissorY, Plain},
    {VL_SetChromaKey, ChromaKey, Plain}, {VL_SetChromaColor, ChromaColor, Chroma}, {VL_SetChromaMask, ChromaMask, Chroma},
    {VL_SetFogEnable, FogEnable, Plain}, {VL_SetDitherEnable, DitherEnable, Plain}, {VL_SetDitherOffset, DitherOffset, Plain},
    {VL_SetTranspReject, AlphaReject, Plain}, {VL_SetAlphaThreshold, AlphaThreshold, Byte}, {VL_SetZBufMode, ZMode, Plain},
    {VL_SetZBufWrMode, ZWrite, Plain}, {VL_SetSrcBase, SrcBase, Plain}, {VL_SetDstBase, DstBase, Plain}, {VL_SetZBase, ZBase, Plain},
    {VL_SetSrcStride, SrcStride, Plain}, {VL_SetDstStride, DstStride, Plain}, {VL_SetZStride, ZStride, Plain},
    {VL_SetSrcFmt, SrcFormat, Plain}, {VL_SetDstFmt, DstFormat, Plain}};

// A vertex by its V_FIFO_ type: the fields in the order they lie, after the
// table of OpenRRedline; it knows no layout for 26 and 27.
enum : unsigned char { Intensity = 1, Components = 2, PackedBgr = 3, PackedRgb = 4, HasA = 8, HasF = 16, HasZ = 32, HasUv = 64, HasQ = 128 };
const unsigned char Layouts[] = {
    0, 0, HasUv, HasUv | HasQ, Intensity | HasUv | HasQ, HasF | HasUv | HasQ, HasZ | HasUv | HasQ, Components | HasF,
    Components | HasZ, Intensity | HasF | HasUv | HasQ, Intensity | HasZ | HasUv | HasQ, Components | HasA | HasF | HasUv | HasQ,
    Components | HasA | HasZ | HasUv | HasQ, PackedBgr | HasF, PackedBgr | HasZ, PackedBgr | HasA | HasF | HasUv | HasQ,
    PackedBgr | HasA | HasZ | HasUv | HasQ, PackedRgb | HasF, PackedRgb | HasZ, PackedRgb | HasA | HasF | HasUv | HasQ,
    PackedRgb | HasA | HasZ | HasUv | HasQ, Intensity | HasZ | HasUv, Components | HasA | HasF | HasZ | HasUv | HasQ,
    PackedBgr | HasA | HasF | HasZ | HasUv | HasQ, PackedRgb | HasA | HasF | HasZ | HasUv | HasQ, PackedRgb | HasUv | HasQ, 0, 0,
    PackedRgb};
U VertexWords(U type)
{
    if (!type || type >= sizeof Layouts || type == 26 || type == 27) return 0;
    const U l = Layouts[type], color = l & 7;
    return (color == Components ? 3 : color != 0) + !!(l & HasA) + !!(l & HasF) + 2 + !!(l & HasZ) + (l & HasUv ? 2 : 0) + !!(l & HasQ);
}

U BitsOf(U format) { return format >= Palette4 && format <= Palette4 + 2 ? 4 : format >= Rgb332 && format <= Alpha8 ? 8 : format >= Rgb565 && format <= Argb1555 ? 16 : 0; }
U RowBytes(U format, U width) { return (width * BitsOf(format) + 7) / 8; }
U SwapRedBlue(U c) { return (c & 0xff00ff00u) | (c >> 16 & 255) | (c & 255) << 16; }
U Expand(U value, U most) { return (value * 255 + most / 2) / most; }
U Unpack(U v, U format)
{
    switch (format)
    {
    case Rgb332: return 0xff000000u | Expand(v >> 5 & 7, 7) << 16 | Expand(v >> 2 & 7, 7) << 8 | Expand(v & 3, 3);
    case Index8: return 0xff000000u | (v & 255) * 0x10101u;
    case Alpha8: return v << 24 | 0xffffffu;
    case Argb4444: return ((v & 0xf000) << 12 | (v & 0xf00) << 8 | (v & 0xf0) << 4 | (v & 15)) * 17u;
    case Argb1555: return (v & 0x8000 ? 0xff000000u : 0) | Expand(v >> 10 & 31, 31) << 16 | Expand(v >> 5 & 31, 31) << 8 | Expand(v & 31, 31);
    default: return 0xff000000u | Expand(v >> 11 & 31, 31) << 16 | Expand(v >> 5 & 63, 63) << 8 | Expand(v & 31, 31);
    }
}
U Pack(U c, U format)
{
    switch (format)
    {
    case Rgb332: return (c >> 16 & 0xe0) | (c >> 11 & 0x1c) | (c >> 6 & 3);
    case Index8: return c >> 16 & 255;
    case Alpha8: return c >> 24;
    case Argb4444: return (c >> 16 & 0xf000) | (c >> 12 & 0xf00) | (c >> 8 & 0xf0) | (c >> 4 & 15);
    case Argb1555: return (c >> 16 & 0x8000) | (c >> 9 & 0x7c00) | (c >> 6 & 0x3e0) | (c >> 3 & 31);
    default: return (c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 31);
    }
}
U ByteOf(U fixed) { return U(std::min(std::max(int(fixed), 0) >> 16, 255)); }   // 16.16 to 0..255
double Fixed(U word) { return int(word) / 65536.0; }

const U LowStride[8] = {0, 256, 512, 1024, 4, 768, 576, 1152}, HighStride[8] = {0, 16, 32, 64, 128, 1024, 2048, 4096};
U LineBytes(U stride)
{
    if (stride & LinearStride) return stride & ~LinearStride;
    return stride & ~0x77u ? 0 : LowStride[stride & 7] + HighStride[stride >> 4 & 7];
}
U Stride(U bytes)
{
    if (!bytes || bytes >= LinearStride) return 0;
    for (U code = 0; code <= 0x77; ++code) if (!(code & 8) && LineBytes(code) == bytes) return code;
    return LinearStride | bytes;
}
// The words of a DMA entry pass the port in lanes of its own width.
U Lanes(U word, U port)
{
    if (port == 1 || port == 2) word = (word & 0x00ff00ff) << 8 | (word >> 8 & 0x00ff00ff);
    if (port == 1 || port == 3) word = word << 16 | word >> 16;
    return word;
}
void NormalizeQ(U *q)
{
    // Three floats become integers of 24 bits under one exponent.
    U significand[3], exponent[3], highest = 0;
    for (U i = 0; i < 3; ++i)
    {
        const U e = q[i] >> 23 & 255;
        significand[i] = q[i] >> 31 || e == 255 ? 0 : (q[i] & 0x7fffff) | (e ? 0x800000 : 0);
        exponent[i] = std::max(e, 1u);
        if (significand[i]) highest = std::max(highest, exponent[i]);
    }
    for (U i = 0; i < 3; ++i)
    {
        const U shift = highest - exponent[i];
        q[i] = shift < 24 ? significand[i] >> shift : 0;
    }
}
} // namespace

bool Fast(U function)
{
    switch (function)
    {
    case VL_OpenVerite: case VL_CloseVerite: case V_CreateVerite: case V_DestroyVerite: case V_SetDisplayType: case V_SetDisplayMode:
    case V_IssueCmdBuffer: case V_IssueCmdBufferAsync: case V_BltDisplayBuffer: case V_RestoreBuffer: case VL_RestoreSurface:
    case V_EnumDisplayModes:
        return false;
    default:
        return true;
    }
}

// ---------------------------------------------------------------------------
// The board.

unsigned Context::Report(U function, U error)
{
    if (error == Success || error == VlSuccess) return error;
    Problem &problem = function < FirstOfVerite ? redline : verite;
    problem.routine = Functions[function].routine;
    problem.error = error;
    problem.waits = problem.handler != 0;
    return error;
}
unsigned Context::Text(U code, U address, U capacity, bool routine, bool redline, Card::Host &host)
{
    const char *text = "";
    if (routine)
        for (U i = redline ? 0 : U(FirstOfVerite); code && i < (redline ? U(FirstOfVerite) : U(FirstExtension)); ++i)
        {
            if (Functions[i].routine == code) text = Functions[i].name;
        }
    else
        for (const auto &c : Codes) if (c.code == code && (c.name[1] == 'L') == redline) text = c.name;
    const U failed = redline ? VlParameterError : ParameterError;
    if (!address || int(capacity) <= 0) return failed;
    const U length = std::min(U(strlen(text)), capacity - 1);
    const char end = 0;
    if (!host.Write(address, text, length) || !host.Write(address + length, &end, 1) || !*text) return failed;
    return redline ? VlSuccess : Success;
}
bool Context::Open(Card::Host &host)
{
    if (handle) return false;
    board = host.Allocate(BoardBytes);
    memory = board ? static_cast<unsigned char *>(host.Pointer(board, BoardBytes)) : nullptr;
    if (!memory) { if (board) host.Free(board); board = 0; return false; }
    memset(memory, 0, BoardBytes);
    handle = next += 16;
    display_type = 1;
    display_pitch = display_width = display_height = 0;
    user_private = 0;
    sync_command = PacketSync;
    for (U i = 0; i < 256; ++i) display_colors[i] = i * 0x10101u;
    Reset();
    return true;
}
void Context::Reset()
{
    memset(regs, 0, sizeof regs);
    regs[DstFormat] = Rgb565;
    regs[BlendSource] = 7;
    regs[BlendDestination] = 6;
    regs[ScissorX] = regs[ScissorY] = 0xffff;
    regs[AluMode] = 12;
    regs[PlaneMask] = 0xffff;
    regs[UMask] = regs[VMask] = regs[UMultiplier] = regs[VMultiplier] = WholeTexture;
    regs[PatternLength] = 32;
    dirty = true;
}
void Context::Close(Card::Host &host)
{
    if (!handle) return;
    Sync(0, BoardBytes, false);
    End();
    host.Show(0, Gpu::Surface{});
    if (screen) host.CloseScreen();
    gpu.Release(memory, BoardBytes);
    for (auto &t : textures) gpu.Forget(owner, t.second.surface.handle);
    gpu.Forget(owner, picture.handle);
    for (auto &g : groups) host.Free(g.second.surface);
    for (auto &l : lists) host.Free(l.second.words);
    for (auto &m : memories) if (m.second.owned) host.Free(m.second.address);
    host.Free(board);
    if (extension_text) host.Free(extension_text);
    groups.clear(); lists.clear(); memories.clear(); placed.clear(); locked.clear(); targets.clear(); textures.clear();
    handle = board = extension_text = monitor = 0;
    memory = nullptr;
    screen = switching = false;
}
unsigned Context::Gap(U bytes, U &base, U &available) const
{
    U cursor = FirstAddress, largest = 0;
    base = available = 0;
    auto gap = [&](U end)
    {
        const U room = end > cursor ? end - cursor : 0;
        largest = std::max(largest, room);
        available += room;
        if (bytes && !base && room >= bytes) base = cursor;
    };
    for (const auto &p : placed)
    {
        gap(p.first);
        const Group &g = groups.at(p.second);
        cursor = (p.first + g.pitch * g.height * g.count + 15) & ~15u;
    }
    gap(BoardBytes);
    return largest;
}
unsigned Context::CreateGroup(U mask, U count, U format, U width, U height, U address, bool place, U &made, Card::Host &host)
{
    made = 0;
    const U colors = mask & PrimaryMask ? 2 : 1, bits = BitsOf(format);
    if (mask & ~(ZBufferMask | PrimaryMask) || !count || count > colors + (mask & ZBufferMask) || !width || width > 4096 || !height || height > 4096)
        return ParameterError;
    if (!bits || (bits == 4 && (mask || count != 1)) || (bits != 16 && mask & ZBufferMask) || (mask & PrimaryMask && (format == Rgb332 || format == Alpha8)))
        return BadFormat;
    Group g{0, address, width, height, format, count, mask, RowBytes(format, width), {0, 1, 2, 3}, place};
    const U bytes = g.pitch * height * count;
    U available = 0;
    if (place) Gap(bytes, g.base, available);
    if (place && !g.base) return AllocationFailed;
    if (!place && address && (address < FirstAddress || address >= BoardBytes || bytes > BoardBytes - address)) return ParameterError;
    // v_surface, with the 16 colours of its palette behind it.
    U surface[16 + 16] = {width, height, format, 0, 0, 0, 1, 0, 0, 0, 0, 0, bytes, count, mask, 0};
    if (!(g.surface = host.Allocate(sizeof surface))) return AllocationFailed;
    made = surface[15] = next += 16;
    if (bits == 4) surface[9] = g.surface + 64;
    host.Write(g.surface, surface, sizeof surface);
    groups[made] = g;
    if (place) placed[g.base] = made;
    return Success;
}
void Context::DestroyGroup(U group, Card::Host &host)
{
    const Group g = groups.at(group);
    host.Free(g.surface);
    groups.erase(group);
    if (!g.owned) return;
    const U bytes = g.pitch * g.height * g.count;
    Sync(g.base, bytes, true);
    if (monitor >= g.base && monitor < g.base + bytes) host.Show(0, Gpu::Surface{});   // the screen keeps the picture
    for (auto t = targets.lower_bound(g.base); t != targets.end() && t->first < g.base + bytes;) t = targets.erase(t);
    for (auto l = locked.lower_bound(g.base); l != locked.end() && l->first < g.base + bytes;) l = locked.erase(l);
    placed.erase(g.base);
    Touch(g.base, bytes);
}
// The buffer an address lies in.
bool Context::Find(U address, Plane &plane) const
{
    auto p = placed.upper_bound(address);
    if (p == placed.begin()) return false;
    const Group &g = groups.at((--p)->second);
    const U bytes = g.pitch * g.height, index = (address - g.base) / bytes;
    if (index >= g.count) return false;
    plane = {g.base + index * bytes, g.width, g.height, g.pitch, g.format, (address - g.base) % bytes};
    return true;
}
// The CPU is about to touch these bytes: what the GPU drew goes into them.
void Context::Sync(U address, U bytes, bool write, U except)
{
    for (auto &t : targets)
    {
        const U size = U(t.second.pitch * t.second.height);
        if (t.first == except || t.first >= address + bytes || address >= t.first + size) continue;
        End();
        gpu.Sync(t.second, write);
    }
}

// ---------------------------------------------------------------------------
// Drawing.

Gpu::Surface Context::View(const Plane &p, bool bgr) const
{
    Gpu::Surface s;
    s.bits = memory + p.address + p.offset;
    s.width = int(p.width);
    s.height = int(p.height);
    s.pitch = int(p.pitch);
    s.bit_count = 16;
    s.r_mask = p.format == Rgb565 ? 0xf800 : p.format == Argb1555 ? 0x7c00 : 0xf00;
    s.g_mask = p.format == Rgb565 ? 0x7e0 : p.format == Argb1555 ? 0x3e0 : 0xf0;
    s.b_mask = p.format == Argb4444 ? 15 : 31;
    s.a_mask = p.format == Rgb565 ? 0 : p.format == Argb1555 ? 0x8000 : 0xf000;
    if (bgr) std::swap(s.r_mask, s.b_mask);
    s.owner = owner;
    s.handle = (p.address + p.offset) | p.format << 24 | (bgr ? 1u << 28 : 0);
    return s;
}
bool Context::Target(Plane &p) const
{
    if (!Find(regs[DstBase], p)) return false;
    if (regs[DstFormat]) p.format = regs[DstFormat];
    if (const U pitch = LineBytes(regs[DstStride])) p.pitch = pitch;
    Plane all;
    Find(p.address, all);
    p.width = p.pitch * 8 / std::max(BitsOf(p.format), 1u);
    p.height = (all.pitch * all.height - p.offset) / p.pitch;
    return p.width && p.height && p.width <= 4096 && p.height <= 4096;
}
// The texture the registers describe, or the whole buffer for a blit.
bool Context::SourcePlane(Plane &p, bool whole) const
{
    if (!Find(regs[SrcBase], p)) return false;
    const U bytes = p.pitch * p.height - p.offset;
    if (regs[SrcFormat]) p.format = regs[SrcFormat];
    if (const U pitch = LineBytes(regs[SrcStride])) p.pitch = pitch;
    p.width = p.pitch * 8 / std::max(BitsOf(p.format), 1u);
    p.height = std::min(bytes / p.pitch, 4096u);
    auto tile = [&](U mask, U &size) { if (!whole && mask < size && !(mask & (mask + 1))) size = mask + 1; };
    tile(regs[UMask], p.width);
    tile(regs[VMask], p.height);
    return p.width && p.height && p.width <= 4096;
}
unsigned Context::Texel(U native, U format) const
{
    if (format >= Palette4) native = palette[native & 15], format -= 4;
    if (regs[ChromaKey] && !((native ^ regs[ChromaColor]) & regs[ChromaMask] & (BitsOf(format) == 8 ? 0xff : 0xffff))) return 0;
    const U c = Unpack(native, format);
    return regs[SrcBgr] ? SwapRedBlue(c) : c;
}
const Gpu::Surface *Context::Bind(const Plane &p)
{
    const U at = p.address + p.offset, bytes = p.pitch * (p.height - 1) + RowBytes(p.format, p.width);
    U colors = 0;
    if (BitsOf(p.format) == 4) for (U c : palette) colors = colors * 0x01000193u + c + 1;
    const bool direct = BitsOf(p.format) == 16 && !regs[ChromaKey];
    const std::array<U, 10> key = {at, p.width, p.height, p.pitch, p.format, regs[SrcBgr], regs[ChromaKey],
                                   direct ? 0 : regs[ChromaColor], direct ? 0 : regs[ChromaMask], colors};
    // shortcut: the copies of all textures go at once; when a program has more than these at a time.
    if (textures.size() >= 2048)
    {
        End();
        for (auto &t : textures) gpu.Forget(owner, t.second.surface.handle);
        textures.clear();
    }
    Texture &t = textures[key];
    U stamp = 1;
    for (U page = at >> PageBits; page <= (at + bytes - 1) >> PageBits; ++page) stamp = std::max(stamp, stamps[page]);
    if (t.stamp == stamp) return &t.surface;
    Sync(at, bytes, false, direct ? at : 0);
    t.stamp = stamp;
    if (direct)
    {
        t.surface = View(p, regs[SrcBgr]);
        t.surface.generation = stamp;
        return &t.surface;
    }
    t.pixels.resize(size_t(p.width) * p.height);
    for (U y = 0; y < p.height; ++y)
    {
        const unsigned char *row = memory + at + y * p.pitch;
        for (U x = 0; x < p.width; ++x)
        {
            const U bits = BitsOf(p.format);
            const U native = bits == 16 ? row[x * 2] | row[x * 2 + 1] << 8 : bits == 8 ? row[x] : row[x / 2] >> (x & 1 ? 0 : 4) & 15;
            t.pixels[size_t(y) * p.width + x] = Texel(native, p.format);
        }
    }
    if (!t.surface.handle) t.surface.handle = next_texture++;
    t.surface.owner = owner;
    t.surface.bits = reinterpret_cast<unsigned char *>(t.pixels.data());
    t.surface.width = int(p.width);
    t.surface.height = int(p.height);
    t.surface.pitch = int(p.width * 4);
    t.surface.bit_count = 32;
    t.surface.r_mask = 0xff0000;
    t.surface.g_mask = 0xff00;
    t.surface.b_mask = 0xff;
    t.surface.a_mask = 0xff000000u;
    t.surface.generation = stamp;
    return &t.surface;
}
void Context::End()
{
    Flush();
    if (batch) gpu.End();
    batch = false;
    dirty = true;
}
void Context::Flush()
{
    if (batch && !vertices.empty())
    {
        Gpu::Draw draw;
        draw.primitive = Gpu::TriangleList;
        draw.fvf = 0x4002 | 0x40 | 0x80 | 2 << 8 | 2u << 16 | 2u << 18;   // clip space, both colours, two textures
        draw.stride = 56;
        draw.vertices = reinterpret_cast<const unsigned char *>(vertices.data());
        draw.vertex_count = U(vertices.size() / 14);
        draw.primitive_count = draw.vertex_count / 3;
        gpu.Draw(draw, state);
    }
    vertices.clear();
}
bool Context::Prepare(Kind kind, const Gpu::Surface *given)
{
    Flush();
    Plane to;
    const bool shape = kind == Shape;
    if (!Target(to) || BitsOf(to.format) != 16) return false;
    // shortcut: logic operations, YUV and single planes only in 2D; no renderer here has them.
    const U planes = regs[PlaneMask] & 0xffff;
    if (kind != Raw && (regs[YuvToRgb] || regs[AluMode] != 12 || (planes && planes != 0xffff))) return false;
    const U at = to.address + to.offset, bytes = to.pitch * to.height;
    const Gpu::Surface *texture = given;
    Plane from;
    if (shape && regs[SrcFunction])
    {
        if (!SourcePlane(from, false)) return false;
        const U source = from.address + from.offset;
        if (source < at + bytes && at < source + from.pitch * from.height) return false;
        texture = Bind(from);
    }
    const bool z = shape && (regs[ZMode] || regs[ZWrite]);
    Gpu::Surface color = View(to, regs[DstBgr]), deep;
    if (z)
    {
        Plane p;
        if (!Find(regs[ZBase], p) || BitsOf(p.format) != 16) return false;
        const U pitch = LineBytes(regs[ZStride]);
        if ((pitch ? pitch : p.pitch) != to.pitch || p.pitch * p.height - p.offset < bytes) return false;
        p.width = to.width, p.height = to.height, p.pitch = to.pitch;
        deep = View(p, false);
        deep.depth = true;
        deep.z_bits = 16;
        deep.r_mask = deep.g_mask = deep.b_mask = deep.a_mask = 0;
    }
    if (!batch || target.handle != color.handle || target.pitch != color.pitch || depth.bits != deep.bits)
    {
        End();
        if (!gpu.Begin(color, z ? &deep : nullptr)) return false;
        batch = true;
        targets[at] = target = color;
        depth = deep;
        if (z) targets[U(deep.bits - memory)] = deep;
        Touch(at, bytes);
    }
    dirty = false;
    U *r = state.render;
    r[7] = z;
    r[14] = z && regs[ZWrite];
    static const U compare[] = {8, 2, 3, 4, 5, 6, 7};
    r[23] = compare[regs[ZMode]];
    r[8] = 3;
    r[9] = 2;
    const bool raw = kind == Raw;
    r[15] = regs[AlphaReject] && !raw;
    r[24] = regs[AlphaThreshold];
    r[25] = 5;
    r[27] = regs[BlendEnable] && !raw;
    if (r[27])
    {
        static const U source[] = {9, 10, 5, 6, 7, 8, 1, 2, 11}, destination[] = {3, 4, 5, 6, 7, 8, 1, 2};
        const U s = regs[BlendSource];
        if (s > 8 || (regs[DstReadDisable] && (s < 2 || s == 4 || s == 5 || s == 8 || regs[BlendDestination] != 6))) return false;
        r[19] = source[s];
        r[20] = destination[regs[BlendDestination]];
        r[171] = 1;
    }
    r[22] = 1;
    r[26] = regs[DitherEnable] && !raw;
    r[28] = shape && regs[FogEnable];
    r[34] = regs[FogColor];
    r[168] = raw || planes ? 15 : 0;
    r[174] = 1;
    for (U i = 0; i < 2; ++i)
    {
        const U word = regs[ScissorX + i], first = word >> 16;
        state.scissor[i] = int(first < 0x8000 ? first : 0);
        state.scissor[i + 2] = int(std::min(word & 0xffff, i ? to.height : to.width));
        state.scissor[i] = std::min(state.scissor[i], state.scissor[i + 2]);
    }
    state.viewport_width = int(to.width);
    state.viewport_height = int(to.height);
    U *s = state.stage[0];
    const U function = texture ? shape ? regs[SrcFunction] : 1 : 0;
    static const U color_op[] = {2, 2, 13, 4}, alpha_op[] = {2, 2, 2, 4};
    s[1] = color_op[function];
    s[2] = function ? 2 : 0;
    s[3] = 0;
    s[4] = alpha_op[function];
    s[5] = function == 1 || function == 3 ? 2 : 0;
    s[6] = 0;
    s[13] = !shape || regs[UClamp] ? 3 : 1;
    s[14] = !shape || regs[VClamp] ? 3 : 1;
    const bool smooth = shape && regs[SrcFilter];
    s[16] = s[17] = smooth ? 2 : 1;
    s[18] = 1;
    state.stage[1][1] = state.stage[1][4] = 1;
    gpu.SetTexture(0, texture);
    gpu.SetTexture(1, nullptr);
    if (texture)
    {
        // The card counts from the corner of a texel to the next, the GPU from the centre.
        half = smooth ? 0.5 : 0;
        const bool plain = !shape;
        texel[0] = plain ? 1 : regs[UMultiplier] == WholeTexture ? from.width : regs[UMultiplier] / 65536.0;
        texel[1] = plain ? 0 : Fixed(regs[SOffset]);
        texel[2] = plain ? 1 : regs[VMultiplier] == WholeTexture ? from.height : regs[VMultiplier] / 65536.0;
        texel[3] = plain ? 0 : Fixed(regs[TOffset]);
        this->whole[0] = 1.0 / texture->width;
        this->whole[1] = 1.0 / texture->height;
    }
    return true;
}
bool Context::Triangle(const Vertex &a, const Vertex &b, const Vertex &c)
{
    if (dirty && !Prepare(Shape)) return false;
    if (vertices.size() >= 14 * 3 * 20000) Flush();
    const double most = std::max({a.q, b.q, c.q});
    if (most <= 0) return true;
    const double xscale = 2.0 / state.viewport_width, yscale = 2.0 / state.viewport_height;
    const size_t first = vertices.size();
    vertices.resize(first + 42);
    float *to = vertices.data() + first;
    for (const Vertex *v : {&a, &b, &c})
    {
        const double w = most / std::max(v->q, most / 16777216.0), z = std::min(std::max(v->z / 4294967295.0, 0.0), 1.0);
        to[0] = float((v->x * xscale - 1) * w);
        to[1] = float((1 - v->y * yscale) * w);
        to[2] = float(z * w);
        to[3] = float(w);
        auto byte = [](double value) { return U(std::min(std::max(value, 0.0), 255.0) + 0.5); };
        const U color = byte(v->a) << 24 | byte(v->r) << 16 | byte(v->g) << 8 | byte(v->b), fog = byte(v->f) << 24;
        memcpy(to + 4, &color, 4);
        memcpy(to + 5, &fog, 4);
        double s = v->u * texel[0] + texel[1], t = v->v * texel[2] + texel[3];
        if (regs[SwapUv]) std::swap(s, t);
        to[6] = float((s + half) * whole[0]);
        to[7] = float((t + half) * whole[1]);
        to[8] = to[10] = to[11] = to[12] = 0;
        to[9] = to[13] = 1;
        to += 14;
    }
    return true;
}
bool Context::Quad(const Vertex *v) { return Triangle(v[0], v[1], v[2]) && Triangle(v[0], v[2], v[3]); }
bool Context::Decode(U type, const U *p, Vertex &v) const
{
    const U l = Layouts[type], color = l & 7;
    const U fg = regs[Foreground];
    v.r = fg >> 16 & 255, v.g = fg >> 8 & 255, v.b = fg & 255, v.a = fg >> 24;
    v.f = regs[DrawF];
    v.z = regs[DrawZ];
    v.u = Fixed(regs[DrawU]);
    v.v = Fixed(regs[DrawV]);
    v.q = 1;
    if (color == Intensity) v.r = v.g = v.b = Fixed(*p++);
    else if (color == Components) v.r = Fixed(p[0]), v.g = Fixed(p[1]), v.b = Fixed(p[2]), p += 3;
    else if (color)
    {
        const U c = color == PackedBgr ? SwapRedBlue(*p) : *p;
        ++p;
        v.r = c >> 16 & 255, v.g = c >> 8 & 255, v.b = c & 255;
    }
    if (l & HasA) v.a = Fixed(*p++);
    if (l & HasF) v.f = Fixed(*p++);
    v.x = Fixed(*p++);
    v.y = Fixed(*p++);
    if (l & HasZ) v.z = *p++;
    if (l & HasUv) v.u = Fixed(p[0]), v.v = Fixed(p[1]), p += 2;
    if (l & HasQ) v.q = *p;
    return std::fabs(v.x) < 16384 && std::fabs(v.y) < 16384;
}
// One pixel a column, or a row when it is steep: a band one pixel high whose
// edges run through the points the card steps to.
bool Context::Line(const Vertex &a, const Vertex &b, bool last)
{
    const bool steep = std::fabs(b.y - a.y) > std::fabs(b.x - a.x);
    const double from = steep ? a.y : a.x, to = steep ? b.y : b.x, span = to - from;
    double low = std::floor(from), high = std::floor(to);
    const int direction = high < low ? -1 : 1;
    if (!last && high == low) return true;
    if (!last) high -= direction;
    if (direction < 0) std::swap(low, high);
    auto at = [&](double edge, double across)
    {
        Vertex v = a;
        const double t = span ? (edge - 0.5 - from) / span : 0;
        double Vertex::*const fields[] = {&Vertex::x, &Vertex::y, &Vertex::z, &Vertex::r, &Vertex::g, &Vertex::b, &Vertex::a, &Vertex::f, &Vertex::u, &Vertex::v, &Vertex::q};
        for (auto f : fields) v.*f = a.*f + (b.*f - a.*f) * t;
        (steep ? v.y : v.x) = edge;
        (steep ? v.x : v.y) += across;
        return v;
    };
    const Vertex band[] = {at(low, 0), at(high + 1, 0), at(high + 1, 1), at(low, 1)};
    return Quad(band);
}
bool Context::Rectangle(Vertex v, double width, double height)
{
    v.q = 1;
    Vertex c[] = {v, v, v, v};
    for (U i = 0; i < 4; ++i)
    {
        const bool right = i == 1 || i == 2, below = i > 1;
        c[i].x = v.x + (right ? width : -width) / 2;
        c[i].y = v.y + (below ? height : -height) / 2;
        c[i].u = right;
        c[i].v = below;
    }
    return Quad(c);
}
// A rectangle of a picture, texel by pixel.
bool Context::Pictured(const Gpu::Surface &from, double x, double y, double w, double h, double sx, double sy, Kind kind)
{
    if (!Prepare(kind, &from)) return false;
    Vertex c[4];
    for (U i = 0; i < 4; ++i)
    {
        const bool right = i == 1 || i == 2, below = i > 1;
        c[i].x = x + (right ? w : 0);
        c[i].y = y + (below ? h : 0);
        c[i].u = sx + (right ? w : 0);
        c[i].v = sy + (below ? h : 0);
        c[i].r = c[i].g = c[i].b = c[i].a = 255;
    }
    const U swapped = regs[SwapUv];
    regs[SwapUv] = 0;
    const bool drawn = Quad(c);
    regs[SwapUv] = swapped;
    Flush();
    return dirty = true, drawn;
}
bool Context::Raster(bool blit, U x, U y, U w, U h, U sx, U sy)
{
    Plane to, from;
    if (!Target(to) || (blit && !SourcePlane(from, true))) return false;
    if (blit)
    {
        if (sx >= from.width || sy >= from.height) return true;
        w = std::min(w, from.width - sx);
        h = std::min(h, from.height - sy);
    }
    if (!w || !h) return true;
    const U every = BitsOf(to.format) == 16 ? 0xffff : 0xff;
    if (regs[AluMode] != 12 || regs[PatternEnable] || (regs[PlaneMask] & every) != every || BitsOf(to.format) != 16 ||
        (blit && from.address == to.address))
        return RasterBytes(blit, to, from, x, y, w, h, sx, sy);
    if (blit) return Pictured(*Bind(from), x, y, w, h, sx, sy);
    if (!Prepare(Fill)) return false;
    const U fg = regs[Foreground];
    Vertex c[4];
    for (U i = 0; i < 4; ++i)
    {
        c[i].x = i == 1 || i == 2 ? x + w : x;
        c[i].y = i > 1 ? y + h : y;
        c[i].r = fg >> 16 & 255, c[i].g = fg >> 8 & 255, c[i].b = fg & 255, c[i].a = fg >> 24;
    }
    const bool drawn = Quad(c);
    Flush();
    return dirty = true, drawn;
}
// What only the CPU does: patterns, logic operations, single planes, and a
// buffer that is copied onto itself.
bool Context::RasterBytes(bool blit, const Plane &to, const Plane &from, U x, U y, U w, U h, U sx, U sy)
{
    const U bits = BitsOf(to.format);
    if (regs[BlendEnable] || bits < 8 || (blit && BitsOf(from.format) < 8)) return false;
    const U at = to.address + to.offset, source = from.address + from.offset, bytes = to.pitch * to.height;
    if (blit) Sync(source, from.pitch * from.height, false);
    Sync(at, bytes, true);
    U edge[4];
    for (U i = 0; i < 2; ++i)
    {
        const U word = regs[ScissorX + i], begin = i ? y : x;
        edge[i] = std::max(begin, word >> 16 < 0x8000 ? word >> 16 : 0);
        edge[i + 2] = std::min({begin + (i ? h : w), word & 0xffff, i ? to.height : to.width});
        if (edge[i] >= edge[i + 2]) return true;
    }
    const U columns = edge[2] - edge[0], rows = edge[3] - edge[1], mask = regs[PlaneMask], alu = regs[AluMode], length = regs[PatternLength];
    auto pixel = [](unsigned char *p, U size) -> U { return size == 16 ? p[0] | p[1] << 8 : *p; };
    const bool up = blit && source == at && y > sy, left = blit && source == at && y == sy && x > sx;
    for (U j = 0; j < rows; ++j)
        for (U i = 0; i < columns; ++i)
        {
            const U row = edge[1] + (up ? rows - 1 - j : j), column = edge[0] + (left ? columns - 1 - i : i);
            U color = regs[Foreground];
            if (blit) color = Texel(pixel(memory + source + (sy + row - y) * from.pitch + (sx + column - x) * BitsOf(from.format) / 8, BitsOf(from.format)), from.format);
            if (regs[PatternEnable] && !(regs[Pattern] & 0x80000000u >> (regs[PatternOffset] + j * columns + i) % length))
            {
                if (!regs[PatternOpaque]) continue;
                color = regs[Background];
            }
            if (regs[AlphaReject] && color >> 24 <= regs[AlphaThreshold]) continue;
            unsigned char *p = memory + at + row * to.pitch + column * bits / 8;
            const U s = Pack(regs[DstBgr] ? SwapRedBlue(color) : color, to.format), d = pixel(p, bits);
            const U value = (~s & ~d & (alu & 1 ? ~0u : 0)) | (~s & d & (alu & 2 ? ~0u : 0)) | (s & ~d & (alu & 4 ? ~0u : 0)) | (s & d & (alu & 8 ? ~0u : 0));
            const U result = (value & mask) | (d & ~mask);
            p[0] = (unsigned char)result;
            if (bits == 16) p[1] = (unsigned char)(result >> 8);
        }
    if (regs[PatternEnable]) regs[PatternOffset] = (regs[PatternOffset] + columns * rows) % length;
    Touch(at, bytes);
    return true;
}

// ---------------------------------------------------------------------------
// The packets.

struct Context::Reader
{
    std::vector<Segment> &segments;
    size_t segment = 0;
    unsigned at = 0;
    bool lacking = false;

    bool Done() const { return segment == segments.size(); }
    // Appends `count` words read through `port`.
    bool Take(std::vector<unsigned> &to, size_t count, unsigned port = WordPort)
    {
        const size_t limit = to.size() + count;
        if (count > BoardBytes) return lacking = true, false;
        while (to.size() < limit)
        {
            if (Done()) return lacking = true, false;
            const Segment &s = segments[segment];
            const size_t part = std::min(limit - to.size(), s.copy.size() - at);
            const unsigned *words = s.copy.data() + at;
            if (s.port == port) to.insert(to.end(), words, words + part);
            else for (size_t i = 0; i < part; ++i) to.push_back(Lanes(words[i], s.port ^ port));
            at += unsigned(part);
            if (at == s.copy.size()) ++segment, at = 0;
        }
        return true;
    }
};
// Runs a list and empties it. Partly: a packet still being written stays.
unsigned Context::Run(List &list, bool partly, Card::Host &host)
{
    for (const auto &l : locked) Touch(l.first, l.second);
    std::vector<Segment> work;
    work.swap(list.segments);
    for (auto &s : work)
        if (s.guest)
        {
            s.copy.resize(s.count);
            if (!host.Read(list.words + s.at * 4, s.copy.data(), s.count * 4)) return CannotIssue;
        }
    Reader in{work};
    U result = Success;
    while (!in.Done() && result == Success)
    {
        const size_t segment = in.segment;
        const U at = in.at;
        packet.clear();
        in.Take(packet, 1);
        if (packet[0] == PacketSync || packet[0] == sync_command) continue;
        result = Packet(packet[0], in, host);
        if (!in.lacking || !partly) continue;
        for (size_t i = segment; i < work.size(); ++i)
        {
            work[i].guest = false;
            if (i == segment) work[i].copy.erase(work[i].copy.begin(), work[i].copy.begin() + at);
            list.segments.push_back(std::move(work[i]));
        }
        result = Success;
        break;
    }
    list.used = list.dma_used = 0;
    list.copied = 0;
    End();
    return result;
}
unsigned Context::Packet(U header, Reader &in, Card::Host &host)
{
    std::vector<U> &p = packet;
    p.clear();
    auto drawn = [](bool well) { return well ? U(Success) : U(CannotIssue); };
    if (header == CurrentTexture)
    {
        if (!in.Take(p, 5)) return CannotIssue;
        regs[SrcBase] = p[0];
        regs[SrcStride] = p[1];
        regs[VMask] = p[2] >> 16;
        regs[UMask] = p[2] & 0xffff;
        regs[UMultiplier] = p[3];
        regs[VMultiplier] = p[4];
        dirty = true;
        return Success;
    }
    if (header == TexturePalette)
    {
        if (!in.Take(p, 8)) return CannotIssue;
        for (U i = 0; i < 16; ++i) palette[i] = (unsigned short)(p[i / 2] >> (i & 1 ? 0 : 16));
        dirty = true;
        return Success;
    }
    if (header & 0xf000)
    {
        const auto *field = Field(header & 127);
        if (!field || field->header != header || !in.Take(p, 1) || p[0] > field->most) return CannotIssue;
        const U reg = header & 127, value = p[0];
        dirty = true;
        switch (reg)
        {
        case DrawR: regs[Foreground] = (regs[Foreground] & 0xff00ffff) | ByteOf(value) << 16; break;
        case DrawG: regs[Foreground] = (regs[Foreground] & 0xffff00ff) | ByteOf(value) << 8; break;
        case DrawB: regs[Foreground] = (regs[Foreground] & 0xffffff00) | ByteOf(value); break;
        case DrawA: regs[Foreground] = (regs[Foreground] & 0x00ffffff) | ByteOf(value) << 24; break;
        case DrawF: regs[reg] = ByteOf(value); break;
        case ChromaColor: case ChromaMask: regs[reg] = value >> 16; break;
        case PatternLength: regs[reg] = value + 1; break;
        default: regs[reg] = value; break;
        }
        return Success;
    }
    const U type = header >> 16, words = VertexWords(type);
    switch (header & 0xfff)
    {
    case PacketInit: Reset(); return Success;
    case PacketWaitDisplay:
        if (switching) host.Pace();
        switching = false;
        return Success;
    case PacketDisplay:
        return in.Take(p, 1) ? drawn(Show(p[0], host)) : CannotIssue;
    case PacketStereoDisplay:
        // shortcut: the picture of one eye; when somebody has the glasses.
        return in.Take(p, 2) ? drawn(Show(p[0], host)) : CannotIssue;
    case PacketPaletteEntries:
        if (!in.Take(p, 2)) return CannotIssue;
        palette[p[0] & 15] = (unsigned short)p[1];
        dirty = true;
        return Success;
    case PacketFrameMarker: return in.Take(p, 2) ? Success : CannotIssue;
    case PacketMemWrite: case PacketMemWriteRect: case PacketMemClearRect:
    {
        const U op = header & 0xfff;
        if (!in.Take(p, op == PacketMemWrite ? 2 : 4)) return CannotIssue;
        const U address = p[0], pitch = p[1], row = op == PacketMemWrite ? p[1] : p[2], rows = op == PacketMemWrite ? 1 : p[3];
        Plane plane;
        if (!Find(address, plane) || !row || !rows || row > BoardBytes || rows > BoardBytes || pitch < row) return CannotIssue;
        const U port = BitsOf(plane.format) == 16 ? ShortPort : BytePort;
        const bool clear = op == PacketMemClearRect;
        p.clear();
        if (!in.Take(p, clear ? 1 : size_t((row + 3) / 4) * rows, port)) return CannotIssue;
        if (clear && Clear(address, pitch, row, rows, p[0])) return Success;
        return drawn(WriteMemory(address, pitch, row, rows, clear ? nullptr : p.data(), p[0]));
    }
    case PacketSprite:
    {
        Plane plane;
        if (!in.Take(p, 2) || !Find(p[0], plane)) return CannotIssue;
        // Runs of bytes: how many to leave out and how many follow, in words that keep the alignment of the target.
        // The type is this driver's: the runs lie as in memory.
        const U port = type ? WordPort : BitsOf(p[1]) == 16 ? ShortPort : BytePort, start = p[0];
        U address = start;
        sprite_words.clear();
        std::vector<std::array<U, 3>> runs;   // address, bytes, where the words lie
        for (;;)
        {
            p.clear();
            if (!in.Take(p, 1)) return CannotIssue;
            const U length = p[0] & 0xffff, gap = p[0] >> 16;
            if (!length) break;
            address += gap;
            if (address + length > plane.address + plane.pitch * plane.height) return CannotIssue;
            const U inset = address & 3;
            if (!in.Take(sprite_words, (inset + length + 3) / 4, port)) return CannotIssue;
            runs.push_back({address, length, U(sprite_words.size() * 4) - ((inset + length + 3) & ~3u) + inset});
            address += length;
        }
        if (runs.empty()) return Success;
        Sync(start, address - start, true);
        for (const auto &r : runs) memcpy(memory + r[0], reinterpret_cast<unsigned char *>(sprite_words.data()) + r[2], r[1]);
        Touch(start, address - start);
        return Success;
    }
    case PacketTriangleFill: case PacketTriangle: case PacketTristrip: case PacketTrifan:
    {
        const U op = header & 0xfff, form = op == PacketTriangleFill ? 1 : type, size = VertexWords(form);
        U count = 3;
        if (op == PacketTristrip || op == PacketTrifan)
        {
            if (!in.Take(p, 1)) return CannotIssue;
            count = p[0] + (op == PacketTristrip ? 2 : 0);
            p.clear();
        }
        if (!size || count < 3 || count > MostTriangles || !in.Take(p, size_t(size) * count)) return CannotIssue;
        std::vector<Vertex> v(count);
        for (U i = 0; i < count; ++i) if (!Decode(form, &p[i * size], v[i])) return CannotIssue;
        for (U i = 0; i + 2 < count; ++i)
            if (!Triangle(v[op == PacketTrifan ? 0 : i], v[i + 1], v[i + 2])) return CannotIssue;
        return Success;
    }
    case PacketDot: case PacketLine: case PacketPolyline: case PacketAALine: case PacketAAEdge: case PacketIntLine: case PacketIntPolyline:
    {
        // shortcut: smooth lines are plain ones and smooth edges are not drawn; when a program shows the difference.
        const U op = header & 0xfff;
        const bool whole = op == PacketIntLine || op == PacketIntPolyline;
        const U form = whole ? 1 : type, size = whole ? 1 : words;
        U count = 1;
        if (op == PacketPolyline || op == PacketIntPolyline)
        {
            if (!in.Take(p, 1)) return CannotIssue;
            count = p[0];
            p.clear();
        }
        if (!size || !count || count > MostTriangles || (whole && type > 1) || !in.Take(p, size_t(size) * (op == PacketDot ? 1 : count + 1))) return CannotIssue;
        if (op == PacketAAEdge) return Success;
        Vertex a, b;
        for (U i = 0; i < count; ++i)
        {
            for (Vertex *v : {&a, &b})
            {
                const U at = op == PacketDot || v == &a ? i : i + 1, point[2] = {p[at] & 0xffff0000, p[at] << 16};
                if (!Decode(form, whole ? point : &p[at * size], *v)) return CannotIssue;
            }
            if (!Line(a, b, i == count - 1 && (!whole || type))) return CannotIssue;
        }
        return Success;
    }
    case PacketSquare: case PacketRectangle:
    {
        const U sizes = (header & 0xfff) == PacketSquare ? 1 : 2;
        Vertex v;
        if (!words || !in.Take(p, sizes + words) || !Decode(type, &p[sizes], v)) return CannotIssue;
        return drawn(Rectangle(v, Fixed(p[0]), Fixed(p[sizes - 1])));
    }
    case PacketSpan:
    {
        // A vertex and what each of its fields but X grows by a pixel; X is where it ends.
        const U color = words ? Layouts[type] & 7 : 0;
        if (!words || color == PackedBgr || color == PackedRgb || !in.Take(p, words * 2)) return CannotIssue;
        Vertex a, step;
        if (!Decode(type, &p[0], a)) return CannotIssue;
        Decode(type, &p[words], step);
        const U l = Layouts[type];
        const double first = std::ceil(std::min(a.x, step.x)), last = std::ceil(std::max(a.x, step.x)), row = std::ceil(a.y), way = a.x < step.x ? 1 : -1;
        if (first == last) return Success;
        // Z and Q grow by signed steps.
        if (l & HasZ) step.z = int(p[words * 2 - 1 - (l & HasUv ? 2 : 0) - (l & HasQ ? 1 : 0)]);
        if (l & HasQ) step.q = int(p[words * 2 - 1]);
        Vertex c[4];
        for (U i = 0; i < 4; ++i)
        {
            Vertex &v = c[i];
            v = a;
            v.x = i == 1 || i == 2 ? last : first;
            v.y = row + (i > 1);
            const double far = way * (v.x - 0.5 - a.x);
            if (color) v.r += step.r * far, v.g += step.g * far, v.b += step.b * far;
            if (l & HasA) v.a += step.a * far;
            if (l & HasF) v.f += step.f * far;
            if (l & HasZ) v.z += step.z * far;
            if (l & HasUv) v.u += step.u * far, v.v += step.v * far;
            if (l & HasQ) v.q = std::max(v.q + step.q * far, 1.0);
        }
        return drawn(Quad(c));
    }
    case PacketAffine:
    {
        if (!in.Take(p, 10)) return CannotIssue;
        const double x = Fixed(p[0]), y = Fixed(p[1]), w = Fixed(p[4]), h = Fixed(p[5]);
        if (w < 0 || h < 0) return CannotIssue;
        const double left = std::ceil(x), right = std::ceil(x + w), top = std::ceil(y), bottom = std::ceil(y + h);
        if (left == right || top == bottom) return Success;
        const U none[2] = {};
        Vertex c[4];
        for (U i = 0; i < 4; ++i)
        {
            Decode(1, none, c[i]);
            c[i].x = i == 1 || i == 2 ? right : left;
            c[i].y = i > 1 ? bottom : top;
            // The steps have 8 bits more behind the point.
            const double dx = (c[i].x - x - 0.5) / 256, dy = (c[i].y - y - 0.5) / 256;
            c[i].u = Fixed(p[2]) + dx * Fixed(p[6]) + dy * Fixed(p[8]);
            c[i].v = Fixed(p[3]) + dx * Fixed(p[7]) + dy * Fixed(p[9]);
        }
        return drawn(Quad(c));
    }
    case PacketWarp: case PacketComposite:
    {
        const bool warp = (header & 0xfff) == PacketWarp;
        if ((!warp && type != Argb8888) || !in.Take(p, warp ? 4 : 6)) return CannotIssue;
        const std::array<U, 6> at = {p[0], p[1], p[2], p[3], warp ? 0 : p[4], warp ? 0 : p[5]};
        const U w = at[1] >> 16, h = at[1] & 0xffff;
        p.clear();
        if (w > 4096 || h > 4096 || !in.Take(p, size_t(w) * h * (warp ? 2 : 1))) return CannotIssue;
        const U none[2] = {};
        Vertex v;
        Decode(1, none, v);
        for (U y = 0; y < h; ++y)
            for (U x = 0; x < w; ++x)
            {
                const U *data = &p[(size_t(y) * w + x) * (warp ? 2 : 1)];
                Vertex c[4] = {v, v, v, v};
                for (U i = 0; i < 4; ++i)
                {
                    c[i].x = (at[0] >> 16) + x + (i == 1 || i == 2);
                    c[i].y = (at[0] & 0xffff) + y + (i > 1);
                    c[i].u = warp ? Fixed(at[2] + data[0]) : Fixed(at[2]) + (Fixed(at[4]) - Fixed(at[2])) * x / w;
                    c[i].v = warp ? Fixed(at[3] + data[1]) : Fixed(at[3]) + (Fixed(at[5]) - Fixed(at[3])) * y / h;
                    if (!warp) c[i].a = data[0] >> 24, c[i].r = data[0] >> 16 & 255, c[i].g = data[0] >> 8 & 255, c[i].b = data[0] & 255;
                }
                if (!Quad(c)) return CannotIssue;
            }
        return Success;
    }
    case PacketParticles:
    {
        if (!in.Take(p, 1)) return CannotIssue;
        const U count = p[0];
        p.clear();
        if (count > MostTriangles || !in.Take(p, count * 4)) return CannotIssue;
        for (U i = 0; i < count; ++i)
        {
            const U *data = &p[i * 4], c = data[3];
            Vertex v;
            v.x = (short)(data[0] >> 16) + (data[1] >> 16) / 2.0;
            v.y = (short)data[0] + (data[1] & 0xffff) / 2.0;
            v.z = data[2];
            v.a = c >> 24, v.r = c >> 16 & 255, v.g = c >> 8 & 255, v.b = c & 255;
            v.f = regs[DrawF];
            if (!Rectangle(v, data[1] >> 16, data[1] & 0xffff)) return CannotIssue;
        }
        return Success;
    }
    case PacketQSpan:
    {
        if (!in.Take(p, 4)) return CannotIssue;
        for (;;)
        {
            if (!in.Take(p, 1)) return CannotIssue;
            if (p.back() == QSpanEnd) break;
            if (!in.Take(p, 5)) return CannotIssue;
        }
        const U none[2] = {};
        for (size_t at = 4; at + 6 <= p.size(); at += 6)
        {
            const U *s = &p[at];
            Vertex c[4];
            for (U i = 0; i < 4; ++i)
            {
                Decode(1, none, c[i]);
                const double far = (i == 1 || i == 2 ? double(s[1] & 0xffff) : 0) - 0.5;
                c[i].x = (short)(s[0] >> 16) + far + 0.5;
                c[i].y = (short)s[0] + (i > 1);
                // The numerators have 7 bits more before the point than Q.
                c[i].q = std::max(s[4] + far * int(p[2]), 1.0);
                c[i].u = (int(s[2]) + far * int(p[0])) * 128 / c[i].q;
                c[i].v = (int(s[3]) + far * int(p[1])) * 128 / c[i].q;
                c[i].z = s[5] + far * int(p[3]);
            }
            if (!Quad(c)) return CannotIssue;
        }
        return Success;
    }
    case PacketBitfill: case PacketBitblt:
    {
        const bool blit = (header & 0xfff) == PacketBitblt;
        if (!in.Take(p, blit ? 3 : 2)) return CannotIssue;
        if (!blit) p.push_back(0);
        return drawn(Raster(blit, p[0] >> 16, p[0] & 0xffff, p[1] >> 16, p[1] & 0xffff, p[2] >> 16, p[2] & 0xffff));
    }
    case PacketSurfaceFill:
    {
        if (!in.Take(p, 11)) return CannotIssue;
        const std::array<U, 11> a = {p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10]};
        U before[Registers];
        memcpy(before, regs, sizeof regs);
        const U to[] = {DstBase, DstStride, DstFormat, Foreground, Background, Pattern, PatternLength, PatternOffset};
        for (U i = 0; i < 8; ++i) regs[to[i]] = a[i];
        regs[PatternEnable] = a[8] != 0;
        regs[PatternOpaque] = a[8] > 1;
        const bool well = Raster(false, a[9] >> 16, a[9] & 0xffff, a[10] >> 16, a[10] & 0xffff, 0, 0);
        memcpy(regs, before, sizeof regs);
        dirty = true;
        return drawn(well);
    }
    case PacketSurfaceCopy:
    {
        if (!in.Take(p, 7)) return CannotIssue;
        const std::array<U, 7> a = {p[0], p[1], p[2], p[3], p[4], p[5], p[6]};
        U before[Registers];
        memcpy(before, regs, sizeof regs);
        Reset();
        regs[DstBase] = regs[SrcBase] = a[0];
        regs[DstStride] = regs[SrcStride] = a[1];
        regs[DstFormat] = regs[SrcFormat] = a[2];
        regs[AluMode] = a[3];
        const bool well = Raster(true, a[4] >> 16, a[4] & 0xffff, a[5] >> 16, a[5] & 0xffff, a[6] >> 16, a[6] & 0xffff);
        memcpy(regs, before, sizeof regs);
        dirty = true;
        return drawn(well);
    }
    case PacketBitbltMem: case PacketLookup:
    {
        const bool lookup = (header & 0xfff) == PacketLookup;
        if (!in.Take(p, lookup ? 2 : 3)) return CannotIssue;
        const U x = p[0] >> 16, y = p[0] & 0xffff, h = p[1] & 0xffff, given = p[1] >> 16, each = lookup ? 1 : p[2];
        const U row = lookup ? (given + 3) / 4 : given;   // in words
        p.clear();
        Plane to, table;
        if ((each != 1 && each != 2 && each != 4) || !in.Take(p, size_t(row) * h) || !Target(to)) return CannotIssue;
        if (!row || !h) return Success;
        const unsigned char *bytes = reinterpret_cast<const unsigned char *>(p.data());
        if (lookup)
        {
            if (!SourcePlane(table, true) || BitsOf(table.format) < 8 || BitsOf(to.format) != 16) return CannotIssue;
            const U size = BitsOf(table.format) / 8, at = table.address + table.offset;
            if (at + 256 * size > BoardBytes) return CannotIssue;
            Sync(at, 256 * size, false);
            picture_pixels.resize(size_t(given) * h);
            for (U j = 0; j < h; ++j)
                for (U i = 0; i < given; ++i)
                {
                    const unsigned char *e = memory + at + bytes[size_t(j) * row * 4 + i] * size;
                    picture_pixels[size_t(j) * given + i] = Texel(size == 2 ? e[0] | e[1] << 8 : *e, table.format);
                }
            picture = Gpu::Surface{};
            picture.a_mask = 0xff000000u, picture.r_mask = 0xff0000, picture.g_mask = 0xff00, picture.b_mask = 0xff;
            picture.bit_count = 32;
            picture.width = int(given);
            picture.pitch = int(given * 4);
        }
        else if (BitsOf(to.format) == 16)
        {
            picture_pixels = p;
            picture = View({0, row * 2, h, row * 4, to.format, 0}, regs[DstBgr]);
        }
        else
        {
            const U end = std::min(row * 4, to.width > x ? to.width - x : 0);
            const U at = to.address + to.offset;
            Sync(at, to.pitch * to.height, true);
            for (U j = 0; j < h && y + j < to.height && end; ++j) memcpy(memory + at + (y + j) * to.pitch + x, bytes + size_t(j) * row * 4, end);
            Touch(at, to.pitch * to.height);
            return Success;
        }
        static U serial = 0;
        picture.bits = reinterpret_cast<unsigned char *>(picture_pixels.data());
        picture.height = int(h);
        picture.owner = owner;
        picture.handle = 0x3fffffff;
        picture.generation = ++serial;
        const bool well = Pictured(picture, x, y, picture.width, h, 0, 0, lookup ? Picture : Raw);
        End();   // Forget may take the open batch along
        gpu.Forget(owner, picture.handle);
        return drawn(well);
    }
    case PacketPalette:
    {
        if (!in.Take(p, 1)) return CannotIssue;
        const U first = p[0] >> 16, count = p[0] & 0xffff;
        p.clear();
        if (first + count > 256 || !in.Take(p, count)) return CannotIssue;
        for (U i = 0; i < count; ++i) display_colors[first + i] = p[i] & 0xffffff;
        return Success;
    }
    default: return CannotIssue;
    }
}
bool Context::WriteMemory(U address, U pitch, U row, U rows, const U *data, U pattern)
{
    Plane plane;
    if (!Find(address, plane)) return false;
    const unsigned long long bytes = (unsigned long long)pitch * (rows - 1) + row;
    if (bytes > plane.pitch * plane.height - plane.offset) return false;
    Sync(address, U(bytes), true);
    for (U y = 0; y < rows; ++y)
    {
        unsigned char *to = memory + address + y * pitch;
        if (data) memcpy(to, data + y * ((row + 3) / 4), row);
        else for (U x = 0; x < row; ++x) to[x] = (unsigned char)(pattern >> (x & 3) * 8);
    }
    Touch(address, U(bytes));
    return true;
}
// A rectangle of what the GPU draws into stays there.
bool Context::Clear(U address, U pitch, U row, U rows, U pattern)
{
    Plane plane;
    Find(address, plane);
    const auto found = targets.find(plane.address);
    if (found == targets.end() || pattern >> 16 != (pattern & 0xffff) || U(found->second.pitch) != pitch || (row | plane.offset) & 1) return false;
    const Gpu::Surface to = found->second;
    const int left = int(plane.offset % pitch / 2), top = int(plane.offset / pitch);
    const int rect[4] = {left, top, left + int(row / 2), top + int(rows)};
    if (rect[2] > to.width || rect[3] > to.height) return false;
    Gpu::State whole;
    whole.viewport_width = to.width;
    whole.viewport_height = to.height;
    const Gpu::Surface *color = &to;
    if (to.depth)
    {
        color = nullptr;
        for (const auto &t : targets)
            if (!t.second.depth && t.second.width == to.width && t.second.height == to.height) color = &t.second;
        if (!color) return false;
    }
    End();
    if (!gpu.Begin(*color, to.depth ? &to : nullptr)) return false;
    U argb = 0;
    if (!to.depth)
    {
        argb = Unpack(pattern & 0xffff, to.handle >> 24 & 15);
        if (to.handle >> 28 & 1) argb = SwapRedBlue(argb);
    }
    gpu.Clear(to.depth ? 2 : 1, argb, float((pattern & 0xffff) / 65535.0), 0, rect, 1, whole);
    gpu.End();
    Touch(address, pitch * (rows - 1) + row);
    return true;
}
bool Context::Show(U address, Card::Host &host)
{
    Plane p;
    if (!Find(address, p) || BitsOf(p.format) < 8) return false;
    p.offset = 0;
    if (display_pitch) p.width = display_pitch * 8 / BitsOf(p.format), p.height = p.height * p.pitch / display_pitch, p.pitch = display_pitch;
    if (screen && (p.width < display_width || p.height < display_height)) return false;
    End();
    if (switching && screen) host.Pace();
    switching = true;
    monitor = p.address;
    Gpu::Surface s = View(p, false);
    if (screen && display_bits == 16 && p.format == Rgb565)
    {
        host.Show(window, s);
        return true;
    }
    Sync(p.address, p.pitch * p.height, false);
    // The monitor or the window takes 32 bits, or 565 in a mode of 16.
    const bool narrow = screen && display_bits == 16;
    const U width = screen ? display_width : p.width, height = screen ? display_height : p.height;
    shown.resize(size_t(width) * height);
    s.bits = reinterpret_cast<unsigned char *>(shown.data());
    s.width = int(width);
    s.height = int(height);
    s.pitch = int(narrow ? width * 2 : width * 4);
    s.bit_count = narrow ? 16 : 32;
    for (U y = 0; y < height; ++y)
        for (U x = 0; x < width; ++x)
        {
            const unsigned char *from = memory + p.address + y * p.pitch + x * BitsOf(p.format) / 8;
            const U c = p.format == Index8 ? display_colors[*from] : Unpack(BitsOf(p.format) == 16 ? from[0] | from[1] << 8 : *from, p.format);
            if (narrow) reinterpret_cast<unsigned short *>(shown.data())[size_t(y) * width + x] = (unsigned short)Pack(c, Rgb565);
            else shown[size_t(y) * width + x] = c;
        }
    host.Show(window, s);
    return true;
}

// ---------------------------------------------------------------------------
// The functions.

// The words behind the last ones, for a packet of this driver's.
std::vector<unsigned> &Context::Words(List &list)
{
    if (list.segments.empty() || list.segments.back().guest || list.segments.back().port != WordPort) list.segments.emplace_back();
    return list.segments.back().copy;
}
void Context::Set(List &list, U reg, U value)
{
    auto &w = Words(list);
    w.push_back(Field(reg)->header);
    w.push_back(value);
}
// Rows of the program's memory, each filled up to a word.
bool Context::Copy(List &list, U address, U row, U rows, U pitch, U port, Card::Host &host)
{
    const size_t words = (row + 3) / 4;
    if (!address || !row || !rows || words * rows > BoardBytes / 4) return false;
    Segment s;
    s.port = port;
    s.copy.resize(words * rows);
    if (pitch == words * 4) { if (!host.Read(address, s.copy.data(), U(words * 4 * rows))) return false; }
    else for (U y = 0; y < rows; ++y) if (!host.Read(address + y * pitch, s.copy.data() + y * words, row)) return false;
    list.copied += s.copy.size();
    list.segments.push_back(std::move(s));
    return true;
}
unsigned Context::Source(U object, U address) const
{
    if (!object) return address;
    const auto m = memories.find(object);
    return m == memories.end() ? 0 : address ? address : m->second.address;
}
bool Context::Payload(List &list, U object, U address, U bytes, U port, Card::Host &host)
{
    return Copy(list, Source(object, address), bytes, 1, 0, port, host);
}
bool Context::Upload(List &list, U address, U target_pitch, U data, U pitch, U row, U rows, U format, Card::Host &host)
{
    List packet_only;
    if (!Copy(packet_only, data, row, rows, pitch, BitsOf(format) == 16 ? ShortPort : BytePort, host)) return false;
    auto &w = Words(list);
    w.insert(w.end(), {PacketMemWriteRect, address, target_pitch, row, rows});
    list.copied += packet_only.copied;
    list.segments.push_back(std::move(packet_only.segments[0]));
    return true;
}
unsigned Context::Vertices(List &list, U header, U type, const U *addresses, U count, U each, Card::Host &host)
{
    const U bytes = VertexWords(type) * 4;
    if (!bytes || !each || each > MostTriangles) return VlParameterError;
    std::vector<U> read(size_t(count) * each * bytes / 4);
    for (U i = 0; i < count; ++i)
        if (!addresses[i] || !host.Read(addresses[i], read.data() + size_t(i) * each * bytes / 4, each * bytes)) return VlParameterError;
    auto &w = Words(list);
    w.push_back(type << 16 | header);
    if (header == PacketTristrip || header == PacketPolyline) w.push_back(header == PacketTristrip ? each - 2 : each - 1);
    if (header == PacketTrifan) w.push_back(each);
    w.insert(w.end(), read.begin(), read.end());
    return VlSuccess;
}
unsigned Context::Setter(U function, const U *a, List &list)
{
    for (const auto &s : Setters)
    {
        if (s.function != function) continue;
        const auto *field = Field(s.reg);
        U value = a[1];
        if (s.convert == Chroma)
        {
            if (!BitsOf(a[2]) || BitsOf(a[2]) == 4) return VlParameterError;
            value <<= 16;
        }
        else if (s.convert == Bgr) value = SwapRedBlue(value) & 0xffffff;
        else if (s.convert == Bgra) value = SwapRedBlue(value);
        else if (s.convert == Rgb) value &= 0xffffff;
        else if (s.convert == Byte) value &= 255;
        else if (s.convert == LessOne) --value;
        const bool format = s.reg == SrcFormat || s.reg == DstFormat, stride = s.reg == SrcStride || s.reg == DstStride || s.reg == ZStride;
        if (format && (value > field->most || (value && !BitsOf(value)))) return VlBadFormat;
        Plane plane;
        if (value > field->most || (stride && !LineBytes(value)) || ((s.reg == SrcBase || s.reg == DstBase || s.reg == ZBase) && !Find(value, plane))) return VlParameterError;
        Set(list, s.reg, value);
        return VlSuccess;
    }
    return ~0u;
}

unsigned Context::Call(U function, const U *a, Card::Host &host)
{
    const U result = function < FirstOfVerite ? Redline(function, a, host) : Verite(function, a, host);
    // A handler is guest code, which only a call that may wait can run; the error of any other waits for the next of those.
    if (!Fast(function))
        for (Problem *problem : {&verite, &redline})
            if (problem->waits)
            {
                problem->waits = false;
                const U args[] = {handle, problem->routine, problem->error, 0};
                host.Call(problem->handler, args, 4);
            }
    return result;
}

unsigned Context::Verite(U function, const U *a, Card::Host &host)
{
    auto fail = [&](U error) { return Report(function, error); };
    auto out = [&](U address, U value) { return address && host.Write(address, &value, 4); };
    const bool ours = handle && a[0] == handle;   // where the first word is the board
    switch (function)
    {
    case V_RegisterErrorHandler: verite.handler = a[0]; return Success;
    case V_GetErrorHandler: return verite.handler;
    case V_GetFunctionName: return Text(a[0], a[1], a[2], true, false, host);
    case V_GetErrorText: return Text(a[0], a[1], a[2], false, false, host);
    case V_GetLastError:
        if (!a[0] || !a[1] || !a[2]) return ParameterError;
        if (!verite.error) return NoError;
        return out(a[0], verite.routine) && out(a[1], verite.error) && out(a[2], 0) ? Success : ParameterError;
    case V_EnumVeriteBoards:
    {
        // A V2200 on the bus: device, addresses, memory, port and bus master, VGA.
        const U info[] = {0x2000, 0, 0, BoardBytes, 0x01010000};
        if (!a[2] || !host.Write(a[2], info, sizeof info)) return fail(ParameterError);
        return a[1] ? fail(CannotGetBoard) : Success;
    }
    case V_CreateVerite:
        if (!a[2] || !out(a[2], 0) || a[0]) return fail(ParameterError);
        if (!Open(host)) return fail(CannotGetBoard);
        window = a[1];
        out(a[2], handle);
        return Success;
    case V_DestroyVerite:
        if (!ours) return fail(ParameterError);
        Close(host);
        return Success;
    case V_GetUseDMA: return ours;
    case V_SetUserPrivate: if (ours) user_private = a[1]; return 0;
    case V_GetUserPrivate: return ours ? user_private : 0;
    case V_Stride: return Stride(a[1]);
    case V_Linebytes: return LineBytes(a[1]);
    case V_GetDisplayType: return ours ? display_type : 0;
    case V_SetDisplayType:
        if (!ours || (a[1] != 1 && a[1] != 2)) return fail(ParameterError);
        if (a[1] == 1 && screen)
        {
            host.Show(0, Gpu::Surface{});
            host.CloseScreen();
            screen = false;
        }
        display_type = a[1];
        return Success;
    case V_SetDisplayMode:
        if (!ours || !a[1] || !a[2] || !a[3]) return fail(ParameterError);
        if (display_type != 2) return fail(FullscreenOnly);
        display_bits = a[3] == 16 ? 16 : 32;
        if (!host.OpenScreen(int(a[1]), int(a[2]), int(display_bits))) return fail(CannotSetMode);
        screen = true;
        display_width = a[1];
        display_height = a[2];
        display_pitch = 0;
        return Success;
    case V_SetDisplayLinebytes:
        if (!ours || a[1] & 3 || a[1] > 16384) return fail(ParameterError);
        if (display_type != 2) return fail(FullscreenOnly);
        display_pitch = a[1];
        return Success;

    case V_AllocLockedMem: case V_AllocMemoryObject:
    {
        const bool owned = function == V_AllocLockedMem;
        const U size = owned ? a[1] : a[2], address = !ours || !size || size > 0x7fffffff ? 0 : owned ? host.Allocate(size) : a[1];
        if (!address) return 0;
        memories[next += 16] = {address, size, owned, owned};
        return next;
    }
    case V_SetMemoryObject: case V_GetMemoryObjectAddress: case V_GetMemoryObjectSize: case V_GetMemoryObjectStatus:
    {
        const auto m = memories.find(a[0]);
        const bool there = m != memories.end();
        if (function == V_GetMemoryObjectAddress) return there ? m->second.address : 0;
        if (function == V_GetMemoryObjectSize) return there ? m->second.size : 0;
        if (function == V_GetMemoryObjectStatus) return there && m->second.locked ? 0x101 : 0x102;
        if (!there) return ParameterError;
        if (!a[1]) return Success;
        if (m->second.owned || !a[2]) return ParameterError;
        m->second = {a[1], a[2], false, false};
        return Success;
    }
    case V_FreeMemoryObject: case V_FreeLockedMem: case V_LockPages: case V_UnlockPages:
    {
        const auto m = memories.find(a[1]);
        if (!ours || m == memories.end()) return fail(ParameterError);
        if (function == V_LockPages || function == V_UnlockPages) m->second.locked = function == V_LockPages;
        else
        {
            if (m->second.owned) host.Free(m->second.address);
            memories.erase(m);
        }
        return Success;
    }

    case V_CreateCmdBuffer:
    {
        List list;
        list.capacity = a[2] ? a[2] / 4 : 128;
        list.dma_capacity = a[1];
        if (!ours || int(a[1]) < 0 || int(a[2]) < 0 || !list.capacity || !(list.words = host.Allocate(list.capacity * 4))) return 0;
        lists[next += 16] = std::move(list);
        return next;
    }
    case V_DestroyCmdBuffer: case V_ResetCmdBuffer: case V_SetCmdBufferCallBack: case V_GetCmdBufferCallBack: case V_GetCmdBufferHandle:
    case V_GetCmdBufferFreeSpace:
    {
        const auto l = lists.find(a[0]);
        if (l == lists.end()) return function == V_DestroyCmdBuffer ? fail(ParameterError) : function == V_GetCmdBufferFreeSpace ? U(ParameterError) : 0;
        List &list = l->second;
        switch (function)
        {
        case V_DestroyCmdBuffer: host.Free(list.words); lists.erase(l); return Success;
        case V_ResetCmdBuffer: list.segments.clear(); list.copied = 0; list.used = list.dma_used = 0; return 0;
        // A list that is full draws what it holds and goes on, which is what the callback is for; so it is only kept.
        case V_SetCmdBufferCallBack: list.callback = a[1]; return 0;
        case V_GetCmdBufferCallBack: return list.callback;
        case V_GetCmdBufferHandle: return handle;
        default: return out(a[1], list.capacity - list.used) && out(a[2], list.dma_capacity - list.dma_used) ? Success : ParameterError;
        }
    }
    case V_IssueCmdBuffer: case V_IssueCmdBufferAsync: case V_QueryCmdBuffer:
    {
        const auto l = lists.find(a[1]);
        if (!ours || l == lists.end()) return fail(ParameterError);
        return function == V_QueryCmdBuffer ? BufferAvailable : fail(Run(l->second, false, host));
    }
    case V_AddToCmdList:
    {
        U id = 0;
        const auto l = a[0] && host.Read(a[0], &id, 4) ? lists.find(id) : lists.end();
        if (l == lists.end() || a[1] > 0x1fffffff) return fail(ParameterError), 0;
        List &list = l->second;
        if (!a[1]) return list.words + list.used * 4;
        if (a[1] > list.capacity) return fail(BufferTooSmall), 0;
        if (a[1] > list.capacity - list.used)
            if (const U error = Run(list, true, host); error != Success) return fail(error), 0;
        const U at = list.used;
        list.used += a[1];
        if (!list.segments.empty() && list.segments.back().guest) list.segments.back().count += a[1];
        else
        {
            Segment s;
            s.guest = true;
            s.at = at;
            s.count = a[1];
            list.segments.push_back(std::move(s));
        }
        return list.words + at * 4;
    }
    case V_AddToDMAList:
    {
        U id = 0;
        const auto l = a[0] && host.Read(a[0], &id, 4) ? lists.find(id) : lists.end();
        if (l == lists.end() || a[1] > 3 || !a[4] || a[4] > BoardBytes / 4 || !a[3] || (a[2] && !memories.count(a[2]))) return fail(ParameterError);
        List &list = l->second;
        if (list.dma_used >= list.dma_capacity)
            if (const U error = Run(list, true, host); error != Success) return fail(error);
        ++list.dma_used;
        return Copy(list, a[3], a[4] * 4, 1, 0, a[1], host) ? U(Success) : fail(ParameterError);
    }
    case V_RegisterSyncCmd:
        if (!ours) return ParameterError;
        sync_command = a[1];
        return Success;

    case V_CreateBufferGroup: case V_PointBufferGroup:
    {
        if (!a[1] || !out(a[1], 0)) return fail(ParameterError);
        U made = 0;
        const U error = ours ? CreateGroup(a[3], a[4], a[5], a[6], a[7], function == V_PointBufferGroup ? a[8] : 0, function == V_CreateBufferGroup, made, host) : U(ParameterError);
        if (a[2]) out(a[2], made ? groups[made].pitch * a[7] * a[4] : 0);
        out(a[1], made);
        return fail(error);
    }
    case V_BltDisplayBuffer: return ours ? fail(Blit(a, host)) : fail(ParameterError);
    case V_GetBufferMask: case V_GetNumBuffers: case V_GetBufferAddress: case V_GetBufferStride: case V_GetBufferLinebytes:
    case V_SwapBuffers: case V_GetBufferDC: case V_ReleaseBufferDC:
    {
        const auto found = groups.find(a[0]);
        if (found == groups.end()) return function == V_SwapBuffers || function == V_GetBufferDC || function == V_ReleaseBufferDC ? fail(ParameterError) : 0;
        Group &g = found->second;
        const U colors = g.count - (g.mask & ZBufferMask);
        switch (function)
        {
        case V_GetBufferMask: return g.mask;
        case V_GetNumBuffers: return g.count;
        case V_GetBufferDC: return fail(CannotGetDc);
        case V_ReleaseBufferDC: return fail(CannotReleaseDc);
        case V_SwapBuffers:
            if (a[1] >= colors || a[2] >= colors) return fail(InvalidBuffer);
            std::swap(g.slot[a[1]], g.slot[a[2]]);
            return Success;
        default:
            if (a[1] >= g.count) return 0;
            if (function == V_GetBufferAddress) return g.base ? g.base + g.slot[a[1]] * g.pitch * g.height : 0;
            return function == V_GetBufferStride ? Stride(g.pitch) : g.pitch;
        }
    }
    case V_DestroyBufferGroup: case V_IsBufferLost: case V_RestoreBuffer: case V_LockBuffer: case V_UnlockBuffer: case V_ReadBuffer:
    {
        const auto found = groups.find(a[1]);
        const bool there = ours && found != groups.end();
        if (function == V_IsBufferLost) return !there || a[2] >= found->second.count;
        if (function == V_LockBuffer && (!there || a[2] >= found->second.count || !found->second.base)) return 0;
        if (!there) return fail(ParameterError);
        if (function == V_DestroyBufferGroup) return DestroyGroup(a[1], host), Success;
        const Group &g = found->second;
        if (a[2] >= g.count) return fail(InvalidBuffer);
        const U bytes = g.pitch * g.height, at = g.base + g.slot[a[2]] * bytes;
        switch (function)
        {
        case V_RestoreBuffer: return Success;
        case V_LockBuffer:
            Sync(at, bytes, true);
            Touch(at, bytes);
            locked[at] = bytes;
            return board + at;
        case V_UnlockBuffer:
            locked.erase(at);
            Sync(at, bytes, true);
            Touch(at, bytes);
            return Success;
        default:   // V_ReadBuffer
        {
            const U row = RowBytes(g.format, a[5]);
            if (!a[8] || a[3] > g.width || a[5] > g.width - a[3] || a[4] > g.height || a[6] > g.height - a[4] || a[7] < row || !g.base) return fail(ParameterError);
            Sync(at, bytes, false);
            for (U y = 0; y < a[6]; ++y)
                if (!host.Write(a[8] + y * a[7], memory + at + (a[4] + y) * g.pitch + a[3] * BitsOf(g.format) / 8, row)) return fail(ParameterError);
            return Success;
        }
        }
    }
    case V_GetBoardAddress:
        if (!ours || a[1] < board + FirstAddress || a[1] - board >= BoardBytes) return ParameterError;
        return out(a[2], a[1] - board) ? Success : ParameterError;

    case V_GetAvailableVidMem:
    {
        U base, available;
        if (!ours) return ParameterError;
        Gap(0, base, available);
        return out(a[1], BoardBytes) && out(a[2], available) ? Success : ParameterError;
    }
    case V_GetLargestBuffer:
    {
        U base, available, made = 0;
        if (!ours || !a[1] || !a[2] || !a[3] || a[3] > 4096) return ParameterError;
        const U error = CreateGroup(0, 1, Rgb565, a[3], std::min(Gap(0, base, available) / (a[3] * 2), 4096u), 0, true, made, host);
        out(a[1], made);
        out(a[2], made ? groups[made].pitch * groups[made].height : 0);
        return error;
    }
    case V_EnumDisplayModes:
    {
        U filter[4] = {}, mode[4] = {};
        if (!ours || !a[1] || (a[2] && !host.Read(a[2], filter, sizeof filter))) return ParameterError;
        const U at = host.Allocate(sizeof mode);
        for (U i = 0; at && host.Mode(i, mode); ++i)
        {
            bool wanted = true;
            for (U j = 0; j < 4; ++j) wanted = wanted && (!filter[j] || filter[j] == mode[j]);
            const U args[] = {at, a[3]};
            if (wanted && host.Write(at, mode, sizeof mode) && host.Call(a[1], args, 2)) break;
        }
        host.Free(at);
        return Success;
    }
    default: return fail(ParameterError);
    }
}
// V_BltDisplayBuffer(board, to, index, rectangle, from, index, rectangle)
unsigned Context::Blit(const U *a, Card::Host &host)
{
    const auto t = groups.find(a[1]), f = groups.find(a[4]);
    if (t == groups.end() || f == groups.end() || t->second.format != f->second.format || BitsOf(f->second.format) < 8 || !t->second.base || !f->second.base) return ParameterError;
    const Group &to = t->second, &from = f->second;
    if (a[2] >= to.count - (to.mask & ZBufferMask) || a[5] >= from.count - (from.mask & ZBufferMask)) return InvalidBuffer;
    int d[4] = {0, 0, int(to.width), int(to.height)}, s[4] = {0, 0, int(from.width), int(from.height)}, client[4];
    if ((a[3] && !host.Read(a[3], d, sizeof d)) || (a[6] && !host.Read(a[6], s, sizeof s))) return ParameterError;
    const bool front = !a[2] && to.mask & PrimaryMask;
    // In a window the rectangle of the front buffer is one of the screen.
    if (front && a[3] && display_type == 1 && host.Client(window, client) && !memcmp(client, d, sizeof d))
        d[0] = d[1] = 0, d[2] = int(to.width), d[3] = int(to.height);
    auto inside = [](const int *r, const Group &g) { return r[0] >= 0 && r[1] >= 0 && r[0] < r[2] && r[1] < r[3] && r[2] <= int(g.width) && r[3] <= int(g.height); };
    if (!inside(d, to) || !inside(s, from)) return ParameterError;
    const U size = BitsOf(to.format) / 8, source = from.base + from.slot[a[5]] * from.pitch * from.height, target_at = to.base + to.slot[a[2]] * to.pitch * to.height;
    Sync(source, from.pitch * from.height, false);
    Sync(target_at, to.pitch * to.height, true);
    const std::vector<unsigned char> copy(memory + source, memory + source + from.pitch * from.height);
    const int width = d[2] - d[0], height = d[3] - d[1];
    for (int y = 0; y < height; ++y)
    {
        const unsigned char *row = copy.data() + size_t(s[1] + y * (s[3] - s[1]) / height) * from.pitch;
        unsigned char *out = memory + target_at + size_t(d[1] + y) * to.pitch + size_t(d[0]) * size;
        if (width == s[2] - s[0]) memcpy(out, row + size_t(s[0]) * size, size_t(width) * size);
        else for (int x = 0; x < width; ++x) memcpy(out + size_t(x) * size, row + size_t(s[0] + x * (s[2] - s[0]) / width) * size, size);
    }
    Touch(target_at, to.pitch * to.height);
    if (!front) return Success;
    switching = false;
    return Show(target_at, host) ? Success : CannotBlit;
}

unsigned Context::Redline(U function, const U *a, Card::Host &host)
{
    auto fail = [&](U error) { return Report(function, error); };
    auto out = [&](U address, U value) { return address && host.Write(address, &value, 4); };
    // The v_surface as the program may have changed it, and its buffers.
    U surface[16] = {};
    const Group *group = nullptr;
    auto load = [&](U address)
    {
        if (!address || !host.Read(address, surface, sizeof surface)) return false;
        const auto g = groups.find(surface[15]);
        if (g != groups.end()) group = &g->second;
        return group != nullptr;
    };
    auto translate = [](U error) { return error == Success ? VlSuccess : error == AllocationFailed ? VlAllocationFailed : error == BadFormat ? VlBadFormat : VlParameterError; };
    const bool ours = handle && a[0] == handle;
    switch (function)
    {
    case VL_RegisterErrorHandler: redline.handler = a[0]; return VlSuccess;
    case VL_GetErrorHandler: return redline.handler;
    case VL_GetFunctionName: return Text(a[0], a[1], a[2], true, true, host);
    case VL_GetErrorText: return Text(a[0], a[1], a[2], false, true, host);
    case VL_GetLastError:
        if (!a[0] || !a[1] || !a[2]) return VlParameterError;
        if (!redline.error) return VlNoError;
        return out(a[0], redline.error) && out(a[1], redline.routine) && out(a[2], 0) ? VlSuccess : VlParameterError;
    case VL_GetExtensions:
        if (!ours) return fail(632), 0;
        if (!extension_text && (extension_text = host.Allocate(16))) host.Write(extension_text, " Display1 ", 11);
        return extension_text;
    case VL_GetExtensionFunction:
    {
        char name[24] = {};
        for (U i = 0; a[0] && i < sizeof name - 1 && host.Read(a[0] + i, name + i, 1) && name[i]; ++i) {}
        for (U i = 0; i < 3; ++i) if (!strcmp(name, Functions[FirstExtension + i].name)) return extensions[i];
        return 0;
    }
    case VL_OpenVerite:
        if (!a[1] || !out(a[1], 0)) return fail(VlParameterError);
        if (!Open(host)) return fail(VlOpenFailed);
        window = a[0];
        out(a[1], handle);
        return VlSuccess;
    case VL_CloseVerite:
        if (!ours) return fail(VlParameterError);
        Close(host);
        return VlSuccess;
    case VL_VertexSize: return VertexWords(a[0]) * 4;
    case VL_QOffset: return VertexWords(a[0]) && Layouts[a[0]] & HasQ ? VertexWords(a[0]) * 4 - 4 : ~0u;
    case VL_QNormalize:
    {
        U q[3];
        for (U i = 0; i < 3; ++i) if (!a[i] || !host.Read(a[i], &q[i], 4)) return 0;
        NormalizeQ(q);
        for (U i = 0; i < 3; ++i) out(a[i], q[i]);
        return 0;
    }
    case VL_CreateSurface: case VL_PointSurface:
    {
        U made = 0;
        if (!ours || !a[1] || !out(a[1], 0)) return fail(VlParameterError);
        const bool point = function == VL_PointSurface;
        const U error = CreateGroup(a[2], a[3], a[4], a[5], a[6], point ? a[7] : 0, !point, made, host);
        if (made) out(a[1], groups[made].surface);
        return fail(translate(error));
    }
    case VL_DestroySurface: case VL_RestoreSurface:
        if (!ours || !load(a[1])) return fail(VlParameterError);
        if (function == VL_DestroySurface) DestroyGroup(surface[15], host);
        return VlSuccess;
    case VL_SetSurfaceChromaKey: case VL_SetSurfaceChromaColor: case VL_SetSurfaceChromaMask: case VL_SetSurfaceColorPad: case VL_SetSurfaceBGR:
    case VL_SetSurfaceClamp:
    {
        if (!load(a[0])) return fail(VlParameterError);
        const U at = function == VL_SetSurfaceChromaColor ? 3 : function == VL_SetSurfaceChromaMask ? 4 : function == VL_SetSurfaceChromaKey ? 5 :
                     function == VL_SetSurfaceColorPad ? 6 : function == VL_SetSurfaceBGR ? 7 : 8;
        const U value = at < 5 ? a[1] & 0xffff : at < 8 ? a[1] != 0 : (surface[8] & ~3u) | (a[1] ? 1 : 0) | (a[2] ? 2 : 0);
        return out(a[0] + at * 4, value) ? VlSuccess : fail(VlParameterError);
    }
    case VL_SetSurfaceTexturePalette:
    {
        U colors[16];
        if (!load(a[0]) || !surface[9] || a[1] > 16 || a[2] > 16 - a[1] || !host.Read(a[3], colors, a[2] * 4) || !host.Write(surface[9] + a[1] * 4, colors, a[2] * 4))
            return fail(VlParameterError);
        return VlSuccess;
    }
    default: break;
    }

    // Everything else goes into a list.
    U id = 0;
    const auto l = a[0] && host.Read(a[0], &id, 4) ? lists.find(id) : lists.end();
    if (l == lists.end()) return fail(VlParameterError);
    List &list = l->second;
    if (list.copied > BoardBytes / 4)
        if (Run(list, true, host) != Success) return fail(VlAddFailed);
    if (const U error = Setter(function, a, list); error != ~0u) return fail(error);
    auto plane = [&](U index) { return group->base + group->slot[index] * group->pitch * group->height; };
    auto add = [&](std::initializer_list<U> words) { auto &w = Words(list); w.insert(w.end(), words); return VlSuccess; };
    auto xy = [](U x, U y) { return x << 16 | (y & 0xffff); };
    auto destination = [&]
    {
        Set(list, DstBase, plane(group->mask & PrimaryMask && group->count - (group->mask & ZBufferMask) > 1));
        Set(list, DstFormat, group->format);
        Set(list, DstStride, Stride(group->pitch));
        return VlSuccess;
    };
    switch (function)
    {
    case VL_ContextInit: return add({PacketInit});
    case VL_FrameMarker: return add({0x5a3cu << 16 | PacketFrameMarker, 0xa5c31697u, a[1]});
    case VL_WaitForDisplaySwitch: return display_type == 2 ? add({PacketWaitDisplay}) : fail(FullscreenOnly);
    case VL_SetDisplayBase: case VL_SetStereoDisplayBase:
    {
        Plane p;
        if (display_type != 2) return fail(FullscreenOnly);
        if (!Find(a[1], p) || p.offset) return fail(VlParameterError);
        return function == VL_SetDisplayBase ? add({PacketDisplay, a[1]}) : add({PacketStereoDisplay, a[1], a[2]});
    }
    case VL_SwapDisplaySurface:
    {
        if (!load(a[1])) return fail(VlParameterError);
        if (display_type != 2) return fail(FullscreenOnly);
        if (!(group->mask & PrimaryMask) || group->count - (group->mask & ZBufferMask) < 2) return fail(VlRequiresBackBuffer);
        add({PacketDisplay, plane(1)});
        Group &g = groups.at(surface[15]);
        std::swap(g.slot[0], g.slot[1]);
        return destination();
    }
    case VL_InstallDstBuffer: return load(a[1]) && group->base ? destination() : fail(VlParameterError);
    case VL_InstallZBuffer:
        if (!load(a[1]) || !group->base) return fail(VlParameterError);
        Set(list, ZBase, plane(group->count - 1));
        Set(list, ZStride, Stride(group->pitch));
        return VlSuccess;
    case VL_InstallTextureMap: case VL_InstallTextureMapBasic:
    {
        if (!load(a[1]) || !group->base || !surface[0] || !surface[1] || !BitsOf(surface[2])) return fail(VlParameterError);
        const U pitch = RowBytes(surface[2], surface[0]);
        Set(list, SrcBase, plane(0));
        Set(list, SrcFormat, surface[2]);
        Set(list, SrcStride, Stride(pitch));
        auto mask = [](U size) { return size & (size - 1) ? WholeTexture : size - 1; };
        Set(list, UMask, mask(surface[0]));
        Set(list, VMask, mask(surface[1]));
        Set(list, UMultiplier, WholeTexture);
        Set(list, VMultiplier, WholeTexture);
        if (BitsOf(surface[2]) == 4)
        {
            U colors[16] = {}, w[9] = {TexturePalette};
            if (surface[9]) host.Read(surface[9], colors, sizeof colors);
            for (U i = 0; i < 16; ++i) w[1 + i / 2] |= Pack(colors[i], surface[2] - 4) << (i & 1 ? 0 : 16);
            Words(list).insert(Words(list).end(), w, w + 9);
        }
        if (function == VL_InstallTextureMapBasic) return VlSuccess;
        Set(list, ChromaColor, surface[3] << 16);
        Set(list, ChromaMask, surface[4] << 16);
        Set(list, ChromaKey, surface[5] != 0);
        Set(list, SrcNoPad, surface[6] == 0);
        Set(list, SrcBgr, surface[7] != 0);
        Set(list, UClamp, surface[8] & 1);
        Set(list, VClamp, surface[8] >> 1 & 1);
        return VlSuccess;
    }
    case VL_SetTexturePalette:
    {
        U colors[16];
        if (BitsOf(a[4]) != 4) return fail(VlBadFormat);
        if (a[1] > 16 || a[2] > 16 - a[1] || !host.Read(a[3], colors, a[2] * 4)) return fail(VlParameterError);
        for (U i = 0; i < a[2]; ++i) add({PacketPaletteEntries, a[1] + i, Pack(colors[i], a[4] - 4)});
        return VlSuccess;
    }
    case VL_SetCurrentTexture:
        return LineBytes(a[2]) ? add({CurrentTexture, a[1], a[2], (a[3] & 0xffff) << 16 | (a[4] & 0xffff), a[5], a[6]}) : fail(VlParameterError);

    case VL_LoadBuffer:
        if (!load(a[1]) || !group->base || a[2] >= group->count || a[4] > surface[0] || a[5] > surface[1]) return fail(VlParameterError);
        return Upload(list, plane(a[2]), RowBytes(surface[2], surface[0]), Source(a[6], a[7]), a[3], RowBytes(surface[2], a[4]), a[5], surface[2], host) ? U(VlSuccess) : fail(VlParameterError);
    case VL_MemWrite: case VL_MemWriteRect:
    {
        const bool rows = function == VL_MemWriteRect;
        const U format = rows ? a[5] : a[4], row = RowBytes(format, std::min(rows ? a[7] : a[5], BoardBytes));
        Plane p;
        if (BitsOf(format) < 8) return fail(VlBadFormat);
        if (!Find(a[1], p)) return fail(VlParameterError);
        return Upload(list, a[1], rows ? a[2] : row, rows ? Source(a[3], a[4]) : Source(a[2], a[3]), rows ? a[6] : row, row, rows ? a[8] : 1, p.format, host) ? U(VlSuccess) : fail(VlParameterError);
    }
    case VL_MemFill: case VL_MemFillRect:
    {
        const bool rows = function == VL_MemFillRect;
        const U format = rows ? a[4] : a[3], row = RowBytes(format, std::min(rows ? a[5] : a[4], BoardBytes)), pixel = rows ? a[3] : a[2];
        Plane p;
        if (BitsOf(format) < 8) return fail(VlBadFormat);
        if (!Find(a[1], p)) return fail(VlParameterError);
        return add({PacketMemClearRect, a[1], rows ? a[2] : row, row, rows ? a[6] : 1, BitsOf(format) == 16 ? (pixel & 0xffff) * 0x10001u : (pixel & 255) * 0x1010101u});
    }
    case VL_FillBuffer:
    {
        if (!load(a[1]) || !group->base || a[2] >= group->count || BitsOf(group->format) < 8) return fail(VlParameterError);
        if (a[3] >= group->width || a[4] >= group->height) return VlSuccess;
        const U w = std::min(a[5], group->width - a[3]), h = std::min(a[6], group->height - a[4]);
        if (!w || !h) return VlSuccess;
        return add({PacketMemClearRect, plane(a[2]) + a[4] * group->pitch + RowBytes(group->format, a[3]), group->pitch, RowBytes(group->format, w), h,
                    BitsOf(group->format) == 16 ? (a[7] & 0xffff) * 0x10001u : (a[7] & 255) * 0x1010101u});
    }
    case VL_MemWriteSprite:
    {
        Plane p;
        const auto m = memories.find(a[4]);
        if (BitsOf(a[2]) < 8) return fail(VlBadFormat);
        if (!Find(a[1], p) || m == memories.end() || a[3] < 4 || a[3] > m->second.size) return fail(VlParameterError);
        add({1u << 16 | PacketSprite, a[1], a[2]});
        return Payload(list, a[4], 0, a[3], WordPort, host) ? U(VlSuccess) : fail(VlParameterError);
    }
    case VL_CopyBuffer:
        if (!load(a[1]) || !group->base || a[2] >= group->count || a[3] > 15 || BitsOf(group->format) < 8) return fail(VlParameterError);
        return add({PacketSurfaceCopy, plane(a[2]), Stride(group->pitch), group->format, a[3], xy(a[4], a[5]), xy(a[6], a[7]), xy(a[8], a[9])});
    case VL_BitfillNoPat: case VL_BitfillPatTransparent: case VL_BitfillPatOpaque:
    {
        if (!load(a[1]) || !group->base || a[2] >= group->count || BitsOf(group->format) < 8) return fail(VlParameterError);
        const U mode = function == VL_BitfillNoPat ? 0 : function == VL_BitfillPatTransparent ? 1 : 2, back = mode == 2, *at = a + (mode ? 6 + mode : 4);
        const U *pattern = a + 4 + back;
        if (mode && (!pattern[1] || pattern[1] > 32 || pattern[2] >= pattern[1])) return fail(VlParameterError);
        return add({PacketSurfaceFill, plane(a[2]), Stride(group->pitch), group->format, a[3] | 0xff000000u, back ? a[4] | 0xff000000u : 0,
                    mode ? pattern[0] : 0, mode ? pattern[1] : 32, mode ? pattern[2] : 0, mode, xy(at[0], at[1]), xy(at[2], at[3])});
    }
    case VL_Bitfill: return add({PacketBitfill, xy(a[1], a[2]), xy(a[3], a[4])});
    case VL_Bitblt: return add({PacketBitblt, xy(a[1], a[2]), xy(a[3], a[4]), xy(a[5], a[6])});
    case VL_BitbltMem:
    {
        const U bytes = a[5] == WordPort ? 4 : a[5] == BytePort ? 1 : a[5] == ShortPort ? 2 : 0, w = ((a[3] & 0xffff) * bytes + 3) / 4, h = a[4] & 0xffff;
        if (!bytes || !Source(a[6], a[7])) return fail(VlParameterError);
        if (!w || !h) return VlSuccess;
        add({PacketBitbltMem, xy(a[1], a[2]), xy(w, h), bytes});
        return Copy(list, Source(a[6], a[7]), w * 4, h, w * 4, WordPort, host) ? U(VlSuccess) : fail(VlParameterError);
    }
    case VL_Lookup:
    {
        const U w = a[3] & 0xffff, h = a[4] & 0xffff, row = (w + 3) & ~3u;
        if (!Source(a[5], a[6])) return fail(VlParameterError);
        if (!w || !h) return VlSuccess;
        add({PacketLookup, xy(a[1], a[2]), xy(w, h)});
        return Copy(list, Source(a[5], a[6]), row, h, row, WordPort, host) ? U(VlSuccess) : fail(VlParameterError);
    }
    case VL_Warp: case VL_CompositeRect:
    {
        const bool warp = function == VL_Warp;
        const U *at = a + (warp ? 1 : 2), w = at[2] & 0xffff, h = at[3] & 0xffff, data = Source(warp ? a[7] : a[10], 0);
        if (!warp && (a[1] & 0xffff) != Argb8888) return fail(VlBadFormat);
        if (!data || w > 4096 || h > 4096) return fail(VlParameterError);
        if (!w || !h) return VlSuccess;
        if (warp) add({PacketWarp, xy(at[0], at[1]), xy(w, h), at[4], at[5]});
        else add({Argb8888 << 16 | PacketComposite, xy(at[0], at[1]), xy(w, h), at[4], at[5], at[6], at[7]});
        return Copy(list, data, w * (warp ? 8 : 4) * h, 1, 0, WordPort, host) ? U(VlSuccess) : fail(VlParameterError);
    }
    case VL_Particles: case VL_QSpan:
    {
        const bool spans = function == VL_QSpan;
        if (!memories.count(a[2]) || a[1] > MostTriangles) return fail(VlParameterError);
        if (!a[1]) return VlSuccess;
        add({U(spans ? PacketQSpan : PacketParticles)});
        if (!spans) add({a[1]});
        if (!Payload(list, a[2], 0, spans ? 16 + a[1] * 24 : a[1] * 16, WordPort, host)) return fail(VlParameterError);
        return spans ? add({QSpanEnd}) : U(VlSuccess);
    }
    case VL_SetPalette:
    {
        const U first = a[1] & 0xffff, count = a[2] & 0xffff;
        if (first + count > 256 || !a[3]) return fail(VlParameterError);
        if (!count) return VlSuccess;
        add({PacketPalette, xy(first, count)});
        return Copy(list, a[3], count * 4, 1, 0, WordPort, host) ? U(VlSuccess) : fail(VlParameterError);
    }

    case VL_Dot: return fail(Vertices(list, PacketDot, a[1], a + 2, 1, 1, host));
    case VL_Line: return fail(Vertices(list, PacketLine, a[1], a + 2, 2, 1, host));
    case VL_AALine: return fail(Vertices(list, PacketAALine, a[1], a + 2, 2, 1, host));
    case VL_AAEdge: return fail(Vertices(list, PacketAAEdge, a[1], a + 2, 2, 1, host));
    case VL_Polyline: return fail(Vertices(list, PacketPolyline, a[1], a + 3, 1, a[2] ? a[2] + 1 : 0, host));
    case VL_Triangle: return fail(Vertices(list, PacketTriangle, a[1], a + 2, 3, 1, host));
    case VL_Tristrip: return fail(Vertices(list, PacketTristrip, a[1], a + 3, 1, a[2] ? a[2] + 2 : 0, host));
    case VL_Trifan: return fail(Vertices(list, PacketTrifan, a[1], a + 3, 1, a[2] < 3 ? 0 : a[2], host));
    case VL_TriangleNormQ:
    {
        if (const U error = Vertices(list, PacketTriangle, a[1], a + 2, 3, 1, host); error != VlSuccess) return fail(error);
        if (!(Layouts[a[1]] & HasQ)) return VlSuccess;
        const U size = VertexWords(a[1]);
        U *last = &Words(list).back(), q[3] = {last[-int(size * 2)], last[-int(size)], last[0]};
        NormalizeQ(q);
        last[-int(size * 2)] = q[0], last[-int(size)] = q[1], last[0] = q[2];
        return VlSuccess;
    }
    case VL_TriangleFill: return add({PacketTriangleFill, a[1], a[2], a[3], a[4], a[5], a[6]});
    case VL_Affine: return add({PacketAffine, a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10]});
    case VL_Span: return fail(Vertices(list, PacketSpan, a[1], a + 2, 2, 1, host));
    case VL_IntLine:
        return a[1] > 1 ? fail(VlParameterError) : add({a[1] << 16 | PacketIntLine, xy(a[2], a[3]), xy(a[4], a[5])});
    case VL_IntPolyline:
        if (a[1] > 1 || !a[2] || a[2] > MostTriangles || !a[3]) return fail(VlParameterError);
        add({a[1] << 16 | PacketIntPolyline, a[2]});
        return Copy(list, a[3], (a[2] + 1) * 4, 1, 0, WordPort, host) ? U(VlSuccess) : fail(VlParameterError);
    case VL_Rectangle: case VL_Square:
    {
        const bool square = function == VL_Square;
        const U size = VertexWords(a[1]), vertex = a[square ? 3 : 4];
        U words[11];
        if (!size || int(a[2]) <= 0 || (!square && int(a[3]) <= 0) || !vertex || !host.Read(vertex, words, size * 4)) return fail(VlParameterError);
        add({a[1] << 16 | (square ? PacketSquare : PacketRectangle), a[2]});
        if (!square) add({a[3]});
        Words(list).insert(Words(list).end(), words, words + size);
        return VlSuccess;
    }
    default: return fail(VlParameterError);
    }
}
} // namespace RRedline
