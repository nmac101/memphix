/* DrawThemeTextEx with DTT_COMPOSITED (text with antialiased alpha) and DTT_COLORPROP.
 *   x86_64-w64-mingw32-gcc composited-text.c -o composited-text.exe -luxtheme -lgdi32 -luser32 */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdio.h>

static int failed;
static void check( BOOL ok, const char *what, long a, long b )
{
    if (!ok) failed++;
    printf( "%s %s (%ld %ld)\n", ok ? "ok  " : "FAIL", what, a, b );
}

int main(void)
{
    BITMAPINFO info = { { sizeof(info.bmiHeader), 200, -50, 1, 32 } };
    HWND w = CreateWindowA( "static", "", WS_POPUP, 0, 0, 10, 10, 0, 0, 0, 0 );
    HTHEME theme = OpenThemeData( w, L"Window" ), button = OpenThemeData( w, L"Button" );
    HDC dc = CreateCompatibleDC( 0 );
    static const COLORREF colors[] = { RGB(0, 0, 0), RGB(255, 255, 255), RGB(200, 100, 0) };
    DWORD *bits;
    RECT rect = { 10, 10, 190, 40 }, tiny = { 10, 10, 14, 12 }, calc = { 10, 10, 12, 12 };
    int i, j;
    DTTOPTS opts = { sizeof(opts) };
    COLORREF want;
    LOGFONTW font;

    SystemParametersInfoA( SPI_SETFONTSMOOTHING, TRUE, NULL, 0 );
    SystemParametersInfoA( SPI_SETFONTSMOOTHINGTYPE, 0, (void *)FE_FONTSMOOTHINGSTANDARD, 0 );
    SelectObject( dc, CreateDIBSection( dc, &info, 0, (void **)&bits, NULL, 0 ) );
    check( theme != NULL, "theme", 0, 0 );
    /* the part has no font of its own; at this size Wine's Tahoma has no bitmaps */
    printf( "theme font: %08lx\n", GetThemeFont( theme, dc, 0, 0, TMT_FONT, &font ) );
    SelectObject( dc, CreateFontA( -21, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Tahoma" ) );
    for (j = 0; j < 3; j++)
    {
        int solid = 0, edge = 0, wrong = 0, clear = 0;

        memset( bits, 0, 200 * 50 * 4 );
        opts.dwFlags = DTT_COMPOSITED | DTT_TEXTCOLOR;
        opts.crText = colors[j];
        DrawThemeTextEx( theme, dc, 0, 0, L"Hamburgefonts", -1, DT_SINGLELINE | DT_LEFT, &rect, &opts );
        GdiFlush();
        for (i = 0; i < 200 * 50; i++)
        {
            int alpha = bits[i] >> 24, r = bits[i] >> 16 & 255, g = bits[i] >> 8 & 255, b = bits[i] & 255;

            if (!alpha) clear++;
            else if (alpha == 255) solid++;
            else edge++;
            /* the surface is premultiplied: each part is the text's colour times alpha */
            if (abs( r - GetRValue( colors[j] ) * alpha / 255 ) > 2 || abs( g - GetGValue( colors[j] ) * alpha / 255 ) > 2 ||
                abs( b - GetBValue( colors[j] ) * alpha / 255 ) > 2) wrong++;
        }
        printf( "colour %06lx: %d opaque, %d partly, %d clear, %d not premultiplied\n", colors[j], solid, edge, clear, wrong );
        check( solid + edge > 200, "the text is there", solid, edge );
        check( edge > 0, "its edges have alpha", edge, 0 );
        check( !wrong, "colours are premultiplied", wrong, 0 );
    }
    /* DT_NOCLIP draws outside the rectangle */
    memset( bits, 0, 200 * 50 * 4 );
    DrawThemeTextEx( theme, dc, 0, 0, L"Hamburgefonts", -1, DT_SINGLELINE | DT_LEFT | DT_NOCLIP, &tiny, &opts );
    GdiFlush();
    for (i = j = 0; i < 200 * 50; i++) if (i % 200 > 20 && bits[i] >> 24) j++;
    check( j > 100, "DT_NOCLIP", j, 0 );
    DrawThemeTextEx( theme, dc, 0, 0, L"Hamburgefonts", -1, DT_SINGLELINE | DT_LEFT | DT_CALCRECT, &calc, &opts );
    check( calc.right > 50, "DT_CALCRECT", calc.right, calc.bottom );

    /* DTT_COLORPROP: another colour of the part goes before crText */
    memset( bits, 0xff, 200 * 50 * 4 );
    GetThemeColor( button, BP_PUSHBUTTON, PBS_DISABLED, TMT_TEXTCOLOR, &want );
    opts.dwFlags = DTT_TEXTCOLOR | DTT_COLORPROP;
    opts.crText = RGB(255, 0, 0);
    opts.iColorPropId = TMT_TEXTCOLOR;
    DrawThemeTextEx( button, dc, BP_PUSHBUTTON, PBS_DISABLED, L"IIIIIIII", -1, DT_SINGLELINE | DT_LEFT, &rect, &opts );
    GdiFlush();
    for (i = j = 0; i < 200 * 50; i++) if ((bits[i] & 0xff0000) == 0xff0000 && (bits[i] & 0xffff) != 0xffff) j++;
    check( !j, "DTT_COLORPROP: pixels in crText's red", j, want );
    printf( "%d failed\n", failed );
    return failed;
}
