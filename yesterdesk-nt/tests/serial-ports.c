/* serial-ports.c: the serial and parallel ports, as HARDWARE\DEVICEMAP and
 * QueryDosDevice have them; with a number of seconds, then again after each
 * WM_DEVICECHANGE that arrives within them. */
#include <windows.h>
#include <dbt.h>
#include <stdio.h>
#include <stdlib.h>

static void list( const char *path )
{
    char name[256], value[256], target[256];
    DWORD i, name_len, size;
    HKEY key;

    if (RegOpenKeyExA( HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &key )) return;
    for (i = 0; name_len = sizeof(name), size = sizeof(value),
         !RegEnumValueA( key, i, name, &name_len, NULL, NULL, (BYTE *)value, &size ); i++)
    {
        const char *dos = strrchr( value, '\\' ) ? strrchr( value, '\\' ) + 1 : value;
        if (!QueryDosDeviceA( dos, target, sizeof(target) )) sprintf( target, "error %lu", GetLastError() );
        printf( "  %s = %s, %s is %s\n", name, value, dos, target );
    }
    RegCloseKey( key );
}

static void list_all(void)
{
    list( "HARDWARE\\DEVICEMAP\\SERIALCOMM" );
    list( "HARDWARE\\DEVICEMAP\\PARALLEL PORTS" );
    fflush( stdout );
}

static LRESULT CALLBACK proc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    DEV_BROADCAST_PORT_W *port = (DEV_BROADCAST_PORT_W *)lp;

    if (msg == WM_DEVICECHANGE && wp == DBT_DEVNODES_CHANGED) { printf( "DBT_DEVNODES_CHANGED\n" ); list_all(); }
    else if (msg == WM_DEVICECHANGE && port && port->dbcp_devicetype == DBT_DEVTYP_PORT)
        printf( "%s %ls\n", wp == DBT_DEVICEARRIVAL ? "arrival" : "removal", port->dbcp_name );
    else return DefWindowProcW( hwnd, msg, wp, lp );
    return TRUE;
}

int main( int argc, char **argv )
{
    WNDCLASSW cls = { 0, proc, 0, 0, 0, 0, 0, 0, 0, L"serial-ports" };
    DWORD end = GetTickCount() + (argc > 1 ? atoi( argv[1] ) * 1000 : 0);
    MSG msg;

    list_all();
    if (argc < 2) return 0;
    RegisterClassW( &cls );
    CreateWindowW( L"serial-ports", L"", WS_OVERLAPPED, 0, 0, 10, 10, 0, 0, 0, 0 );
    SetTimer( 0, 0, 200, NULL );
    while ((int)(end - GetTickCount()) > 0 && GetMessageW( &msg, 0, 0, 0 )) DispatchMessageW( &msg );
    return 0;
}
