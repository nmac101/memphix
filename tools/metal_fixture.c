/* SPDX-License-Identifier: GPL-2.0-or-later */
/* S3 MeTaL through METAL.DLL, the way Unreal's MetalDrv.dll binds it: mtlOpen
   hands out an interface whose methods take it as their first cdecl word.
   Each picture is drawn into a window of 320x240, shown and read back from
   the screen; C:\METAL.TXT gets "name rrggbb ..." for the points of each. */
typedef unsigned U;
typedef unsigned short W;
#define API __declspec(dllimport) __stdcall
void API ExitProcess(U);
U API LoadLibraryA(const char *);
void *API GetProcAddress(U, const char *);
U API CreateFileA(const char *, U, U, void *, U, U, U);
U API WriteFile(U, const void *, U, U *, void *);
U API CloseHandle(U);
int __declspec(dllimport) __cdecl wsprintfA(char *, const char *, ...);
U API RegisterClassA(const void *);
U API CreateWindowExA(U, const char *, const char *, U, int, int, int, int, U, U, U, void *);
U API DefWindowProcA(U, U, U, U);
U API GetDC(U);
int API ReleaseDC(U, U);
U API GetPixel(U, int, int);
int API GetSystemMetrics(int);
int _fltused;

typedef struct { float x, y, z, rhw; U color, specular; float u, v; } Vertex;
static U **metal, report;
#define CALL(slot, types, ...) (((U(__cdecl *) types)(*metal)[slot])(metal, ##__VA_ARGS__))
typedef void *P;
#define state(s, v) CALL(33, (P, U, U), s, v)
static void line(const char *text, int length) { U done; WriteFile(report, text, length, &done, 0); }
static void number(const char *name, U value) { char t[80]; line(t, wsprintfA(t, "%s %x\r\n", name, value)); }

static void pixels(const char *name, int count, const short *at)
{
    char t[200];
    int n = wsprintfA(t, "%s", name);
    const U dc = GetDC(0);
    for (int i = 0; i < count; ++i)
    {
        const U c = GetPixel(dc, at[i * 2], at[i * 2 + 1]);
        n += wsprintfA(t + n, " %06x", (c & 255) << 16 | (c & 0xff00) | (c >> 16 & 255));
    }
    ReleaseDC(0, dc);
    line(t, n + wsprintfA(t + n, "\r\n"));
}
#define SHOW(name, ...) do { static const short at[] = {__VA_ARGS__}; CALL(28, (P)); CALL(9, (P)); \
        pixels(name, sizeof at / 4, at); } while (0)
static void begin(U color)
{
    state(53, color);
    CALL(11, (P, U), 0x72);
    CALL(27, (P));
}
static U quad4(float x0, float y0, float x1, float y1, float z, float rhw0, float rhw1, U color, U specular, float u, float v)
{
    const Vertex q[] = {{x0, y0, z, rhw0, color, specular, 0, 0}, {x1, y0, z, rhw1, color, specular, u, 0},
                        {x1, y1, z, rhw1, color, specular, u, v}, {x0, y1, z, rhw0, color, specular, 0, v}};
    return CALL(29, (P, U, U, P), 2, 4, (P)q);
}
#define quad(x0, y0, x1, y1, z, color) quad4(x0, y0, x1, y1, z, 1, 1, color, 0xff000000, 1, 1)
static U texture(U format, U w, U stride, U h, U source, const void *data)
{
    U handle = 0;
    CALL(21, (P, U, U, U, U, U, U, const void *, U *), format, w, stride, h, 1, source, data, &handle);
    return handle;
}
static void use(U handle) { state(10, handle != 0); state(12, handle); }

