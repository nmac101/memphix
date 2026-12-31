// SPDX-License-Identifier: GPL-2.0-or-later
// RRedline, the Windows interface of Rendition's Verite cards, on
// Gpu::Backend. See docs/RREDLINE.md. The names, numbers and packet formats
// are those of OpenRRedline (LICENSES/OpenRRedline-LICENSE.txt). It knows
// neither the CPU nor the guest address space; those are Card::Host's.
#pragma once
#include "card_host.h"
#include <array>
#include <map>
#include <vector>

namespace RRedline
{
// The exports of REDLINE.DLL and VERITE.DLL in the order of their ordinals,
// from 1, with their stack words and the routine number of their errors.
#define REDLINE_EXPORTS(X) \
    X(VL_AAEdge, 4, 318) X(VL_AALine, 4, 317) X(VL_Affine, 11, 327) X(VL_Bitblt, 7, 330) X(VL_BitbltMem, 8, 334) \
    X(VL_Bitfill, 5, 333) X(VL_BitfillNoPat, 8, 241) X(VL_BitfillPatOpaque, 12, 243) \
    X(VL_BitfillPatTransparent, 11, 242) X(VL_CloseVerite, 1, 201) X(VL_CompositeRect, 11, 331) \
    X(VL_ContextInit, 1, 244) X(VL_CopyBuffer, 10, 240) X(VL_CreateSurface, 7, 351) X(VL_DestroySurface, 2, 352) \
    X(VL_Dot, 3, 312) X(VL_FillBuffer, 8, 229) X(VL_FrameMarker, 2, 344) X(VL_GetErrorHandler, 0, 350) \
    X(VL_GetErrorText, 3, 347) X(VL_GetExtensionFunction, 1, 0) X(VL_GetExtensions, 1, 349) \
    X(VL_GetFunctionName, 3, 346) X(VL_GetLastError, 3, 348) X(VL_InstallDstBuffer, 2, 235) \
    X(VL_InstallTextureMap, 2, 236) X(VL_InstallTextureMapBasic, 2, 237) X(VL_InstallZBuffer, 2, 238) \
    X(VL_IntLine, 6, 315) X(VL_IntPolyline, 4, 316) X(VL_Line, 4, 313) X(VL_LoadBuffer, 8, 230) X(VL_Lookup, 7, 336) \
    X(VL_MemFill, 5, 208) X(VL_MemFillRect, 7, 209) X(VL_MemWrite, 6, 204) X(VL_MemWriteRect, 9, 206) \
    X(VL_MemWriteSprite, 5, 338) X(VL_OpenVerite, 2, 200) X(VL_Particles, 3, 340) X(VL_PointSurface, 8, 360) \
    X(VL_Polyline, 4, 314) X(VL_QNormalize, 3, 311) X(VL_QOffset, 1, 310) X(VL_QSpan, 3, 342) X(VL_Rectangle, 5, 321) \
    X(VL_RegisterErrorHandler, 1, 345) X(VL_RestoreSurface, 2, 361) X(VL_SetA, 2, 305) X(VL_SetALUMode, 2, 266) \
    X(VL_SetAlphaThreshold, 2, 278) X(VL_SetB, 2, 304) X(VL_SetBGColorABGR, 2, 292) X(VL_SetBGColorARGB, 2, 293) \
    X(VL_SetBlendDstFunc, 2, 268) X(VL_SetBlendEnable, 2, 272) X(VL_SetBlendSrcFunc, 2, 267) \
    X(VL_SetChromaColor, 3, 298) X(VL_SetChromaKey, 2, 251) X(VL_SetChromaMask, 3, 299) \
    X(VL_SetCurrentTexture, 7, 300) X(VL_SetDisplayBase, 2, 210) X(VL_SetDitherEnable, 2, 273) \
    X(VL_SetDitherOffset, 2, 289) X(VL_SetDstBGR, 2, 276) X(VL_SetDstBase, 2, 265) X(VL_SetDstColorABGR, 2, 296) \
    X(VL_SetDstColorARGB, 2, 297) X(VL_SetDstFmt, 2, 279) X(VL_SetDstRdDisable, 2, 275) X(VL_SetDstStride, 2, 263) \
    X(VL_SetF, 2, 306) X(VL_SetFGColorABGR, 2, 290) X(VL_SetFGColorARGB, 2, 291) X(VL_SetFogColorBGR, 2, 294) \
    X(VL_SetFogColorRGB, 2, 295) X(VL_SetFogEnable, 2, 274) X(VL_SetG, 2, 303) X(VL_SetPMask, 2, 280) \
    X(VL_SetPalette, 4, 212) X(VL_SetPat, 2, 281) X(VL_SetPatEnable, 2, 283) X(VL_SetPatLength, 2, 282) \
    X(VL_SetPatOffset, 2, 285) X(VL_SetPatOpaque, 2, 284) X(VL_SetR, 2, 302) X(VL_SetSOffset, 2, 260) \
    X(VL_SetScissorX, 2, 286) X(VL_SetScissorY, 2, 287) X(VL_SetSrcBGR, 2, 253) X(VL_SetSrcBase, 2, 245) \
    X(VL_SetSrcColorNoPad, 2, 249) X(VL_SetSrcFilter, 2, 248) X(VL_SetSrcFmt, 2, 246) X(VL_SetSrcFunc, 2, 247) \
    X(VL_SetSrcStride, 2, 262) X(VL_SetStereoDisplayBase, 3, 211) X(VL_SetSurfaceBGR, 2, 357) \
    X(VL_SetSurfaceChromaColor, 2, 354) X(VL_SetSurfaceChromaKey, 2, 353) X(VL_SetSurfaceChromaMask, 2, 355) \
    X(VL_SetSurfaceClamp, 3, 358) X(VL_SetSurfaceColorPad, 2, 356) X(VL_SetSurfaceTexturePalette, 4, 359) \
    X(VL_SetSwapUV, 2, 250) X(VL_SetTOffset, 2, 261) X(VL_SetTexturePalette, 5, 226) X(VL_SetTranspReject, 2, 277) \
    X(VL_SetU, 2, 307) X(VL_SetUClamp, 2, 254) X(VL_SetUMask, 2, 256) X(VL_SetUMultiplier, 2, 258) X(VL_SetV, 2, 308) \
    X(VL_SetVClamp, 2, 255) X(VL_SetVMask, 2, 257) X(VL_SetVMultiplier, 2, 259) X(VL_SetYUV2RGB, 2, 271) \
    X(VL_SetZ, 2, 301) X(VL_SetZBase, 2, 288) X(VL_SetZBufMode, 2, 269) X(VL_SetZBufWrMode, 2, 270) \
    X(VL_SetZScissorEnable, 2, 252) X(VL_SetZStride, 2, 264) X(VL_Span, 4, 319) X(VL_Square, 4, 320) \
    X(VL_SwapDisplaySurface, 2, 227) X(VL_Triangle, 5, 322) X(VL_TriangleFill, 7, 326) X(VL_TriangleNormQ, 5, 323) \
    X(VL_Trifan, 4, 325) X(VL_Tristrip, 4, 324) X(VL_VertexSize, 1, 309) X(VL_WaitForDisplaySwitch, 1, 213) \
    X(VL_Warp, 8, 328)
#define VERITE_EXPORTS(X) \
    X(V_AddToCmdList, 2, 108) X(V_AddToDMAList, 5, 109) X(V_AllocLockedMem, 2, 119) X(V_AllocMemoryObject, 3, 117) \
    X(V_BltDisplayBuffer, 7, 145) X(V_CreateBufferGroup, 8, 134) X(V_CreateCmdBuffer, 3, 100) \
    X(V_CreateVerite, 4, 111) X(V_DestroyBufferGroup, 2, 149) X(V_DestroyCmdBuffer, 1, 104) \
    X(V_DestroyVerite, 1, 115) X(V_EnumVeriteBoards, 3, 110) X(V_FreeLockedMem, 2, 120) X(V_FreeMemoryObject, 2, 118) \
    X(V_GetBoardAddress, 3, 0) X(V_GetBufferAddress, 2, 157) X(V_GetBufferDC, 3, 159) X(V_GetBufferLinebytes, 2, 155) \
    X(V_GetBufferMask, 1, 0) X(V_GetBufferStride, 2, 156) X(V_GetCmdBufferCallBack, 1, 107) \
    X(V_GetCmdBufferFreeSpace, 3, 0) X(V_GetCmdBufferHandle, 1, 153) X(V_GetDisplayType, 1, 152) \
    X(V_GetErrorHandler, 0, 133) X(V_GetErrorText, 3, 129) X(V_GetFunctionName, 3, 128) X(V_GetLastError, 3, 130) \
    X(V_GetMemoryObjectAddress, 1, 0) X(V_GetMemoryObjectSize, 1, 0) X(V_GetMemoryObjectStatus, 1, 0) \
    X(V_GetNumBuffers, 1, 0) X(V_GetUseDMA, 1, 154) X(V_GetUserPrivate, 1, 125) X(V_IsBufferLost, 3, 135) \
    X(V_IssueCmdBuffer, 2, 101) X(V_IssueCmdBufferAsync, 2, 102) X(V_Linebytes, 2, 123) X(V_LockBuffer, 3, 146) \
    X(V_LockPages, 2, 121) X(V_PointBufferGroup, 9, 137) X(V_QueryCmdBuffer, 2, 103) X(V_ReadBuffer, 9, 163) \
    X(V_RegisterErrorHandler, 1, 127) X(V_RegisterSyncCmd, 2, 0) X(V_ReleaseBufferDC, 3, 160) \
    X(V_ResetCmdBuffer, 1, 105) X(V_RestoreBuffer, 3, 161) X(V_SetCmdBufferCallBack, 2, 106) \
    X(V_SetDisplayLinebytes, 2, 162) X(V_SetDisplayMode, 5, 150) X(V_SetDisplayType, 2, 151) \
    X(V_SetMemoryObject, 3, 0) X(V_SetUserPrivate, 2, 126) X(V_Stride, 2, 124) X(V_SwapBuffers, 3, 158) \
    X(V_UnlockBuffer, 3, 147) X(V_UnlockPages, 2, 122)
// What VL_GetExtensionFunction hands out besides.
#define REDLINE_EXTENSIONS(X) X(V_GetAvailableVidMem, 3, 0) X(V_GetLargestBuffer, 4, 0) X(V_EnumDisplayModes, 4, 0)
enum Function : unsigned
{
#define REDLINE_NAME(name, words, routine) name,
    REDLINE_EXPORTS(REDLINE_NAME) FirstOfVerite, BeforeVerite = FirstOfVerite - 1,
    VERITE_EXPORTS(REDLINE_NAME) FirstExtension, BeforeExtensions = FirstExtension - 1,
    REDLINE_EXTENSIONS(REDLINE_NAME)
#undef REDLINE_NAME
    FunctionCount
};
struct FunctionInfo { const char *name; unsigned words, routine; };
extern const FunctionInfo Functions[FunctionCount];
// Whether a call neither waits, nor changes the display, nor calls the program.
bool Fast(unsigned function);

class Context
{
  public:
    Context(Gpu::Backend &gpu, unsigned owner) : gpu(gpu), owner(owner) {}
    unsigned Call(unsigned function, const unsigned *args, Card::Host &host);
    void Close(Card::Host &host);
    // The three extensions as the program calls them; the caller fills them in.
    unsigned extensions[3] = {};

