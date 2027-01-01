/* SPDX-License-Identifier: GPL-2.0-or-later
 * A program for the ATI 3D C Interface: draws small known pictures into the
 * back buffer of a DirectDraw flip chain through ATI3DCIF.DLL and writes the
 * pixels it reads back through Lock to C:\ATI.TXT, one "name value" a line
 * (tools/test_ati3dcif_host.py). */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>

int _fltused;
void *memset(void *to, int value, size_t count)
{
    volatile BYTE *out = to;
    while (count--) *out++ = (BYTE)value;
    return to;
}
void *memcpy(void *to, const void *from, size_t count)
{
    volatile BYTE *out = to;
    const BYTE *in = from;
    while (count--) *out++ = *in++;
    return to;
}

typedef struct { float x, y, z, s, t, w, r, g, b, a; } Vertex;
typedef struct { float x, y, z, w; DWORD diffuse, specular; float s, t, cw, cs, ct; } TlVertex;
typedef struct
{
    DWORD size, mipmap;
    void *levels[11];
    DWORD width, height, format, key, palette, clamp_s, clamp_t, blend_alpha, tiling;
} Map;
typedef DWORD(WINAPI *Call0)(void);
typedef DWORD(WINAPI *Call1)(DWORD);
typedef DWORD(WINAPI *Call2)(const void *, DWORD *);
typedef DWORD(WINAPI *CallPrim)(const void *, DWORD);
typedef DWORD(WINAPI *CallMesh)(const void *, const DWORD *, DWORD);
typedef DWORD(WINAPI *CallState)(DWORD, DWORD, const void *);
typedef DWORD(WINAPI *CallPalette)(DWORD, const void *, DWORD *);
typedef DWORD(WINAPI *CallAnimate)(DWORD, DWORD, DWORD, const void *);

enum
{
    FogColor = 0, VertexType, Primitive, Solid, Shade, TextureOn, Select, Light, Filter = 9, TexelOp, Source, Destination,
    DrawPointer, DrawPitch, DrawFormat, Viewport, Fog, Dither, ZCompare, ZMode, ZPointer, ZPitch, Scissor, CompositeOn,
    CompositeSelect, CompositeFunction, CompositeFactor, SpecularOn = 35
};

static char report[8192];
static DWORD used, context;
static CallState set_state;
static CallPrim list, strip;
static WORD *pixels;
static DWORD pitch;

