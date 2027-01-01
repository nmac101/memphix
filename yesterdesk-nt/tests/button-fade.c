/* Windows 7's buttons fade between their states. Prints the colour at a place of a
 * button over time, and the WM_PAINTs it gets while nothing happens.
 *   button-fade            (in a Windows 7 session with a themed desktop)
 * Needs Common Controls 6, which it asks for with an activation context. */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <stdio.h>

static WNDPROC old, old_bar;
static int paints, bars, failed;

static LRESULT CALLBACK count_proc( HWND w, UINT msg, WPARAM wp, LPARAM lp )
{
    if (msg == WM_PAINT) paints++;
    return CallWindowProcW( old, w, msg, wp, lp );
}

static LRESULT CALLBACK count_bar( HWND w, UINT msg, WPARAM wp, LPARAM lp )
{
    if (msg == WM_PAINT || msg == WM_TIMER) bars++;
    return CallWindowProcW( old_bar, w, msg, wp, lp );
}

static void pump( DWORD ms )
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    int left;

    while ((left = end - GetTickCount()) > 0)
    {
        MsgWaitForMultipleObjects( 0, NULL, FALSE, left, QS_ALLINPUT );
        while (PeekMessageW( &msg, 0, 0, 0, PM_REMOVE )) DispatchMessageW( &msg );
    }
}

static DWORD look( HWND w )
{
    HDC dc = GetDC( w );
    DWORD c = GetPixel( dc, 8, 7 );
    ReleaseDC( w, dc );
    return RGB( GetBValue( c ), GetGValue( c ), GetRValue( c ) );
}

/* samples for ms and counts the colours between the first and the last */
static int film( HWND w, const char *what, DWORD ms )
{
    DWORD end = GetTickCount() + ms, c, last = -1;
    int n = 0;

    paints = 0;
    printf( "%-28s", what );
    while ((int)(end - GetTickCount()) > 0)
    {
        if ((c = look( w )) != last) { if (n++ < 12) printf( " %06lx", c ); last = c; }
        pump( 10 );
    }
    printf( "%s  %d colours, %d WM_PAINT\n", n > 12 ? " ..." : "", n, paints );
    return n;
}

static void check( BOOL ok, const char *what ) { if (!ok) failed++; printf( "%s %s\n", ok ? "ok  " : "FAIL", what ); }

