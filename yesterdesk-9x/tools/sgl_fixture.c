/* SPDX-License-Identifier: GPL-2.0-or-later
 * A program for PowerSGL Direct: draws small known pictures through SGL.DLL,
 * once onto the screen the driver opens with DirectDraw and then into memory
 * of its own and a surface of its own, and writes the pixels it finds to
 * C:\SGL.TXT, one "name value" a line (tools/test_sgl_host.py). */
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

typedef struct
{
    int fog_on;
    float fog[3];
    DWORD fog_density;
    int cull;
    DWORD flags;
    int texture;
    float reserved;
    int clipping;
    float background[3];
    int shadow_mode;
    DWORD shadow;
    int flip_u, flip_v, uv_times_inv_w, regions[4];
    float region_scale[2];
    DWORD global_trans;
    int mipmap_offset, render_regions, filter;
    DWORD line_width;
    float bogus_inv_z;
    DWORD reserved1;
    int trans_sort;
    DWORD depth_bias, reserved3[3];
} Context;
typedef struct { float x, y, z, inv_w; DWORD color, specular; float u, v; } Vertex;
typedef struct { char id[4]; int width, height; void *pixels; } Map;
typedef struct { int bytes; DWORD red, green, blue, alpha, reserved[4]; int alpha0_opaque; } Format;
#pragma pack(push, 1)
typedef struct { void *direct_draw, *surface, *memory; WORD bits; DWORD stride; WORD width, height; } SurfaceParams;
typedef struct { void *memory; WORD stride; BYTE bits; } AddressParams;
#pragma pack(pop)

enum { Gouraud = 1, Textured = 2, Highlight = 4, GlobalTrans = 0x20, VertexTrans = 0x200, D3dFaces = 0x800, NoZ = 0x2000,
       Average = 0x4000, VertexFog = 0x8000, SelectSort = 0x8000000 };

static char report[8192];
static DWORD used;
static WORD *pixels;
static DWORD pitch;
static Context c;
static void (*start)(Context *), (*render)(Context *), (*triangles)(Context *, int, const void *, const Vertex *),
    (*quads)(Context *, int, const void *, const Vertex *), (*get_errors)(int *, int *);

