/* DrawThemeParentBackgroundEx: its flags and answers.
 *   x86_64-w64-mingw32-gcc parent-background-ex.c -o parent-background-ex.exe -luxtheme -lgdi32 -luser32 */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <uxtheme.h>
#include <stdio.h>

#define RED   RGB(255, 0, 0)
#define GREEN RGB(0, 255, 0)
#define BLUE  RGB(0, 0, 255)
#define NONE  RGB(1, 2, 3)

static BOOL erases, prints, brushes;
static int asked, failed;
static POINT origin;
static HBRUSH red, green, blue;

static LRESULT CALLBACK proc( HWND w, UINT msg, WPARAM wp, LPARAM lp )
{
    RECT all = { 0, 0, 500, 500 };

    if (msg == WM_ERASEBKGND || msg == WM_PRINTCLIENT) GetViewportOrgEx( (HDC)wp, &origin );
    if (msg == WM_ERASEBKGND && erases) { FillRect( (HDC)wp, &all, red ); return 1; }
    if (msg == WM_PRINTCLIENT && prints) { FillRect( (HDC)wp, &all, green ); return 0; }
    if (msg == WM_CTLCOLORSTATIC) { asked++; return brushes ? (LRESULT)blue : 0; }
    return DefWindowProcA( w, msg, wp, lp );
}

int main(void)
{
    static const struct { BOOL erases, prints, brushes; DWORD flags; HRESULT hr; COLORREF color; BOOL asked; } tests[] =
    {
        /* 0: S_OK only if the parent handled WM_PRINTCLIENT */
        { FALSE, FALSE, TRUE, 0, S_FALSE, NONE, FALSE },
        { TRUE, FALSE, TRUE, 0, S_FALSE, RED, FALSE },
        { FALSE, TRUE, TRUE, 0, S_OK, GREEN, FALSE },
        /* DTPB_USECTLCOLORSTATIC: the parent's brush, or COLOR_BTNFACE */
        { FALSE, FALSE, TRUE, DTPB_USECTLCOLORSTATIC, S_OK, BLUE, TRUE },
        { FALSE, FALSE, FALSE, DTPB_USECTLCOLORSTATIC, S_OK, CLR_INVALID, TRUE },
        { TRUE, FALSE, TRUE, DTPB_USECTLCOLORSTATIC, S_OK, BLUE, TRUE },
        { FALSE, TRUE, TRUE, DTPB_USECTLCOLORSTATIC, S_OK, GREEN, FALSE },
        /* DTPB_USEERASEBKGND: no WM_CTLCOLORSTATIC when the parent painted on WM_ERASEBKGND */
        { TRUE, FALSE, TRUE, DTPB_USECTLCOLORSTATIC | DTPB_USEERASEBKGND, S_OK, RED, FALSE },
        { FALSE, FALSE, TRUE, DTPB_USECTLCOLORSTATIC | DTPB_USEERASEBKGND, S_OK, BLUE, TRUE },
    };
    WNDCLASSA cls = { 0, proc, 0, 0, 0, 0, 0, 0, 0, "parent" };
    HWND parent, child;
    HDC dc = CreateCompatibleDC( 0 );
    HBITMAP bitmap = CreateBitmap( 100, 100, 1, 32, NULL );
    HBRUSH none = CreateSolidBrush( NONE );
    RECT all = { 0, 0, 100, 100 };
    int i;

    red = CreateSolidBrush( RED );
    green = CreateSolidBrush( GREEN );
    blue = CreateSolidBrush( BLUE );
    RegisterClassA( &cls );
    SelectObject( dc, bitmap );
    parent = CreateWindowA( "parent", "", WS_POPUP, 0, 0, 200, 200, 0, 0, 0, 0 );
    child = CreateWindowExA( WS_EX_CLIENTEDGE, "static", "", WS_CHILD | WS_VISIBLE, 30, 40, 50, 50, parent, 0, 0, 0 );

    for (i = 0; i < ARRAYSIZE(tests); i++)
    {
        HRESULT hr;
        COLORREF got, want = tests[i].color == CLR_INVALID ? GetSysColor( COLOR_BTNFACE ) : tests[i].color;
        BOOL ok;

        FillRect( dc, &all, none );
        erases = tests[i].erases;
        prints = tests[i].prints;
        brushes = tests[i].brushes;
        asked = 0;
        hr = DrawThemeParentBackgroundEx( child, dc, tests[i].flags, NULL );
        got = GetPixel( dc, 5, 5 );
        ok = hr == tests[i].hr && got == want && asked == tests[i].asked;
        if (!ok) failed++;
        printf( "%s erases %d prints %d brush %d flags %lx: %08lx %06lx asked %d\n", ok ? "ok  " : "FAIL", erases, prints,
                brushes, tests[i].flags, hr, got, asked );
    }
    /* a client DC has the child's client area at its origin, a window DC its window */
    DrawThemeParentBackgroundEx( child, dc, 0, NULL );
    printf( "%s client DC: the parent at %ld,%ld\n", origin.x == -32 && origin.y == -42 ? "ok  " : (failed++, "FAIL"), origin.x, origin.y );
    DrawThemeParentBackgroundEx( child, dc, DTPB_WINDOWDC, NULL );
    printf( "%s window DC: the parent at %ld,%ld\n", origin.x == -30 && origin.y == -40 ? "ok  " : (failed++, "FAIL"), origin.x, origin.y );
    printf( "%d failed\n", failed );
    return failed;
}