int main(void)
{
    static const char manifest[] = "<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'><dependency><dependentAssembly>"
        "<assemblyIdentity type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'/>"
        "</dependentAssembly></dependency></assembly>";
    char path[MAX_PATH];
    ACTCTXA ctx = { sizeof(ctx) };
    ULONG_PTR cookie;
    HWND top, button, def, box, bar, list;
    DWORD written, from, to;
    HANDLE file;
    BOOL on = TRUE;
    int n;

    setvbuf( stdout, NULL, _IONBF, 0 );
    GetTempPathA( sizeof(path), path );
    strcat( path, "button-fade.manifest" );
    file = CreateFileA( path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, 0 );
    WriteFile( file, manifest, sizeof(manifest) - 1, &written, NULL );
    CloseHandle( file );
    ctx.lpSource = path;
    ActivateActCtx( CreateActCtxA( &ctx ), &cookie );
    DeleteFileA( path );
    LoadLibraryA( "comctl32.dll" );

    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)TRUE, 0 );
    SetCursorPos( 900, 700 );
    top = CreateWindowW( L"#32770", L"", WS_POPUP | WS_VISIBLE, 50, 50, 300, 200, 0, 0, 0, 0 );
    button = CreateWindowW( L"Button", L"", WS_CHILD | WS_VISIBLE, 10, 10, 80, 24, top, 0, 0, 0 );
    old = (WNDPROC)SetWindowLongPtrW( button, GWLP_WNDPROC, (LONG_PTR)count_proc );
    SetForegroundWindow( top );
    SetFocus( top );
    pump( 300 );
    check( GetWindowTheme( button ) != NULL, "the button is themed" );

    n = film( button, "at rest", 400 );
    check( n == 1 && !paints, "nothing runs while nothing changes" );
    from = look( button );
    SetCursorPos( 80, 75 );
    n = film( button, "normal to hot", 400 );
    to = look( button );
    check( n >= 4 && from != to, "fades to hot" );
    n = film( button, "hot", 300 );
    check( n == 1 && !paints, "nothing runs while it is hot" );
    SetCursorPos( 900, 700 );
    n = film( button, "hot to normal", 1200 );
    check( n >= 4 && look( button ) == from, "fades back" );
    SendMessageW( button, BM_SETSTATE, TRUE, 0 );
    film( button, "normal to pressed", 300 );
    SendMessageW( button, BM_SETSTATE, FALSE, 0 );
    film( button, "pressed to normal", 500 );
    EnableWindow( button, FALSE );
    film( button, "normal to disabled", 300 );
    EnableWindow( button, TRUE );
    film( button, "disabled to normal", 500 );

    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)FALSE, 0 );
    SetCursorPos( 80, 75 );
    n = film( button, "animations off: to hot", 300 );
    check( n == 2 && look( button ) == to, "without animations it changes at once" );
    SetCursorPos( 900, 700 );
    pump( 100 );

    box = CreateWindowW( L"Button", L"x", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 10, 40, 80, 20, top, 0, 0, 0 );
    SetWindowLongPtrW( box, GWLP_WNDPROC, (LONG_PTR)count_proc );
    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)TRUE, 0 );
    pump( 100 );
    SetCursorPos( 66, 100 );
    n = film( box, "check box to hot", 400 );
    check( paints > 3, "a check box fades" );
    SetCursorPos( 900, 700 );
    pump( 400 );
    list = CreateWindowW( L"ComboBox", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 120, 10, 100, 120, top, 0, 0, 0 );
    SendMessageW( list, CB_ADDSTRING, 0, (LPARAM)L"one" );
    SendMessageW( list, CB_SETCURSEL, 0, 0 );
    pump( 300 );
    SetCursorPos( 200, 72 );
    n = film( list, "drop-down list to hot", 400 );
    check( n >= 4, "a drop-down list fades" );
    SetCursorPos( 900, 700 );
    film( list, "drop-down list to normal", 900 );
    n = film( list, "drop-down list at rest", 300 );
    check( n == 1, "and comes to rest" );
    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)FALSE, 0 );
    def = CreateWindowW( L"Button", L"", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 10, 70, 80, 24, top, 0, 0, 0 );
    SetWindowLongPtrW( def, GWLP_WNDPROC, (LONG_PTR)count_proc );
    pump( 100 );
    n = film( def, "default, animations off", 1200 );
    check( n == 1 && !paints, "the default button does not pulse without animations" );
    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)TRUE, 0 );
    InvalidateRect( def, NULL, FALSE );
    n = film( def, "default, two seconds", 2300 );
    check( n > 15, "the default button pulses" );
    {
        FILETIME t, k0, u0, k1, u1;
        GetProcessTimes( GetCurrentProcess(), &t, &t, &k0, &u0 );
        pump( 4000 );
        GetProcessTimes( GetCurrentProcess(), &t, &t, &k1, &u1 );
        printf( "4 seconds of pulse: %ld ms of processor time in this process\n", (long)(k1.dwLowDateTime - k0.dwLowDateTime + u1.dwLowDateTime - u0.dwLowDateTime) / 10000 );
    }
    bar = CreateWindowW( L"msctls_progress32", L"", WS_CHILD | WS_VISIBLE, 10, 130, 100, 16, top, 0, 0, 0 );
    SendMessageW( bar, PBM_SETPOS, 60, 0 );
    old_bar = (WNDPROC)SetWindowLongPtrW( bar, GWLP_WNDPROC, (LONG_PTR)count_bar );
    pump( 300 );
    bars = 0; pump( 500 );
    check( bars > 5, "the progress bar glows" );
    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)FALSE, 0 );
    pump( 100 );
    bars = 0; pump( 500 );
    check( !bars, "and does not without animations" );
    SystemParametersInfoW( SPI_SETCLIENTAREAANIMATION, 0, (void *)TRUE, 0 );
    InvalidateRect( bar, NULL, FALSE );
    pump( 100 );
    ShowWindow( top, SW_HIDE );
    pump( 1100 );
    film( def, "hidden", 500 );
    bars = 0; pump( 300 );
    check( !paints && !bars, "nothing runs while the window is hidden" );
    DestroyWindow( top );
    printf( "%d failed\n", failed );
    return failed != 0;
}
