/* Smooth text as Windows draws it: as wide as black and white text, and light
 * text mixed linearly with a coloured background. */
#include <windows.h>
#include <stdio.h>
#define W 400
#define H 40
static DWORD *bits;
static HDC dc;
static SIZE draw(const WCHAR *face, int height, int quality, COLORREF back)
{
    static const WCHAR text[] = L"Recycle Bin, My Computer 0123";
    HFONT font = CreateFontW(-height, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, quality, 0, face), old = SelectObject(dc, font);
    RECT all = {0, 0, W, H};
    SIZE size;
    SetBkColor(dc, back);
    SetTextColor(dc, RGB(255, 255, 255));
    ExtTextOutW(dc, 4, 4, ETO_OPAQUE, &all, text, lstrlenW(text), NULL);
    GetTextExtentPoint32W(dc, text, lstrlenW(text), &size);
    GdiFlush();
    DeleteObject(SelectObject(dc, old));
    return size;
}
int wmain(void)
{
    static const WCHAR *faces[] = {L"Tahoma", L"Arial", L"Trebuchet MS"};
    static DWORD black[W * H];
    BITMAPINFO info = {{sizeof(info.bmiHeader), W, -H, 1, 32}};
    int fail = 0, face, height, i, grey = 0;
    dc = CreateCompatibleDC(NULL);
    SelectObject(dc, CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&bits, NULL, 0));
    for (face = 0; face < 3; face++)
        for (height = 11; height <= 20; height += 3)
        {
            SIZE mono = draw(faces[face], height, NONANTIALIASED_QUALITY, 0), smooth = draw(faces[face], height, ANTIALIASED_QUALITY, 0);
            if (mono.cx != smooth.cx) fail = printf("FAIL %ls %d: smooth %ld, black and white %ld wide\n", faces[face], height, smooth.cx, mono.cx);
            memcpy(black, bits, sizeof(black));
            draw(faces[face], height, ANTIALIASED_QUALITY, RGB(0, 84, 227));
            for (i = 0; i < W * H; i++)
            {
                int level = black[i] & 255, green = bits[i] >> 8 & 255;
                int want = level == 255 ? 255 : level ? 84 + (255 - 84) * (level + 1) / 256 : 84;
                grey += level && level != 255;
                if (abs(green - want) > 1) { fail = printf("FAIL %ls %d: level %d gives %d, not %d\n", faces[face], height, level, green, want); break; }
            }
        }
    if (!grey) fail = printf("FAIL: no smooth text at all\n");
    puts(fail ? "FAIL" : "PASS");
    return fail != 0;
}
