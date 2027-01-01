/* TrackPopupMenuEx: the menu does not cover TPMPARAMS' rectangle.
 *   x86_64-w64-mingw32-gcc popup-exclude.c -o popup-exclude.exe -luser32 */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdio.h>

static RECT shown;
static void CALLBACK look( HWND w, UINT msg, UINT_PTR id, DWORD time )
{
    HWND menu = FindWindowA( "#32768", NULL );

    if (!menu || !IsWindowVisible( menu )) return;
    GetWindowRect( menu, &shown );
    KillTimer( w, id );
    EndMenu();
}

int main(void)
{
    HWND w = CreateWindowA( "static", "", WS_POPUP | WS_VISIBLE, 0, 0, 20, 20, 0, 0, 0, 0 );
    HMENU menu = CreatePopupMenu();
    RECT work, overlap;
    int i, failed = 0, cx, cy;
    TPMPARAMS params = { sizeof(params) };
    static const struct { const char *name; int x, y, corner; UINT flags; const char *side; } tests[] =
    {
        /* a button of 60x20 at x,y of the work area (negative: from its far edge); the anchor is
         * its lower left (0), lower right (1), upper left (2) or upper right corner (3) */
        { "room below", 100, 100, 0, TPM_VERTICAL, "below" },
        { "at the bottom", 100, -30, 0, TPM_VERTICAL, "above" },
        { "at the bottom, to the side", 100, -30, 0, TPM_HORIZONTAL, "right" },
        { "bottom aligned at the top", 100, 10, 2, TPM_VERTICAL | TPM_BOTTOMALIGN, "below" },
        { "right edge", -70, 100, 3, TPM_HORIZONTAL, "left" },
        { "right aligned", 300, -30, 1, TPM_HORIZONTAL | TPM_RIGHTALIGN, "left" },
        { "bottom right corner", -70, -30, 1, TPM_VERTICAL | TPM_RIGHTALIGN, "above" },
    };

    for (i = 0; i < 6; i++) AppendMenuA( menu, MF_STRING, i + 1, "An item of the menu" );
    SystemParametersInfoA( SPI_GETWORKAREA, 0, &work, 0 );
    SetForegroundWindow( w );
    for (i = 0; i < ARRAYSIZE(tests); i++)
    {
        int x = tests[i].x < 0 ? work.right + tests[i].x : work.left + tests[i].x;
        int y = tests[i].y < 0 ? work.bottom + tests[i].y : work.top + tests[i].y;
        const char *side;
        BOOL ok;

        SetRect( &params.rcExclude, x, y, x + 60, y + 20 );
        SetRectEmpty( &shown );
        SetTimer( w, 1, 50, look );
        TrackPopupMenuEx( menu, tests[i].flags, (tests[i].corner & 1) ? x + 60 : x, (tests[i].corner & 2) ? y : y + 20, w, &params );
        cx = shown.right - shown.left;
        cy = shown.bottom - shown.top;
        if (IntersectRect( &overlap, &shown, &params.rcExclude )) side = "covers it";
        else if (shown.top == y + 20) side = "below";
        else if (shown.bottom == y) side = "above";
        else if (shown.left == x + 60) side = "right";
        else if (shown.right == x) side = "left";
        else side = "elsewhere";
        ok = cx && !strcmp( side, tests[i].side ) && shown.left >= work.left && shown.top >= work.top &&
             shown.right <= work.right && shown.bottom <= work.bottom;
        if (!ok) failed++;
        printf( "%s %s: %s (%ld,%ld %dx%d)\n", ok ? "ok  " : "FAIL", tests[i].name, side, shown.left, shown.top, cx, cy );
    }
    printf( "%d failed\n", failed );
    return failed;
}