  private:
    static constexpr unsigned BoardBytes = 8u << 20, FirstAddress = 0x40000, PageBits = 12, Registers = 92;
    // Words of a list: the program's own array, or a copy.
    struct Segment { std::vector<unsigned> copy; unsigned at = 0, count = 0, port = 0; bool guest = false; };
    struct List
    {
        unsigned words = 0, capacity = 0, used = 0, dma_capacity = 0, dma_used = 0, callback = 0;
        size_t copied = 0;
        std::vector<Segment> segments;
    };
    struct Group { unsigned surface, base, width, height, format, count, mask, pitch, slot[4]; bool owned; };
    struct Memory { unsigned address, size; bool owned, locked; };
    struct Plane { unsigned address = 0, width = 0, height = 0, pitch = 0, format = 0, offset = 0; };
    struct Texture { Gpu::Surface surface; std::vector<unsigned> pixels; unsigned stamp = 0; };
    struct Vertex { double x = 0, y = 0, z = 0, r = 0, g = 0, b = 0, a = 0, f = 0, u = 0, v = 0, q = 1; };
    struct Problem { unsigned handler = 0, routine = 0, error = 0; bool waits = false; };
    struct Reader;
    enum Kind { Shape, Fill, Picture, Raw };   // Raw: pixels written as they are

