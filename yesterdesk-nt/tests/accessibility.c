/* accessibility.c: the accessibility settings of SystemParametersInfo.
 *   accessibility get                 print them
 *   accessibility set FLAGS           set all four (with SPIF_UPDATEINIFILE), print them
 *   accessibility session             set StickyKeys without SPIF_UPDATEINIFILE
 *   accessibility bad                 what has to fail
 *   accessibility keys SECONDS        a window that prints the characters it gets */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static FILTERKEYS f = { sizeof(f) };
static MOUSEKEYS m = { sizeof(m) };
static STICKYKEYS s = { sizeof(s) };
static TOGGLEKEYS t = { sizeof(t) };

static void show(void)
{
    BOOL ok = SystemParametersInfoA( SPI_GETFILTERKEYS, sizeof(f), &f, 0 ) && SystemParametersInfoW( SPI_GETMOUSEKEYS, sizeof(m), &m, 0 ) &&
              SystemParametersInfoA( SPI_GETSTICKYKEYS, sizeof(s), &s, 0 ) && SystemParametersInfoW( SPI_GETTOGGLEKEYS, sizeof(t), &t, 0 );
    printf( "%d filter %lu wait %lu delay %lu repeat %lu bounce %lu; mouse %lu max %lu time %lu ctrl %lu; sticky %lu; toggle %lu\n", ok,
            f.dwFlags, f.iWaitMSec, f.iDelayMSec, f.iRepeatMSec, f.iBounceMSec, m.dwFlags, m.iMaxSpeed, m.iTimeToMaxSpeed, m.iCtrlSpeed, s.dwFlags, t.dwFlags );
}

static LRESULT CALLBACK proc( HWND w, UINT msg, WPARAM wp, LPARAM lp )
{
    if (msg == WM_CHAR || msg == WM_SYSCHAR) { printf( "%s %02x '%c'\n", msg == WM_CHAR ? "char" : "syschar", (int)wp, wp < 32 ? '^' : (int)wp ); fflush( stdout ); return 0; }
    return DefWindowProcA( w, msg, wp, lp );
}

static void try( const char *what, UINT action, void *ptr )
{
    SetLastError( 0 );
    printf( "%s: %d", what, SystemParametersInfoA( action, 0, ptr, 0 ) );
    printf( " error %lu\n", GetLastError() );
}

int main( int argc, char **argv )
{
    const char *what = argc > 1 ? argv[1] : "get";

    show();
    if (!strcmp( what, "set" ))
    {
        DWORD on = atoi( argv[2] );
        f.dwFlags |= on; f.iWaitMSec = 300; f.iDelayMSec = 700; f.iRepeatMSec = 200;
        m.dwFlags |= on | MKF_LEFTBUTTONDOWN; m.iMaxSpeed = 120; m.iTimeToMaxSpeed = 2000; m.iCtrlSpeed = 4;
        s.dwFlags |= on; t.dwFlags |= on;
        printf( "%d", SystemParametersInfoA( SPI_SETFILTERKEYS, sizeof(f), &f, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE ) );
        printf( "%d", SystemParametersInfoW( SPI_SETMOUSEKEYS, sizeof(m), &m, SPIF_UPDATEINIFILE ) );
        printf( "%d", SystemParametersInfoA( SPI_SETSTICKYKEYS, sizeof(s), &s, SPIF_UPDATEINIFILE ) );
        printf( "%d\n", SystemParametersInfoW( SPI_SETTOGGLEKEYS, sizeof(t), &t, SPIF_UPDATEINIFILE ) );
        show();
    }
    if (!strcmp( what, "session" )) { s.dwFlags ^= SKF_STICKYKEYSON; try( "session", SPI_SETSTICKYKEYS, &s ); show(); }
    if (!strcmp( what, "bad" ))
    {
        f.iWaitMSec = 20001; try( "wait 20001", SPI_SETFILTERKEYS, &f );
        m.iMaxSpeed = 5; try( "max speed 5", SPI_SETMOUSEKEYS, &m );
        s.cbSize = 4; try( "size 4", SPI_SETSTICKYKEYS, &s ); s.cbSize = sizeof(s);
        try( "no pointer", SPI_SETTOGGLEKEYS, NULL );
        show();
    }
    if (!strcmp( what, "keys" ))
    {
        WNDCLASSA c = { 0, proc, 0, 0, 0, 0, 0, 0, 0, "keys" };
        MSG msg;
        RegisterClassA( &c );
        SetTimer( CreateWindowA( "keys", "keys", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, 0, 0, 0, 0 ), 1, atoi( argv[2] ) * 1000, 0 );
        while (GetMessageA( &msg, 0, 0, 0 ) && msg.message != WM_TIMER) { TranslateMessage( &msg ); DispatchMessageA( &msg ); }
    }
    return 0;
}
