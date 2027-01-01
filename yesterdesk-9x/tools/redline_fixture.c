/* SPDX-License-Identifier: GPL-2.0-or-later */
/* RRedline through REDLINE.DLL and VERITE.DLL. Each picture is drawn into the
   back buffer of a 320x240 surface, copied into the window and read back from
   the screen; C:\REDLINE.TXT gets "name rrggbb ..." for the points of each. */
typedef unsigned U;
typedef unsigned short W;
typedef unsigned char B;
#define API __declspec(dllimport) __stdcall
void API ExitProcess(U);
U API LoadLibraryA(const char *);
void *API GetProcAddress(U, const char *);
U API CreateFileA(const char *, U, U, void *, U, U, U);
U API WriteFile(U, const void *, U, U *, void *);
U API CloseHandle(U);
int __declspec(dllimport) __cdecl wsprintfA(char *, const char *, ...);
int API lstrcmpA(const char *, const char *);
U API RegisterClassA(const void *);
U API CreateWindowExA(U, const char *, const char *, U, int, int, int, int, U, U, U, void *);
U API DefWindowProcA(U, U, U, U);
U API GetDC(U);
int API ReleaseDC(U, U);
U API GetPixel(U, int, int);
int API GetSystemMetrics(int);
int _fltused;
void *__cdecl memset(void *to, int value, U bytes) { B *p = to; while (bytes--) *p++ = (B)value; return to; }
void *__cdecl memcpy(void *to, const void *from, U bytes) { B *p = to; const B *q = from; while (bytes--) *p++ = *q++; return to; }

typedef struct { U width, height, format, chroma_color, chroma_mask, chroma, pad, bgr, clamp, *palette, start, entries, bytes, buffers, mask, group; } Surface;
typedef U(__cdecl *F)();
static U redline, verite, report, board, list, hwnd;
static U vl(const char *name) { return (U)GetProcAddress(redline, name); }
#define VL(name, ...) (((F)vl("VL_" #name))(__VA_ARGS__))
#define V(name, ...) (((F)GetProcAddress(verite, "V_" #name))(__VA_ARGS__))
#define SET(name, value) VL(name, &list, value)
#define FX(v) ((U)(int)((v) * 65536.0f))
static void line(const char *text, int length) { U done; WriteFile(report, text, length, &done, 0); }
static void number(const char *name, U value) { char t[80]; line(t, wsprintfA(t, "%s %x\r\n", name, value)); }

static void pixels(const char *name, int count, const short *at)
{
    char t[300];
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
static Surface *screen;
#define SHOW(name, ...) do { static const short at[] = {__VA_ARGS__}; \
        const U error = V(IssueCmdBuffer, board, list); if (error != 500) number("issue", error); \
        V(BltDisplayBuffer, board, screen->group, 0, 0, screen->group, 1, 0); pixels(name, sizeof at / 4, at); } while (0)
/* A back buffer of one 565 colour, the farthest Z and the state the card starts with. */
static void begin(U color)
{
    VL(ContextInit, &list);
    VL(InstallDstBuffer, &list, screen);
    VL(InstallZBuffer, &list, screen);
    VL(FillBuffer, &list, screen, 1, 0, 0, 320, 240, color);
    VL(FillBuffer, &list, screen, 2, 0, 0, 320, 240, 0xffff);
}
static void rect(float x0, float y0, float x1, float y1, U argb)
{
    const U fan[] = {FX(x0), FX(y0), FX(x1), FX(y0), FX(x1), FX(y1), FX(x0), FX(y1)};
    SET(SetFGColorARGB, argb);
    VL(Trifan, &list, 1, 4, fan);
}
/* V_FIFO_XYUVQ, u and v in whole textures. */
static void textured(float x0, float y0, float x1, float y1, float u, float v)
{
    const U fan[] = {FX(x0), FX(y0), 0, 0, 256, FX(x1), FX(y0), FX(u), 0, 256, FX(x1), FX(y1), FX(u), FX(v), 256, FX(x0), FX(y1), 0, FX(v), 256};
    VL(Trifan, &list, 3, 4, fan);
}
static Surface *image(U format, U width, U height, U pitch, const void *data)
{
    Surface *s = 0;
    VL(CreateSurface, board, &s, 0, 1, format, width, height);
    if (s) VL(LoadBuffer, &list, s, 0, pitch, width, height, 0, data);
    return s;
}
static void use(Surface *s, U function) { VL(InstallTextureMap, &list, s); SET(SetSrcFunc, function); }