    // The board and what the program made on it.
    unsigned Report(unsigned function, unsigned error);
    bool Open(Card::Host &host);
    unsigned CreateGroup(unsigned mask, unsigned count, unsigned format, unsigned width, unsigned height, unsigned address,
                         bool place, unsigned &group, Card::Host &host);
    void DestroyGroup(unsigned group, Card::Host &host);
    unsigned Gap(unsigned bytes, unsigned &base, unsigned &available) const;
    bool Find(unsigned address, Plane &plane) const;
    unsigned Verite(unsigned function, const unsigned *a, Card::Host &host);
    unsigned Redline(unsigned function, const unsigned *a, Card::Host &host);
    unsigned Text(unsigned code, unsigned address, unsigned capacity, bool routine, bool redline, Card::Host &host);
    unsigned Blit(const unsigned *a, Card::Host &host);

    // Recording.
    std::vector<unsigned> &Words(List &list);
    void Set(List &list, unsigned header, unsigned value);
    bool Copy(List &list, unsigned address, unsigned row, unsigned rows, unsigned pitch, unsigned port, Card::Host &host);
    unsigned Setter(unsigned function, const unsigned *a, List &list);
    unsigned Source(unsigned memory, unsigned address) const;   // of data; 0 without any
    unsigned Vertices(List &list, unsigned header, unsigned type, const unsigned *addresses, unsigned count, unsigned each, Card::Host &host);
    bool Payload(List &list, unsigned memory, unsigned address, unsigned bytes, unsigned port, Card::Host &host);
    bool Upload(List &list, unsigned address, unsigned target_pitch, unsigned data, unsigned pitch, unsigned row,
                unsigned rows, unsigned format, Card::Host &host);