static void number(const char *name, int value) { used += wsprintfA(report + used, "%s %d\r\n", name, value); }
static void hex(const char *name, DWORD value) { used += wsprintfA(report + used, "%s %04lx\r\n", name, value); }
static void done(DWORD code)
{
    DWORD written;
    HANDLE file = CreateFileA("C:\\SGL.TXT", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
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
static int latest(void)
{
    int first, last;
    get_errors(&first, &last);
    return last;
}
static DWORD at(int x, int y) { return pixels[y * pitch + x] & 0x7fff; }
static DWORD cell(int x, int y) { return at(x * 20 + 6, y * 20 + 6); }
static Vertex corner[4];
/* A square of 16 pixels in column x and row y of a grid of 20. */
static void place(int x, int y, float inv_w, DWORD color, float reach)
{
    for (int i = 0; i < 4; ++i)
    {
        const int right = i == 1 || i == 2, low = i >> 1;
        const Vertex v = {(float)(x * 20 + right * 16), (float)(y * 20 + low * 16), 0, inv_w, color, 0, right * reach * inv_w, low * reach * inv_w};
        corner[i] = v;
    }
}
static const int fan[4] = {0, 1, 2, 3};
static void square(int x, int y, float inv_w, DWORD color, DWORD flags)
{
    place(x, y, inv_w, color, 1);
    c.flags = flags;
    quads(&c, 1, fan, corner);
}
static void texel(int x, int y, int name, float reach)
{
    place(x, y, 0.5f, ~0u, reach);
    c.flags = Textured;
    c.texture = name;
    quads(&c, 1, fan, corner);
}
/* What the first picture shows: read in the 2D callback, before the flip. */
static int drew_2d, end_calls, end_before_2d;
static int first_picture = 1;
static IDirectDrawSurface *back;
static int draw_2d(SurfaceParams *p)
{
    if (!first_picture) return 0;
    first_picture = 0;
    back = p->surface;
    pixels = p->memory, pitch = p->stride / 2;
    drew_2d = p->bits == 16 && p->width == 640 && p->height == 480 && p->surface && p->direct_draw;
    end_before_2d = end_calls == 1;
    hex("background", at(600, 400));
    hex("flat", cell(0, 0)); hex("left", at(0, 0)); hex("right", at(15, 15)); hex("outside", at(16, 8));
    hex("average", cell(1, 0)); hex("smooth0", at(41, 8)); hex("smooth1", at(48, 8)); hex("highlight", cell(3, 0));
    hex("near", cell(4, 0)); hex("front", at(102, 13)); hex("back", at(122, 13)); hex("d3dface", at(142, 13));
    hex("global", cell(8, 0)); hex("vertex", cell(9, 0)); hex("sorted", cell(10, 0)); hex("late", cell(11, 0));
    hex("noz", cell(12, 0)); hex("behind", cell(13, 0)); hex("vertexfog", cell(14, 0));
    hex("fog", cell(15, 0)); hex("fogmiddle", at(328, 8));
    hex("texel0", at(2, 22)); hex("texel1", at(13, 22)); hex("texel2", at(2, 33)); hex("texel3", at(13, 33));
    hex("clear", at(22, 22)); hex("solid", at(33, 22));
    hex("made0", at(42, 22)); hex("made1", at(53, 22)); hex("byte0", at(62, 22)); hex("byte1", at(73, 22));
    hex("twiddle0", at(83, 23)); hex("twiddle1", at(91, 23)); hex("twiddle2", at(83, 31));
    hex("d4444", at(102, 22)); hex("d4444b", at(113, 22)); hex("d565", cell(6, 1)); hex("palette", at(142, 22));
    hex("palettekey", at(153, 22)); hex("masks", cell(8, 1)); hex("level", cell(9, 1)); hex("ownlevel", cell(10, 1)); hex("mirror", at(222, 22));
    hex("point", at(5, 45)); hex("point2", at(7, 47)); hex("point3", at(8, 45)); hex("line", at(30, 45)); hex("line2", at(30, 48));
    hex("sprite", at(45, 45)); hex("sprite2", at(56, 45));
    pixels[300 * pitch + 300] = 0x7c1f;
    return 0;
}
static int end_of_render(void) { ++end_calls; return 0; }

static WORD memory[640 * 480];
static AddressParams next;
static int next_address(AddressParams *p) { *p = next; return 0; }
static DWORD picture[32 * 32], halves[32 * 32], byte_picture[32 * 32];
static WORD words[32 * 32];
static BYTE indices[32 * 32];

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    k.lpfnWndProc = DefWindowProcA;
    k.lpszClassName = "Sgl";
    RegisterClassA(&k);
    HWND w = CreateWindowExA(0, k.lpszClassName, "SGL", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, NULL, NULL, NULL, NULL);
    HMODULE driver = LoadLibraryA("SGL.DLL");
    need(driver != NULL, "driver");
#define SGL(name) (void *)GetProcAddress(driver, name)
    int (*create)(int, int, int, int, int) = SGL("sgl_create_screen_device"), (*get_device)(int, int *, int *, int *, int *, int *) = SGL("sgl_get_device"),
        (*ddraw_mode)(HWND, void *) = SGL("sgl_use_ddraw_mode"), (*address_mode)(void *, DWORD **) = SGL("sgl_use_address_mode"),
        (*eor)(void *) = SGL("sgl_use_eor_callback"), (*create_texture)(int, int, int, int, const Map *, const Map **) = SGL("sgl_create_texture"),
        (*preprocess)(int, int, int, int, const Map *, const Map **, Map *) = SGL("sgl_preprocess_texture"),
        (*complete)(Context *, int) = SGL("sgltri_isrendercomplete"), (*random)(void) = SGL("sgl_rand");
    void (*delete_device)(int) = SGL("sgl_delete_device"), (*delete_texture)(int) = SGL("sgl_delete_texture"), (*free_pixels)(Map *) = SGL("sgl_free_pixels"),
        (*direct)(int, int, int, int, int, int, const void *, DWORD, const Format *, int, DWORD, const void *) = SGL("sgl_direct_set_texture"),
        (*points)(Context *, int, const Vertex *) = SGL("sgltri_points"), (*lines)(Context *, int, const void *, const Vertex *) = SGL("sgltri_lines"),
        (*sprites)(Context *, int, const void *, const Vertex *) = SGL("sgltri_sprites"), (*seed)(DWORD) = SGL("sgl_srand");
    DWORD (*free_memory)(void) = SGL("sgl_get_free_texture_mem");
    char **(*versions)(void) = SGL("sgl_get_versions");
    start = SGL("sgltri_startofframe"), render = SGL("sgltri_render"), triangles = SGL("sgltri_triangles"), quads = SGL("sgltri_quads"), get_errors = SGL("sgl_get_errors");
    need(create && get_device && ddraw_mode && address_mode && eor && create_texture && preprocess && complete && random && delete_device && delete_texture &&
         free_pixels && direct && points && lines && sprites && seed && free_memory && versions && start && render && triangles && quads && get_errors, "exports");
    number("samepath", LoadLibraryA("C:\\GAME\\SGL.DLL") == driver);
    number("ordinal", GetProcAddress(driver, (char *)142) == (FARPROC)triangles);
    number("highlevel", GetProcAddress(driver, "sgl_render") != NULL);
    number("version", versions()[0][0] - '0');
    seed(1);
    number("rand", random());

    ddraw_mode(w, draw_2d);
    eor(end_of_render);
    number("baddevice", create(7, 640, 480, 0, 1));
    const int device = create(0, 640, 480, 0, 1);
    number("device", device > 0);
    int which, width = 0, height = 0, mode, twice;
    number("getdevice", get_device(device, &which, &width, &height, &mode, &twice));
    number("size", width * 1000 + height);
    number("screen", GetSystemMetrics(SM_CXSCREEN));
    number("nodevice", get_device(99, &which, &width, &height, &mode, &twice));

    /* Quarters of red, green, blue and white; the left half transparent; bytes. */
    for (int i = 0; i < 32 * 32; ++i)
    {
        const int right = i % 32 >= 16, low = i / 32 >= 16;
        picture[i] = low ? right ? 0xffffff : 0xff0000 : right ? 0xff00 : 0xff;
        halves[i] = right ? 0xff00 : 0xff0000ff;
        byte_picture[i] = right ? 0xff : 0xff00;
    }
    const Map map = {"IMAP", 32, 32, picture}, half = {"IMAP", 32, 32, halves}, bytes = {"IMAP", 32, 32, byte_picture};
    const DWORD before = free_memory();
    const int plain = create_texture(0, 0, 0, 0, &map, NULL), keyed = create_texture(3, 0, 0, 0, &half, NULL);
    number("memory", before - free_memory());
    number("badtype", create_texture(5, 0, 0, 0, &map, NULL));
    Map made, made8;
    number("processed", preprocess(1, 0, 1, 0, &map, NULL, &made));
    number("processed8", preprocess(2, 0, 0, 0, &bytes, NULL, &made8));
    const int processed = create_texture(0, 0, 0, 0, &made, NULL), eight = create_texture(0, 0, 0, 0, &made8, NULL);
    free_pixels(&made);
    number("freed", made.pixels == NULL);
    words[2] = 0x7c00, words[1] = 0x3e0;             /* the texel to the right, and the one below */
    const Map raw = {{'P', 'T', 0, 0}, 32, 32, words};
    const int twiddled = create_texture(0, 0, 0, 0, &raw, NULL);
    Format format = {2, 0xf00, 0xf0, 0xf, 0xf000, {0}, 0};
    const int trans = create_texture(3, 0, 0, 0, NULL, NULL), opaque = create_texture(0, 0, 0, 0, NULL, NULL),
              palette = create_texture(3, 0, 0, 0, NULL, NULL), masked = create_texture(0, 0, 0, 0, NULL, NULL);
    for (int i = 0; i < 32 * 32; ++i) words[i] = i % 32 >= 16 ? 0x0f00 : 0x800f;
    direct(trans, 0, 3, 1, 1, 1, words, 0, &format, 0, 0, NULL);
    for (int i = 0; i < 32 * 32; ++i) words[i] = 0x07e0, indices[i] = i % 32 >= 16 ? 7 : 3;
    direct(opaque, 0, 0, 5, 1, 1, words, 0, &format, 0, 0, NULL);
    number("direct", latest());
    direct(opaque, 0, 0, 1, 1, 1, words, 0, &format, 0, 0, NULL);
    number("direct4444", latest());
    static WORD colors[256];
    colors[3] = 0xf0f0, colors[7] = 0xff00;
    direct(palette, 0, 3, 7, 1, 1, indices, 32, &format, 1, 7, colors);
    const Format wide = {4, 0xff, 0xff00, 0xff0000, 0, {0}, 0};
    for (int i = 0; i < 32 * 32; ++i) byte_picture[i] = 0xff00ff;
    direct(masked, 0, 0, 0, 1, 1, byte_picture, 0, &wide, 0, 0, NULL);
    /* A level of its own in the middle, and the ones the driver makes. */
    static DWORD blue[16];
    for (int i = 0; i < 16; ++i) blue[i] = 0xff0000;
    const Map level = {"IMAP", 4, 4, blue}, *filtered[6] = {0, 0, &level, 0, 0, 0};
    const int levels = create_texture(1, 0, 0, 0, &map, filtered), smooth = create_texture(1, 0, 1, 0, &map, NULL);
    number("textures", latest());

    c.fog[2] = 1;
    c.fog_density = 17;                              /* the fog halves at every 1/w of 0.78125 */
    c.background[0] = c.background[1] = c.background[2] = 0.125f;
    c.global_trans = 128;
    c.line_width = 3;
    start(&c);
    number("regions", c.regions[1] * 100 + c.regions[3]);
    square(0, 0, 1, 0xffff0000, 0);
    place(1, 0, 1, 0xffff0000, 1);
    corner[1].color = 0xff00ff00, corner[2].color = 0xff0000ff;
    static const int one[3] = {0, 1, 2}, other[3] = {0, 2, 3};
    c.flags = Average;
    triangles(&c, 1, one, corner);
    place(2, 0, 1, 0xff000000, 1);
    corner[1].color = corner[2].color = 0xffffffff;
    c.flags = Gouraud;
    quads(&c, 1, fan, corner);
    place(3, 0, 1, 0xffff0000, 1);
    corner[0].specular = 0xff00ff00;
    c.flags = Highlight;
    quads(&c, 1, fan, corner);
    square(4, 0, 1, 0xff00ff00, 0);                  /* near, then far */
    square(4, 0, 0.5f, 0xffff0000, 0);
    c.cull = 1;
    place(5, 0, 1, 0xffffffff, 1);
    c.flags = 0;
    triangles(&c, 1, other, corner);
    place(6, 0, 1, 0xffffffff, 1);
    static const int turned[3] = {0, 3, 2};
    triangles(&c, 1, turned, corner);
    c.cull = 0;
    place(7, 0, 1, 0xffffff00, 1);
    static const WORD packed[4] = {0, 3, 2, 0x700};
    c.flags = D3dFaces;
    triangles(&c, 1, packed, corner);
    square(8, 0, 1, 0xff0000ff, GlobalTrans);        /* translucent first, what lies behind it later */
    square(8, 0, 0.5f, 0xffff0000, 0);
    square(9, 0, 0.5f, 0xff000000, 0);
    square(9, 0, 1, 0x40ffffff, VertexTrans);
    square(10, 0, 0.1f, 0xff000000, 0);
    square(10, 0, 1, 0x8000ff00, VertexTrans);
    square(10, 0, 0.5f, 0x80ff0000, VertexTrans);
    square(11, 0, 0.5f, 0xff00ff00, 0);
    square(11, 0, 0.2f, 0x80ff0000, VertexTrans);    /* hidden by the opaque one */
    square(12, 0, 0.5f, 0xffff0000, NoZ);
    square(12, 0, 0.5f, 0xff0000ff, NoZ);
    square(13, 0, 0.5f, 0xff00ff00, 0);
    square(13, 0, 1, 0xff0000ff, NoZ);
    place(14, 0, 1, 0xffff0000, 1);
    for (int i = 0; i < 4; ++i) corner[i].specular = 0x80000000;
    c.flags = VertexFog;
    quads(&c, 1, fan, corner);
    c.fog_on = 1;
    square(15, 0, 0.78125f, 0xffff0000, 0);
    place(16, 0, 1.5625f, 0xffff0000, 1);
    corner[1].inv_w = corner[2].inv_w = 0;
    quads(&c, 1, fan, corner);
    c.fog_on = 0;

    texel(0, 1, plain, 1);
    texel(1, 1, keyed, 1);
    texel(2, 1, processed, 1);
    texel(3, 1, eight, 1);
    texel(4, 1, twiddled, 2 / 32.0f);
    texel(5, 1, trans, 1);
    texel(6, 1, opaque, 1);
    texel(7, 1, palette, 1);
    texel(8, 1, masked, 1);
    texel(9, 1, smooth, 32);
    texel(10, 1, levels, 4);
    c.flip_u = 1;
    place(11, 1, 1, ~0u, 1);
    for (int i = 0; i < 4; ++i) corner[i].u += 1;    /* the second half of the mirrored pair */
    c.flags = Textured, c.texture = plain;
    quads(&c, 1, fan, corner);
    c.flip_u = 0;

    const Vertex dot = {5, 45, 0, 1, 0xffffffff, 0, 0, 0};
    const Vertex ends[2] = {{20, 45, 0, 1, 0xff00ff00, 0, 0, 0}, {36, 45, 0, 1, 0xff00ff00, 0, 0, 0}};
    const Vertex box[2] = {{40, 40, 0, 0.5f, 0xffff0000, 0, 0, 0}, {56, 56, 0, 9, 0xff00ff00, 0, 0, 0}};
    static const WORD pair[2] = {0, 1};
    c.flags = 0;
    points(&c, 1, &dot);
    lines(&c, 1, pair, ends);
    sprites(&c, 1, pair, box);
    number("drawing", latest());
    quads(&c, -1, fan, corner);
    number("badcount", latest());
    render(&c);
    number("render", latest());
    number("complete", complete(&c, 0));
    number("callback", drew_2d);
    number("order", end_before_2d);
    /* The buffers changed places: the back buffer is attached to the one on the screen. */
    IDirectDrawSurface *front = NULL;
    DDSURFACEDESC d = {0};
    DDSCAPS caps = {DDSCAPS_PRIMARYSURFACE};
    d.dwSize = sizeof d;
    need(!IDirectDrawSurface_GetAttachedSurface(back, &caps, &front) && !IDirectDrawSurface_Lock(front, NULL, &d, DDLOCK_WAIT, NULL), "front");
    pixels = d.lpSurface, pitch = d.lPitch / 2;
    hex("shown", cell(0, 0)); hex("shown2d", at(300, 300));
    IDirectDrawSurface_Unlock(front, NULL);
    IDirectDrawSurface_Release(front);
    delete_texture(plain);
    number("delete", latest());
    delete_texture(plain);
    number("delete2", latest());
    delete_device(device);
    number("deletedevice", latest());
    render(&c);
    number("closed", latest());

    /* Address mode: ordinary memory, only the regions something lies in, and the order of submission. */
    DWORD *status = NULL;
    number("address", address_mode(next_address, &status));
    number("status", status && !*status);
    need(create(0, 640, 480, 0, 0) > 0, "second device");
    for (int i = 0; i < 640 * 480; ++i) memory[i] = 0x1234;
    next.memory = memory, next.stride = 1280, next.bits = 16;
    pixels = memory, pitch = 640;
    c.render_regions = 1;
    c.trans_sort = 1;
    c.flags = SelectSort;
    start(&c);
    square(0, 0, 1, 0xffff0000, 0);
    square(1, 0, 0.1f, 0xff000000, 0);
    square(1, 0, 1, 0x8000ff00, VertexTrans);
    square(1, 0, 0.5f, 0x80ff0000, VertexTrans);
    render(&c);
    hex("memory1", cell(0, 0)); hex("region", at(5, 25)); hex("untouched", at(100, 100)); hex("unsorted", cell(1, 0));

    /* A surface of the program's own, with fog behind everything. */
    IDirectDraw *dd = NULL;
    IDirectDrawSurface *surface = NULL;
    need(!DirectDrawCreate(NULL, &dd, NULL) && !IDirectDraw_SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN) &&
         !IDirectDraw_SetDisplayMode(dd, 640, 480, 16), "DirectDraw");
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    d.dwWidth = 640, d.dwHeight = 480;
    d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;
    need(!IDirectDraw_CreateSurface(dd, &d, &surface, NULL) && !IDirectDrawSurface_Lock(surface, NULL, &d, DDLOCK_WAIT, NULL), "surface");
    next.memory = d.lpSurface, next.stride = (WORD)d.lPitch;
    IDirectDrawSurface_Unlock(surface, NULL);
    c.fog_on = 1, c.render_regions = 0;
    start(&c);
    c.fog_on = 0;
    square(2, 0, 1, 0xff00ff00, 0);
    render(&c);
    need(!IDirectDrawSurface_Lock(surface, NULL, &d, DDLOCK_WAIT, NULL), "result");
    pixels = d.lpSurface, pitch = d.lPitch / 2;
    hex("surface", cell(2, 0)); hex("fogged", at(300, 300));
    IDirectDrawSurface_Unlock(surface, NULL);
    number("ends", end_calls);
    done(0);
}