static const W four565[] = {0xf800, 0x07e0, 0x001f, 0xffff};
static const W four4444[] = {0xff00, 0x80f0, 0xf00f, 0x0fff};
static const W four1555[] = {0xfc00, 0x83e0, 0x801f, 0x7fff};
static const B four332[] = {0xe0, 0x1c, 0, 0, 0x03, 0xff, 0, 0};
static const B fourgray[] = {0x40, 0x80, 0, 0, 0xc0, 0xff, 0, 0};
static const B sixteen4[] = {0x12, 0, 0, 0, 0x34, 0, 0, 0};
static const U palette[] = {0, 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffff00};

static U seen, modes;
static void __cdecl problem(U handle, U routine, U error, U detail) { (void)detail; seen = handle == board ? routine << 16 | error : 1; }
static U __cdecl mode(const U *m, U *found) { ++modes; if (m[0] == 640 && m[1] == 480 && m[2] == 16) *found = 1; return *found; }

void mainCRTStartup(void)
{
    static const U cls[10] = {0, (U)DefWindowProcA, 0, 0, 0x400000, 0, 0, 0, 0, (U)"redline"};
    U scratch = 0, other = 0;
    report = CreateFileA("C:\\REDLINE.TXT", 0x40000000, 0, 0, 2, 0, 0);
    RegisterClassA(cls);
    hwnd = CreateWindowExA(8, "redline", "redline", 0x90000000, 0, 0, 320, 240, 0, 0, 0x400000, 0);
    redline = LoadLibraryA("REDLINE.DLL");
    verite = LoadLibraryA("VERITE.DLL");
    number("ordinals", GetProcAddress(redline, (const char *)1) == GetProcAddress(redline, "VL_AAEdge") &&
                       GetProcAddress(redline, (const char *)134) == GetProcAddress(redline, "VL_Warp") &&
                       GetProcAddress(verite, (const char *)58) == GetProcAddress(verite, "V_UnlockPages") && vl("VL_Warp"));
    number("open", VL(OpenVerite, hwnd, &board));
    list = V(CreateCmdBuffer, board, 8, 4096);
    number("surface", VL(CreateSurface, board, &screen, 3, 3, 4, 320, 240));
    number("bytes", screen->bytes);
    number("stride", V(GetBufferStride, screen->group, 0));
    number("list", V(GetCmdBufferHandle, list) == board);

    begin(0x1082);
    rect(10, 10, 30, 30, 0xffff8040);
    {
        const U p[] = {0xff0000, FX(40), FX(10), 0, 0x00ff00, FX(80), FX(10), 0, 0x0000ff, FX(40), FX(50), 0};
        VL(Triangle, &list, 18, p, p + 4, p + 8);
        const U centre[] = {FX(100), FX(20)};
        SET(SetFGColorABGR, 0xff0000ff);
        VL(Rectangle, &list, 1, FX(20), FX(10), centre);
        VL(Square, &list, 1, FX(4), centre + 0);
        SET(SetR, 0); SET(SetG, FX(255));
        VL(TriangleFill, &list, FX(120), FX(10), FX(160), FX(10), FX(120), FX(50));
        SET(SetScissorX, 180 << 16 | 190);
        rect(170, 10, 200, 30, 0xffffffff);
    }
    SHOW("flat", 9, 10, 10, 10, 29, 29, 30, 30, 41, 11, 77, 10, 41, 47, 90, 15, 109, 24, 110, 24, 121, 11, 179, 15, 180, 15, 189, 15, 190, 15);

    /* Z: near, far behind it, equal; and a write that leaves the depth alone. */
    begin(0);
    SET(SetZBufMode, 1); SET(SetZBufWrMode, 1);
    SET(SetZ, 0x40000000); rect(0, 0, 40, 40, 0xffff0000);
    SET(SetZ, 0x80000000); rect(20, 0, 60, 40, 0xff00ff00);
    SET(SetZ, 0x40000000); rect(0, 20, 20, 40, 0xffffffff);
    SET(SetZBufMode, 3); rect(0, 30, 10, 40, 0xffffffff);
    SET(SetZBufWrMode, 0); SET(SetZ, 0); rect(80, 0, 100, 40, 0xffff0000);
    SET(SetZ, 0x80000000); rect(80, 20, 100, 40, 0xff0000ff);
    SHOW("depth", 10, 10, 30, 10, 50, 10, 15, 25, 5, 35, 90, 10, 90, 30);

    /* One texel each of 2x2 textures, whose rows of eight bits are longer. */
    Surface *plain = image(4, 2, 2, 4, four565), *alpha = image(5, 2, 2, 4, four4444), *bit = image(6, 2, 2, 4, four1555);
    Surface *packed = image(1, 2, 2, 4, four332), *gray = image(2, 2, 2, 4, fourgray), *indexed = image(8, 2, 2, 4, sixteen4);
    VL(SetSurfaceTexturePalette, indexed, 0, 5, palette);
    begin(0);
    use(plain, 1); textured(0, 0, 40, 40, 1, 1);
    use(packed, 1); textured(40, 0, 80, 40, 1, 1);
    use(gray, 1); textured(80, 0, 120, 40, 1, 1);
    use(indexed, 1); textured(120, 0, 160, 40, 1, 1);
    use(bit, 1); textured(160, 0, 200, 40, 1, 1);
    VL(SetSurfaceBGR, plain, 1);
    use(plain, 1); textured(200, 0, 240, 40, 1, 1);
    VL(SetSurfaceBGR, plain, 0);
    SHOW("textures", 10, 10, 30, 10, 10, 30, 30, 30, 50, 10, 70, 10, 50, 30, 90, 10, 110, 10, 90, 30, 130, 10, 150, 10, 130, 30, 150, 30,
         170, 10, 190, 30, 210, 10, 210, 30);

    begin(0x001f);
    /* Replace with alpha blending, modulate, decal. */
    SET(SetBlendEnable, 1); SET(SetBlendSrcFunc, 2); SET(SetBlendDstFunc, 3);
    use(alpha, 1); textured(0, 0, 40, 40, 1, 1);
    SET(SetFGColorARGB, 0x80ff0000); use(plain, 0); { const U q[] = {FX(60), FX(20)}; VL(Rectangle, &list, 1, FX(20), FX(20), q); }
    SET(SetBlendEnable, 0);
    SET(SetFGColorARGB, 0xff808080); use(plain, 3); textured(80, 0, 120, 40, 1, 1);
    SET(SetFGColorARGB, 0xffffff00); use(alpha, 2); textured(120, 0, 160, 40, 1, 1);
    /* The key of a texture needs the alpha test to leave a hole. */
    VL(SetSurfaceChromaKey, plain, 1); VL(SetSurfaceChromaColor, plain, 0xf800); VL(SetSurfaceChromaMask, plain, 0xffff);
    use(plain, 1); textured(160, 0, 200, 40, 1, 1);
    SET(SetTranspReject, 1); textured(200, 0, 240, 40, 1, 1);
    SET(SetTranspReject, 0);
    VL(SetSurfaceChromaKey, plain, 0);
    SHOW("combine", 10, 10, 30, 10, 30, 30, 60, 20, 90, 10, 110, 30, 130, 10, 150, 10, 150, 30, 170, 10, 190, 10, 210, 10, 230, 10);

    /* Fog, constant and by the vertex; 255 is clear. */
    begin(0);
    SET(SetFogEnable, 1); SET(SetFogColorRGB, 0x0000ff);
    SET(SetF, FX(128)); rect(0, 0, 40, 40, 0xffff0000);
    { const U f[] = {0xff0000, FX(255), FX(50), 0, 0xff0000, 0, FX(90), 0, 0xff0000, 0, FX(90), FX(40), 0xff0000, FX(255), FX(50), FX(40)};
      VL(Trifan, &list, 17, 4, f); }
    SHOW("fog", 20, 20, 50, 20, 70, 20, 89, 20);

    /* Four turns of the texture, clamped, a part of it by address, and U and V changed over. */
    begin(0);
    use(plain, 1); textured(0, 0, 80, 20, 2, 1);
    VL(SetSurfaceClamp, plain, 1, 0); use(plain, 1); textured(80, 0, 160, 20, 2, 1); VL(SetSurfaceClamp, plain, 0, 0);
    use(plain, 1);
    VL(SetCurrentTexture, &list, V(GetBufferAddress, plain->group, 0) + 4, V(Stride, board, 4), 0, 1, 0x20000, 0x10000);
    textured(160, 0, 200, 20, 1, 1);
    use(plain, 1); SET(SetSwapUV, 1); textured(200, 0, 240, 40, 1, 1); SET(SetSwapUV, 0);
    /* Q gives the left edge twice the weight of the right one. */
    { const U q[] = {0, FX(40), 0, 0, 0x800000, FX(90), FX(40), FX(1), 0, 0x400000, FX(90), FX(80), FX(1), 0, 0x400000, 0, FX(80), 0, 0, 0x800000};
      VL(Trifan, &list, 3, 4, q); }
    SET(SetSrcFilter, 1); textured(100, 40, 164, 72, 1, 0);
    SHOW("address", 10, 5, 30, 5, 50, 5, 70, 5, 90, 5, 110, 5, 150, 5, 170, 10, 190, 10, 230, 10, 210, 30, 55, 60, 65, 60, 100, 50, 132, 50);

    /* The packets as a program writes them, a list that is full, and data by DMA. */
    begin(0);
    {
        U *p = (U *)V(AddToCmdList, &list, 11);
        const U words[] = {0x3013, 0xff00ffff, 0x1001b, 4, FX(0), 0, FX(40), 0, FX(40), FX(40), 0};
        memcpy(p, words, 44);
        *(U *)V(AddToCmdList, &list, 1) = FX(40);
        for (int i = 0; i < 2000; ++i)
        {
            p = (U *)V(AddToCmdList, &list, 4);
            p[0] = 0x3013, p[1] = 0xff0000ff + (i == 1999 ? 0xff0000 : 0), p[2] = 31, p[3] = (100 + i % 50) << 16 | i / 50;
            *(U *)V(AddToCmdList, &list, 1) = 1 << 16 | 1;
        }
        static const B row[] = {0, 0xf8, 0xe0, 7, 0x1f, 0, 0xff, 0xff};
        p = (U *)V(AddToCmdList, &list, 5);
        p[0] = 10, p[1] = V(GetBufferAddress, screen->group, 1) + 60 * 2, p[2] = 640, p[3] = 8, p[4] = 1;
        V(AddToDMAList, &list, 3, 0, row, 2);
        V(GetCmdBufferFreeSpace, list, &scratch, &other);
    }
    SHOW("packets", 10, 10, 30, 30, 100, 0, 149, 39, 150, 39, 60, 0, 61, 0, 62, 0, 63, 0);
    number("space", other);

    /* 2D: copies, patterns, logic operations. */
    begin(0);
    use(plain, 0);
    VL(Bitblt, &list, 10, 10, 2, 2, 0, 0);
    { static const W up[] = {0xf800, 0x07e0}; VL(BitbltMem, &list, 20, 10, 2, 1, 3, 0, up); }
    { static const B lookup[] = {3, 0, 1, 2}; VL(Lookup, &list, 30, 10, 4, 1, 0, lookup); }
    VL(BitfillNoPat, &list, screen, 1, 0xffff00, 40, 0, 10, 10);
    VL(BitfillPatOpaque, &list, screen, 1, 0xff0000, 0x0000ff, 0xc0000000, 4, 1, 60, 0, 4, 1);
    VL(BitfillPatTransparent, &list, screen, 1, 0x00ff00, 0x80000000, 2, 0, 70, 0, 4, 1);
    VL(CopyBuffer, &list, screen, 1, 12, 90, 0, 10, 10, 40, 0);
    VL(CopyBuffer, &list, screen, 1, 6, 44, 0, 10, 10, 40, 0);
    SET(SetALUMode, 3); SET(SetFGColorARGB, 0xffff0000); VL(Bitfill, &list, 110, 0, 5, 5); SET(SetALUMode, 12);
    SHOW("copies", 10, 10, 11, 10, 11, 11, 20, 10, 21, 10, 30, 10, 31, 10, 33, 10, 41, 5, 45, 5, 52, 5, 60, 0, 61, 0, 63, 0, 70, 0, 71, 0, 95, 5, 112, 2);

    /* Lines and the forms made of spans. */
    begin(0);
    SET(SetFGColorARGB, 0xffffffff);
    VL(IntLine, &list, 1, 10, 10, 20, 10);
    VL(IntLine, &list, 0, 10, 12, 20, 12);
    { const U ends[] = {FX(30), FX(10), FX(35), FX(20)}; VL(Line, &list, 1, ends, ends + 2); VL(Dot, &list, 1, ends); }
    { const U a[] = {FX(0), FX(50), FX(10), 0, 0, 0, 256}, d[] = {FX(10), FX(70), 0, 0, 0, 0, 0};
      SET(SetSrcFunc, 0); VL(Span, &list, 10, a, d); }
    use(plain, 1);
    VL(Affine, &list, FX(80), 0, 0, 0, FX(20), FX(20), FX(256.0f / 20), 0, 0, FX(256.0f / 20));
    { U memory = V(AllocLockedMem, board, 256), *m = (U *)V(GetMemoryObjectAddress, memory);
      const U spans[] = {65536 / 20 * 2, 0, 0, 0, 110 << 16 | 10, 20, 0, 0, 0x100, 0};
      memcpy(m, spans, sizeof spans);
      VL(QSpan, &list, 1, memory);
      const U parts[] = {140 << 16 | 0xfff6, 20 << 16 | 20, 0, 0xff00ff00};
      memcpy(m, parts, sizeof parts);
      SET(SetSrcFunc, 0); VL(Particles, &list, 1, memory);
      const U colors[] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff};
      memcpy(m, colors, sizeof colors);
      VL(CompositeRect, &list, 12, 170, 0, 2, 2, 0, 0, 0, 0, memory);
      const U warp[] = {FX(0.75f), 0, 0, 0};
      memcpy(m, warp, sizeof warp);
      SET(SetSrcFunc, 1); VL(Warp, &list, 180, 0, 2, 1, 0, 0, memory);
      const U sprite[] = {4 << 16 | 4, 0x07e0f800, 0};
      memcpy(m, sprite, sizeof sprite);
      VL(MemWriteSprite, &list, V(GetBufferAddress, screen->group, 1) + 200 * 2, 4, 12, memory);
      V(FreeLockedMem, board, memory); }
    SHOW("lines", 9, 10, 10, 10, 20, 10, 19, 12, 20, 12, 30, 10, 35, 20, 33, 16, 50, 10, 69, 10, 70, 10, 85, 5, 95, 5, 85, 15, 112, 10, 127, 10,
         150, 5, 150, 11, 170, 0, 171, 0, 171, 1, 180, 0, 181, 0, 201, 0, 202, 0, 203, 0);

    /* The CPU reads what was drawn, and a texture it writes while locked changes. */
    begin(0);
    rect(0, 0, 10, 10, 0xffff0000);
    V(IssueCmdBuffer, board, list);
    {
        W *back = (W *)V(LockBuffer, board, screen->group, 1);
        number("locked", back[5 * 320 + 5]);
        number("address", V(GetBoardAddress, board, back, &scratch) == 500 && scratch == V(GetBufferAddress, screen->group, 1));
        back[20 * 320 + 20] = 0x07e0;
        V(UnlockBuffer, board, screen->group, 1);
        *(W *)V(LockBuffer, board, plain->group, 0) = 0x001f;
        V(UnlockBuffer, board, plain->group, 0);
        use(plain, 1); textured(40, 0, 80, 40, 1, 1);
        /* The other buffer as a texture. */
        V(ReadBuffer, board, screen->group, 1, 20, 20, 1, 1, 4, &scratch);
        number("read", scratch & 0xffff);
    }
    SHOW("bytes", 5, 5, 20, 20, 50, 10, 70, 10);
    {
        Surface *canvas = 0;
        VL(CreateSurface, board, &canvas, 0, 1, 4, 64, 64);
        begin(0);
        VL(InstallDstBuffer, &list, canvas); SET(SetSrcFunc, 0); rect(0, 0, 64, 32, 0xff0000ff); rect(0, 32, 64, 64, 0xff00ff00);
        VL(InstallDstBuffer, &list, screen); use(canvas, 1); textured(0, 0, 40, 40, 1, 1);
        SHOW("canvas", 20, 10, 20, 30, 50, 10);
        number("free", VL(DestroySurface, board, canvas));
    }

    /* Errors. */
    V(RegisterErrorHandler, problem);
    number("busy", VL(OpenVerite, hwnd, &scratch));
    number("yuv", (SET(SetYUV2RGB, 1), rect(0, 0, 10, 10, 0), V(IssueCmdBuffer, board, list)));
    number("handler", seen);
    number("dc", V(GetBufferDC, screen->group, 0, &scratch));
    V(GetLastError, &other, &scratch, &seen);
    number("last", other << 16 | scratch);
    number("window", VL(SwapDisplaySurface, &list, screen));
    number("format", VL(CreateSurface, board, &other, 0, 1, 7, 8, 8));
    { char text[40]; V(GetErrorText, 509, text, 40); number("text", !lstrcmpA(text, "V_CANNOT_ISSUE_COMMANDS")); }
    scratch = 0;
    ((F)VL(GetExtensionFunction, "V_EnumDisplayModes"))(board, mode, 0, &scratch);
    number("mode", scratch && modes);

    /* The whole screen: three pictures over two buffers, then one of eight bits. */
    VL(DestroySurface, board, screen);
    V(SetDisplayType, board, 2);
    number("full", V(SetDisplayMode, board, 640, 480, 16, 0));
    number("width", GetSystemMetrics(0));
    VL(CreateSurface, board, &screen, 3, 3, 4, 640, 480);
    for (int i = 0; i < 3; ++i)
    {
        VL(ContextInit, &list);
        VL(InstallDstBuffer, &list, screen);
        VL(FillBuffer, &list, screen, 1, 0, 0, 640, 480, 0x001f);
        rect(600, 440, 640, 480, i == 2 ? 0xffffff00 : 0xffffffff);
        VL(SwapDisplaySurface, &list, screen);
        VL(WaitForDisplaySwitch, &list);
        V(IssueCmdBufferAsync, board, list);
        while (V(QueryCmdBuffer, board, list) == 503) {}
    }
    /* The picture stays on the screen without its surface; before, only the monitor has it. */
    VL(DestroySurface, board, screen);
    { static const short at[] = {5, 5, 620, 460, 639, 479}; pixels("flip", 3, at); }
    number("bits", V(SetDisplayMode, board, 640, 480, 8, 0));
    VL(CreateSurface, board, &screen, 2, 1, 2, 640, 480);
    { U colors[256]; for (int i = 0; i < 256; ++i) colors[i] = i * 0x000100u; VL(SetPalette, &list, 0, 256, colors); }
    VL(FillBuffer, &list, screen, 0, 0, 0, 320, 480, 0x40);
    VL(FillBuffer, &list, screen, 0, 320, 0, 320, 480, 0xff);
    VL(SetDisplayBase, &list, V(GetBufferAddress, screen->group, 0));
    number("issue", V(IssueCmdBuffer, board, list));
    VL(DestroySurface, board, screen);
    { static const short at[] = {5, 5, 620, 460}; pixels("indexed", 2, at); }
    number("close", VL(CloseVerite, board));
    number("width", GetSystemMetrics(0));
    line("end\r\n", 5);
    CloseHandle(report);
    ExitProcess(0);
}