static void number(const char *name, DWORD value) { used += wsprintfA(report + used, "%s %lu\r\n", name, value); }
static void hex(const char *name, DWORD value) { used += wsprintfA(report + used, "%s %04lx\r\n", name, value); }
static void done(DWORD code)
{
    DWORD written;
    HANDLE file = CreateFileA("C:\\ATI.TXT", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(file, report, used, &written, NULL);
    CloseHandle(file);
    ExitProcess(code);
}
static void need(BOOL good, const char *what)
{
    if (good) return;
    used += wsprintfA(report + used, "failed %s\r\n", what);
    done(1);
}
static void state(DWORD id, DWORD value) { if (set_state(context, id, &value)) number("refused", id); }
static void point(Vertex *v, float x, float y, float z, float s, float t, DWORD argb)
{
    Vertex now = {x, y, z, s, t, 1, (float)(argb >> 16 & 255), (float)(argb >> 8 & 255), (float)(argb & 255), (float)(argb >> 24)};
    *v = now;
}
/* A square of 16 pixels in column x and row y of a grid of 20, as four strip vertices. */
static void square(int x, int y, float z, DWORD argb)
{
    Vertex v[4];
    for (int i = 0; i < 4; ++i)
        point(v + i, (float)(x * 20 + (i & 1) * 16), (float)(y * 20 + (i >> 1) * 16), z, (float)(i & 1), (float)(i >> 1), argb);
    const DWORD error = strip(v, 4);
    if (error) number("strip", error);
}
static DWORD at(int x, int y) { return pixels[y * pitch + x] & 0x7fff; }
static DWORD cell(int x, int y) { return at(x * 20 + 6, y * 20 + 6); }

void mainCRTStartup(void)
{
    WNDCLASSA c = {0};
    IDirectDraw *dd = NULL;
    IDirectDrawSurface *front = NULL, *back = NULL, *depth = NULL, *memory = NULL;
    DDSURFACEDESC d = {0};
    DDSCAPS caps = {DDSCAPS_BACKBUFFER};
    DDBLTFX fx = {0};
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "Ati3dcif";
    RegisterClassA(&c);
    HWND w = CreateWindowExA(0, c.lpszClassName, "ATI3DCIF", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, NULL, NULL, NULL, NULL);
    need(w && !DirectDrawCreate(NULL, &dd, NULL), "DirectDraw");
    need(!IDirectDraw_SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN), "level");
    need(!IDirectDraw_SetDisplayMode(dd, 640, 480, 16), "mode");
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    d.dwBackBufferCount = 1;
    need(!IDirectDraw_CreateSurface(dd, &d, &front, NULL) && !IDirectDrawSurface_GetAttachedSurface(front, &caps, &back), "chain");
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_ZBUFFERBITDEPTH;
    d.dwWidth = 640, d.dwHeight = 480, d.dwZBufferBitDepth = 16;
    d.ddsCaps.dwCaps = DDSCAPS_ZBUFFER | DDSCAPS_VIDEOMEMORY;
    need(!IDirectDraw_CreateSurface(dd, &d, &depth, NULL), "depth");
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    d.dwHeight = 64;
    d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;
    need(!IDirectDraw_CreateSurface(dd, &d, &memory, NULL), "memory");
    fx.dwSize = sizeof fx;
    fx.dwFillColor = 0;
    need(!IDirectDrawSurface_Blt(back, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx), "clear");
    fx.dwFillDepth = 0x8000;
    need(!IDirectDrawSurface_Blt(depth, NULL, NULL, NULL, DDBLT_DEPTHFILL | DDBLT_WAIT, &fx), "clear Z");

    HMODULE driver = LoadLibraryA("ATI3DCIF.DLL");
    need(driver != NULL, "driver");
#define CIF(name, bytes) GetProcAddress(driver, "_ATI3DCIF_" name "@" bytes)
    const Call0 init = (Call0)CIF("Init", "0"), term = (Call0)CIF("Term", "0"), create = (Call0)CIF("ContextCreate", "0"),
                end = (Call0)CIF("RenderEnd", "0");
    const Call1 info = (Call1)CIF("GetInfo", "4"), destroy = (Call1)CIF("ContextDestroy", "4"), begin = (Call1)CIF("RenderBegin", "4"),
                forget = (Call1)CIF("TextureUnreg", "4"), forget_palette = (Call1)CIF("TexturePaletteDestroy", "4");
    const Call2 texture = (Call2)CIF("TextureReg", "8");
    const CallPalette palette = (CallPalette)CIF("TexturePaletteCreate", "12");
    const CallAnimate animate = (CallAnimate)CIF("TexturePaletteAnimate", "16");
    const CallMesh mesh = (CallMesh)CIF("RenderPrimMesh", "12");
    set_state = (CallState)CIF("ContextSetState", "12");
    list = (CallPrim)CIF("RenderPrimList", "8");
    strip = (CallPrim)CIF("RenderPrimStrip", "8");
    need(init && term && create && end && info && destroy && begin && forget && forget_palette && texture && palette && animate && mesh &&
         set_state && list && strip, "exports");
    FARPROC *variable = (FARPROC *)GetProcAddress(driver, "ATI3DCIF_ContextSetState_lib");
    number("variable", variable && *variable == (FARPROC)set_state);
    number("samepath", LoadLibraryA("C:\\GAME\\ATI3DCIF.DLL") == driver);
    number("early", create());
    number("init", init());
    DWORD answer[12] = {48};
    number("info", info((DWORD)answer));
    number("pro", answer[5] >= 0x401);
    answer[0] = 20;
    number("infosize", info((DWORD)answer));
    context = create();
    number("context", context != 0 && create() == 0);
    number("outside", strip(report, 3));

    need(!IDirectDrawSurface_Lock(memory, NULL, &d, DDLOCK_WAIT, NULL), "lock memory");
    WORD *vram = d.lpSurface;
    IDirectDrawSurface_Unlock(memory, NULL);
    need(!IDirectDrawSurface_Lock(depth, NULL, &d, DDLOCK_WAIT, NULL), "lock Z");
    void *z = d.lpSurface;
    const DWORD z_pitch = d.lPitch / 2;
    IDirectDrawSurface_Unlock(depth, NULL);
    need(!IDirectDrawSurface_Lock(back, NULL, &d, DDLOCK_WAIT, NULL), "lock back");
    pixels = d.lpSurface;
    pitch = d.lPitch / 2;
    pixels[300 * pitch + 300] = 0x1234;   /* what the program draws itself stays */
    IDirectDrawSurface_Unlock(back, NULL);

    /* Texture 0: 8x8 of 1555, its left half opaque red, its right half green with alpha 0. Then an
     * 8x8 mipmap of 565, blue with yellow levels; 4x4 of 4444, white with alpha 8; CI8; VQ. */
    DWORD handle[5], palettes[2];
    static DWORD entries[256];
    Map map = {sizeof map, 0, {vram}, 3, 3, 3, 0x0000ff00};
    for (int i = 0; i < 64; ++i) vram[i] = i & 4 ? 0x03e0 : 0xfc00;
    need(!texture(&map, handle), "1555");
    map.format = 4, map.mipmap = 1, map.size = 68;
    WORD *next = vram + 64;
    for (int level = 0, size = 8; size; ++level, size /= 2)
    {
        map.levels[level] = next;
        for (int i = 0; i < size * size; ++i) *next++ = level ? 0xffe0 : 0x001f;
    }
    need(!texture(&map, handle + 1), "565");
    map.size = sizeof map, map.mipmap = 0, map.width = map.height = 2, map.format = 15, map.levels[0] = next;
    for (int i = 0; i < 16; ++i) *next++ = 0x8fff;
    need(!texture(&map, handle + 2), "4444");
    entries[7] = 0x400000ff;   /* red, to load */
    need(!palette(3, entries, palettes), "palette");
    map.format = 2, map.palette = palettes[0], map.levels[0] = next;
    for (int i = 0; i < 8; ++i) *next++ = 0x0707;
    need(!texture(&map, handle + 3), "CI8");
    static WORD codes[256][4];
    codes[9][0] = 0xf800, codes[9][1] = 0x07e0, codes[9][2] = 0x001f, codes[9][3] = 0xffff;
    need(!palette(4, codes, palettes + 1), "codes");
    map.format = 20, map.palette = palettes[1], map.levels[0] = next;
    next[0] = next[1] = 0x0909;
    need(!texture(&map, handle + 4), "VQ");
    map.tiling = 1;
    number("tiled", texture(&map, answer));

    state(DrawPointer, (DWORD)pixels);
    state(DrawPitch, pitch);
    state(DrawFormat, 3);
    state(ZPointer, (DWORD)z);
    state(ZPitch, z_pitch);
    state(Dither, 0);
    number("begin", begin(context));

    square(0, 0, 0, 0xffff0000);                       /* smooth, one colour */
    state(Shade, 1); state(Solid, 0xff00ff00);
    square(1, 0, 0, 0xffff0000);                       /* solid green */
    state(Shade, 2);
    Vertex v[8];
    const Vertex *pointers[8];
    for (int i = 0; i < 8; ++i) pointers[i] = v + i;
    point(v, 40, 0, 0, 0, 0, 0xffff0000); point(v + 1, 56, 0, 0, 0, 0, 0xffff0000);
    point(v + 2, 56, 16, 0, 0, 0, 0xffff0000); point(v + 3, 40, 16, 0, 0, 0, 0xff0000ff);
    state(Primitive, 2);
    number("quads", list(pointers, 4));                /* flat: the last vertex, blue */
    state(Primitive, 1); state(Shade, 3);
    point(v + 1, 76, 0, 0, 0, 0, 0xff0000ff); point(v + 2, 76, 16, 0, 0, 0, 0xff0000ff);
    point(v, 60, 0, 0, 0, 0, 0xff000000); point(v + 3, 60, 16, 0, 0, 0, 0xff000000);
    static const DWORD order[6] = {0, 1, 2, 0, 2, 3};
    number("mesh", mesh(pointers, order, 6));          /* from black to blue */

    state(TextureOn, 1); state(Select, handle[0]);
    state(Filter, 0);
    square(0, 1, 0, 0xff808080);                       /* the texel alone */
    state(Light, 1);
    square(1, 1, 0, 0xff808080);                       /* half of it */
    state(TexelOp, 1);
    square(2, 1, 0, 0xffffffff);                       /* green is the key */
    state(TexelOp, 3);
    square(3, 1, 0, 0xffffffff);                       /* and has alpha 0 */
    state(TexelOp, 2); state(Source, 4); state(Destination, 5);
    state(Select, handle[2]);
    square(4, 1, 0, 0xffffffff);                       /* white by 8/15 over black */
    state(TexelOp, 0); state(Light, 2); state(Source, 1); state(Destination, 0);
    square(5, 1, 0, 0xffff0000);                       /* decal: white by 8/15 over red */
    state(Light, 0); state(Select, handle[1]); state(Filter, 3);
    square(6, 1, 0, 0xffffffff);                       /* two pixels a texel: level 0 */
    point(v, 140, 20, 0, 0, 0, ~0u); point(v + 1, 144, 20, 0, 4, 0, ~0u); point(v + 2, 140, 24, 0, 0, 4, ~0u);
    number("list", list(pointers, 3));                 /* eight texels a pixel: the last level */
    state(Filter, 0); state(Select, handle[3]);
    square(8, 1, 0, 0xffffffff);                       /* red from the palette */
    entries[7] = 0x40ff0000;
    number("animate", animate(palettes[0], 7, 1, entries + 7));
    square(9, 1, 0, 0xffffffff);                       /* now blue */
    state(Select, handle[4]);
    square(10, 1, 0, 0xffffffff);                      /* the codebook: red, green, blue, white */
    state(Select, handle[1]); state(CompositeOn, 1); state(CompositeSelect, handle[2]); state(CompositeFactor, 4);
    square(11, 1, 0, 0xffffffff);                      /* blue and a quarter of white */
    state(CompositeFunction, 1);
    square(12, 1, 0, 0xffffffff);                      /* blue times white */
    state(CompositeOn, 0); state(TextureOn, 0);

    state(Source, 4); state(Destination, 5);
    square(0, 2, 0, 0x80ffffff);                       /* half white over black */
    state(Source, 1); state(Destination, 0);
    state(Fog, 1); state(FogColor, 0x00ff0000);        /* blue */
    square(1, 2, 0, 0x40ff0000);                       /* a quarter of red, the rest fog */
    state(Fog, 0);
    state(ZMode, 2); state(ZCompare, 1);
    square(2, 2, 20000, 0xffff0000);
    square(2, 2, 30000, 0xff00ff00);                   /* behind it */
    square(3, 2, 40000, 0xff00ff00);                   /* behind the Z the program cleared */
    state(ZMode, 0);
    /* C3D_RECT: top, left, bottom, right */
    const DWORD viewport[4] = {40, 80, 49, 89}, whole[4] = {0, 0, 479, 639}, inside[4] = {40, 104, 59, 639};
    set_state(context, Viewport, viewport);
    square(0, 0, 0, 0xffffffff);                       /* at 80, 40, cut at 90, 50 */
    set_state(context, Viewport, whole);
    set_state(context, Scissor, inside);
    square(5, 2, 0, 0xffffffff);                       /* from 104 on */
    set_state(context, Scissor, whole);
    state(Primitive, 0);
    point(v, 120, 45, 0, 0, 0, ~0u); point(v + 1, 136, 45, 0, 0, 0, ~0u);
    number("line", strip(v, 2));
    state(Primitive, 4);
    point(v, 145, 45, 0, 0, 0, ~0u);
    number("point", strip(v, 1));
    state(Primitive, 3);
    number("rectangle", strip(v, 2));
    state(Primitive, 1); state(VertexType, 4); state(SpecularOn, 1);
    TlVertex tl[3] = {{160, 40, 0, 1, 0xffff0000, 0x0000ff00}, {176, 40, 0, 1, 0xffff0000, 0x0000ff00}, {160, 56, 0, 1, 0xffff0000, 0x0000ff00}};
    number("tlvertex", strip(tl, 3));                  /* red and a highlight of green */
    const DWORD bad = 9;
    number("badvalue", set_state(context, Primitive, &bad));
    number("badstate", set_state(context, 99, &bad));
    number("end", end());
    number("again", end());

    need(!IDirectDrawSurface_Lock(back, NULL, &d, DDLOCK_WAIT, NULL), "lock result");
    hex("own", pixels[300 * pitch + 300]);
    hex("smooth", cell(0, 0)); hex("solid", cell(1, 0)); hex("flat", cell(2, 0));
    hex("ramp0", at(61, 8)); hex("ramp1", at(68, 8)); hex("ramp2", at(75, 8));
    hex("texel", cell(0, 1)); hex("texel2", at(12, 26)); hex("modulate", cell(1, 1));
    hex("key", cell(2, 1)); hex("key2", at(52, 26)); hex("mask", cell(3, 1)); hex("mask2", at(72, 26));
    hex("alpha", cell(4, 1)); hex("decal", cell(5, 1)); hex("level0", cell(6, 1)); hex("level3", at(141, 21));
    hex("ci8", cell(8, 1)); hex("ci8b", cell(9, 1));
    hex("vq0", at(201, 21)); hex("vq1", at(205, 21)); hex("vq2", at(201, 25)); hex("vq3", at(205, 25));
    hex("blend2", cell(11, 1)); hex("modulate2", cell(12, 1));
    hex("half", cell(0, 2)); hex("fog", cell(1, 2)); hex("near", cell(2, 2)); hex("far", cell(3, 2));
    hex("view0", at(80, 40)); hex("view1", at(89, 49)); hex("view2", at(90, 45)); hex("view3", at(85, 50));
    hex("scissor0", at(103, 45)); hex("scissor1", at(104, 45));
    hex("line1", at(128, 45)); hex("point1", at(145, 45)); hex("tl1", at(163, 43));
    IDirectDrawSurface_Unlock(back, NULL);
    need(!IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT), "flip");
    need(!IDirectDrawSurface_Lock(front, NULL, &d, DDLOCK_WAIT | DDLOCK_READONLY, NULL), "lock front");
    hex("flipped", ((WORD *)d.lpSurface)[6 * (d.lPitch / 2) + 26] & 0x7fff);
    IDirectDrawSurface_Unlock(front, NULL);
    number("unregister", forget(handle[0]));
    number("unregister2", forget(handle[0]));
    number("nopalette", forget_palette(palettes[0]));
    number("destroy", destroy(context));
    number("term", term());
    done(0);
}