    // Running.
    unsigned Run(List &list, bool partly, Card::Host &host);
    unsigned Packet(unsigned header, Reader &in, Card::Host &host);
    bool WriteMemory(unsigned address, unsigned pitch, unsigned row, unsigned rows, const unsigned *data, unsigned pattern);
    bool Clear(unsigned address, unsigned pitch, unsigned row, unsigned rows, unsigned pattern);
    bool Show(unsigned address, Card::Host &host);
    void Reset();
    void Touch(unsigned address, unsigned bytes) { for (unsigned p = address >> PageBits; p <= (address + bytes - 1) >> PageBits; ++p) stamps[p] = clock + 1; ++clock; }
    void Sync(unsigned address, unsigned bytes, bool write, unsigned except = 0);

    // Drawing.
    bool Decode(unsigned type, const unsigned *words, Vertex &vertex) const;
    bool Prepare(Kind kind, const Gpu::Surface *picture = nullptr);
    bool Begin();
    void End();
    void Flush();
    bool Triangle(const Vertex &a, const Vertex &b, const Vertex &c);
    bool Quad(const Vertex *corners);   // clockwise
    bool Line(const Vertex &a, const Vertex &b, bool last);
    bool Rectangle(Vertex centre, double width, double height);
    bool Pictured(const Gpu::Surface &picture, double x, double y, double w, double h, double sx, double sy, Kind kind = Picture);
    bool Raster(bool blit, unsigned x, unsigned y, unsigned w, unsigned h, unsigned sx, unsigned sy);
    bool RasterBytes(bool blit, const Plane &to, const Plane &from, unsigned x, unsigned y, unsigned w, unsigned h, unsigned sx, unsigned sy);
    bool Target(Plane &plane) const;
    bool SourcePlane(Plane &plane, bool whole) const;
    const Gpu::Surface *Bind(const Plane &plane);
    Gpu::Surface View(const Plane &plane, bool bgr) const;
    unsigned Texel(unsigned native, unsigned format) const;

    Gpu::Backend &gpu;
    unsigned owner, handle = 0, window = 0, board = 0, next = 0x52520000, user_private = 0, extension_text = 0;
    unsigned char *memory = nullptr;
    unsigned display_type = 1, display_width = 0, display_height = 0, display_bits = 0, display_pitch = 0, monitor = 0;   // the address on the screen
    bool screen = false, switching = false;
    Problem verite, redline;
    std::map<unsigned, List> lists;
    std::map<unsigned, Group> groups;
    std::map<unsigned, unsigned> placed;   // the groups by the address of their memory
    std::map<unsigned, Memory> memories;
    std::map<unsigned, unsigned> locked;   // the buffers the program writes: address and bytes
    unsigned sync_command = 8, stamps[(BoardBytes >> PageBits) + 1] = {}, clock = 0;

    unsigned regs[Registers] = {};
    unsigned short palette[16] = {};
    unsigned display_colors[256] = {};
    std::map<unsigned, Gpu::Surface> targets;   // what the GPU has drawn into, by address
    std::map<std::array<unsigned, 10>, Texture> textures;
    unsigned next_texture = 0x40000000;
    std::vector<unsigned> shown;
    Gpu::Surface target, depth, picture;
    std::vector<unsigned> picture_pixels, packet, sprite_words;
    bool batch = false, dirty = true;
    Gpu::State state;
    // From texture coordinates to texels (scale and offset of u, then of v), and from those to the whole texture.
    double texel[4] = {}, whole[2] = {}, half = 0;
    std::vector<float> vertices;
};
} // namespace RRedline