void mainCRTStartup(void)
{
    struct { U style; void *proc; int extra[2]; U instance, icon, cursor, brush; const char *menu, *name; } wc = {0};
    wc.proc = (void *)DefWindowProcA;
    wc.name = "MetalFixture";
    RegisterClassA(&wc);
    const U hwnd = CreateWindowExA(8, wc.name, "MeTaL", 0x90000000, 0, 0, 320, 240, 0, 0, 0, 0);
    report = CreateFileA("C:\\METAL.TXT", 0x40000000, 0, 0, 2, 0, 0);
    const U module = LoadLibraryA("metal.dll");
    U (__cdecl *open)(void *, void *) = module ? GetProcAddress(module, "mtlOpen") : 0;
    number("same", module && LoadLibraryA("C:\\GAME\\METAL.DLL") == module);
    if (!open || open(0, &metal)) { number("open", 0); ExitProcess(1); }
    number("window", CALL(2, (P, U, U, U, U, U), hwnd, 0, 0, 320, 240));
    number("buffers", CALL(7, (P, U), 0x63));

    /* Pixels are whole at the edges: 100..199 and no more. */
    begin(0x102030);
    quad(100, 50, 200, 150, 0.5f, 0xffff8040);
    SHOW("flat", 99, 100, 100, 100, 199, 100, 200, 100, 150, 49, 150, 50, 150, 149, 150, 150);

    begin(0);
    quad(0, 0, 100, 100, 0.2f, 0xff00ff00);
    quad(50, 0, 150, 100, 0.8f, 0xffff0000);
    /* A format without Z compares W: 0xdb is x y rhw colour u v. */
    state(0x109, 0xdb);
    {
        const float near_far[2] = {0.5f, 0.05f};
        for (int i = 0; i < 2; ++i)
        {
            struct { float x, y, rhw; U color; float u, v; } t[3] = {
                {i * 50, 120, near_far[i], 0}, {i * 50 + 100, 120, near_far[i], 0},
                {i * 50, 220, near_far[i], 0}};
            for (int j = 0; j < 3; ++j) t[j].color = i ? 0xffff0000 : 0xff00ff00;
            CALL(29, (P, U, U, P), 0, 3, (P)t);
        }
    }
    state(0x109, 0xff);
    SHOW("depth", 25, 50, 75, 50, 125, 50, 60, 125, 120, 125);

    /* Textures of each kind: red, green / blue, white at half brightness. */
    static const U argb[4] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff};
    static const W rgb565[4] = {0xf800, 0x07e0, 0x001f, 0xffff}, rgb1555[4] = {0xfc00, 0x83e0, 0x001f, 0x7fff};
    static const unsigned char index[4] = {1, 2, 3, 4};
    /* One block: the colours red and blue, the left half the first. */
    static const unsigned char block[8] = {0x00, 0xf8, 0x1f, 0x00, 0x50, 0x50, 0x50, 0x50};
    static const U colors[5] = {0, 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff}, swapped = 0xffffff00;
    U palette = 0;
    CALL(17, (P, U, U, U *), 0, 256, &palette);
    CALL(19, (P, U, U, U, const void *), palette, 0, 5, colors);
    const U plain = texture(3, 2, 8, 2, 0x40, argb), high = texture(2, 2, 4, 2, 0x30, rgb565),
            masked = texture(4, 2, 4, 2, 0x50, rgb1555), indexed = texture(1, 2, 2, 2, 0x20, index),
            packed = texture(0, 4, 2, 4, 0x10, block);
    number("textures", plain && high && masked && indexed && packed);
    state(4, 0);
    begin(0);
    use(plain); quad(0, 0, 40, 40, 0, 0xff808080);
    use(high); quad(40, 0, 80, 40, 0, 0xff808080);
    use(indexed); state(11, palette); quad(80, 0, 120, 40, 0, 0xff808080);
    use(packed); quad(120, 0, 160, 40, 0, 0xff808080);
    use(masked); state(18, 4); state(19, 5); quad(160, 0, 200, 40, 0, 0xffffffff);
    state(18, 1); state(19, 0);
    SHOW("argb", 10, 10, 30, 10, 10, 30, 30, 30);
    begin(0);
    use(high); quad(40, 0, 80, 40, 0, 0xff808080);
    use(indexed); quad(80, 0, 120, 40, 0, 0xff808080);
    CALL(19, (P, U, U, U, const void *), palette, 1, 1, &swapped);
    quad(80, 40, 120, 80, 0, 0xff808080);
    use(packed); quad(120, 0, 160, 40, 0, 0xff808080);
    use(masked); state(18, 4); state(19, 5); quad(160, 0, 200, 40, 0, 0xffffffff);
    state(18, 1); state(19, 0);
    SHOW("formats", 50, 10, 70, 30, 90, 10, 110, 10, 90, 50, 125, 10, 155, 10, 170, 10, 170, 30);

    /* Perspective: at the middle of the screen u is 0.2, not a half. */
    begin(0);
    use(plain);
    quad4(0, 0, 200, 40, 0, 1, 0.25f, 0xffffffff, 0xff000000, 1, 0.5f);
    SHOW("perspective", 150, 10, 170, 10);

    /* An update of one pixel, and the addresses: repeated above, clamped below. */
    CALL(23, (P, U, U, U, U, U, U, U, U, U, const void *), plain, 0x40, 1, 0, 1, 4, 1, 0, 1, colors + 4);
    begin(0);
    quad4(0, 0, 80, 40, 0, 1, 1, 0xffffffff, 0xff000000, 2, 1);
    state(9, 1 << 14);
    quad4(0, 40, 80, 80, 0, 1, 1, 0xffffffff, 0xff000000, 2, 1);
    state(9, 0);
    SHOW("address", 10, 10, 30, 10, 50, 10, 10, 50, 50, 50);

    /* Alpha: blended half and half, tested away, fogged by the specular alpha. */
    use(0);
    begin(0x0000ff);
    state(18, 4); state(19, 5);
    quad(0, 0, 40, 40, 0, 0x80ff0000);
    state(18, 1); state(19, 0);
    state(21, 1); state(20, 4); state(22, 0x40);
    quad(40, 0, 80, 40, 0, 0x30ff0000);
    quad(80, 0, 120, 40, 0, 0x50ff0000);
    state(21, 0);
    state(23, 0x00ff00); state(25, 1); state(26, 1);
    quad4(120, 0, 160, 40, 0, 1, 1, 0xffff0000, 0x40000000, 1, 1);
    state(25, 0);
    state(62, 1);
    quad(160, 0, 200, 40, 0, 0xff000040);
    state(62, 0);
    SHOW("alpha", 20, 20, 60, 20, 100, 20, 140, 20, 180, 20);

    /* Two stages: the texture times the colour, plus the texture of the second. */
    static const U gray = 0xff202020, green = 0xff004000;
    const U first = texture(3, 2, 0, 2, 0, 0), second = texture(3, 2, 0, 2, 0, 0);
    U fill[4];
    for (int i = 0; i < 4; ++i) fill[i] = gray;
    CALL(23, (P, U, U, U, U, U, U, U, U, U, const void *), first, 0x40, 0, 0, 2, 8, 2, 0, 1, fill);
    for (int i = 0; i < 4; ++i) fill[i] = green;
    CALL(23, (P, U, U, U, U, U, U, U, U, U, const void *), second, 0x40, 0, 0, 2, 8, 2, 0, 1, fill);
    static const U add[12] = {0, 0, 0, 3, 12, 3, 3, 4}, strange[12] = {0, 0, 0, 3, 0x40, 3, 3, 4};
    begin(0);
    use(first);
    state(69, 1); use(second); state(70, (U)add); state(69, 0);
    state(0x109, 0x3ff);
    {
        const float q[3][10] = {{0, 0, 0, 1}, {100, 0, 0, 1}, {0, 100, 0, 1}};
        float t[3][10];
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 10; ++j) t[i][j] = q[i][j];
        for (int i = 0; i < 3; ++i) ((U *)t[i])[4] = 0xffff8000, ((U *)t[i])[5] = 0xff000000;
        CALL(29, (P, U, U, P), 0, 3, t);
    }
    state(0x109, 0xff);
    SHOW("stages", 20, 20);
    state(69, 1); use(0); state(70, (U)strange); state(29, 3u << 26); state(69, 0);

    /* The corners of the clip belong to it; lines; strips and fans from a vertex buffer. */
    use(0);
    begin(0);
    state(45, 10); state(46, 10); state(47, 19); state(48, 19);
    quad(0, 0, 40, 40, 0, 0xffffffff);
    state(45, 0); state(46, 0); state(47, 319); state(48, 239);
    U buffer = 0;
    Vertex *v = 0;
    CALL(13, (P, U, U, U *), 1, 8, &buffer);
    CALL(14, (P, U, P), buffer, &v);
    for (int i = 0; v && i < 8; ++i)
    {
        const Vertex p = {i < 4 ? 60 + i / 2 * 40 : 120 + i / 2 % 2 * 40, i % 2 * 40, 0, 1, i < 4 ? 0xffff00ff : 0xff00ffff, 0xff000000, 0, 0};
        v[i] = p;
    }
    CALL(15, (P, U), buffer);
    CALL(31, (P, U, U, U, U), 1, 0, 4, buffer);
    static const W order[4] = {4, 6, 7, 5};
    CALL(32, (P, U, U, const W *, U), 2, 4, order, buffer);
    CALL(16, (P, U), buffer);
    SHOW("shapes", 9, 15, 10, 10, 19, 19, 20, 15, 65, 35, 95, 5, 125, 35, 155, 5);

    /* Stencil: the second quad only where the first set 1. */
    begin(0);
    state(71, 1); state(72, 7); state(73, 1); state(78, 2);
    quad(0, 0, 40, 40, 0, 0xff202020);
    state(72, 2); state(78, 0);
    quad(20, 0, 60, 40, 0, 0xffffffff);
    state(71, 0);
    /* The colour key leaves the ground. */
    state(60, 1); state(15, 0xf800);
    use(high); quad(80, 0, 120, 40, 0, 0xffffffff);
    state(60, 0);
    SHOW("masks", 10, 20, 30, 20, 50, 20, 90, 10, 110, 10);

    /* A texture that was drawn. */
    U canvas = 0;
    use(0);
    CALL(22, (P, U, U, U, U *), 64, 64, 0, &canvas);
    begin(0);
    CALL(25, (P, U), canvas);
    quad(0, 0, 64, 64, 0, 0xff0080ff);
    CALL(8, (P, U), 1);
    use(canvas); quad(0, 0, 40, 40, 0, 0xffffffff);
    use(0);
    SHOW("canvas", 20, 20, 60, 60);

    /* What the driver does not have fails with an error of its own. */
    U scratch = 1;
    number("surface", CALL(35, (P, U, U *), 0x105, &scratch) | scratch);
    number("queue", CALL(40, (P, U, U *), 1, &scratch));
    number("error", CALL(1, (P)));
    number("handle", state(12, 12345));
    number("error", CALL(1, (P)));
    CALL(35, (P, U, U *), 0x10a, &scratch);
    number("chip", scratch);
    number("mode", CALL(5, (P, U, U), hwnd, 20));   /* 1600x1200 is no mode of the monitor */
    number("error", CALL(1, (P)));

    /* The whole screen; the picture stays when the buffers go. */
    number("screen", CALL(5, (P, U, U), hwnd, 3));
    number("width", GetSystemMetrics(0));
    CALL(7, (P, U), 0x13);
    for (int i = 0; i < 3; ++i)
    {
        begin(0x000040);
        quad(600, 440, 640, 480, 0.5f, i == 2 ? 0xffffff00 : 0xffffffff);
        CALL(28, (P)); CALL(9, (P));
    }
    CALL(12, (P));
    { static const short at[] = {5, 5, 620, 460, 639, 479}; pixels("full", 3, at); }
    number("close", CALL(0, (P)));
    number("width", GetSystemMetrics(0));
    line("end\r\n", 5);
    CloseHandle(report);
    ExitProcess(0);
}
