/* GetDurationFormat and GetDurationFormatEx, with the examples of their documentation.
 *   x86_64-w64-mingw32-gcc -municode duration-format.c -o duration-format.exe */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdio.h>

typedef int (WINAPI *format_ex)( LPCWSTR, DWORD, const SYSTEMTIME *, ULONGLONG, LPCWSTR, LPWSTR, int );
typedef int (WINAPI *format_lcid)( LCID, DWORD, const SYSTEMTIME *, ULONGLONG, LPCWSTR, LPWSTR, int );
static format_ex pEx;
static format_lcid pLcid;
static int failed;

static void check( BOOL ok, const char *what, long a, long b )
{
    if (!ok) failed++;
    printf( "%s %s (%ld %ld)\n", ok ? "ok  " : "FAIL", what, a, b );
}

static void format( const SYSTEMTIME *time, ULONGLONG duration, const WCHAR *fmt, const WCHAR *want )
{
    WCHAR buffer[100] = L"";
    int i, len = lstrlenW( want ) + 1, size, ret;
    BOOL ok;

    for (i = 0; i < 2; i++)
    {
        if (i && !pEx) { failed++; puts( "FAIL no GetDurationFormatEx" ); return; }
        size = i ? pEx( L"en-US", 0, time, duration, fmt, NULL, 0 ) : pLcid( 0x409, 0, time, duration, fmt, NULL, 0 );
        ret = i ? pEx( L"en-US", 0, time, duration, fmt, buffer, 100 ) : pLcid( 0x409, 0, time, duration, fmt, buffer, 100 );
        ok = size == len && ret == len && !lstrcmpW( buffer, want );
        if (!ok) failed++;
        wprintf( L"%ls %ls: %ls (%d %d)\n", ok ? L"ok  " : L"FAIL", fmt ? fmt : L"(the locale's)", buffer, size, ret );
    }
}

int main(void)
{
    SYSTEMTIME a = { 0, 0, 0, 14, 2, 45, 12, 247 }, b = { 0, 0, 0, 0, 0, 0, 345, 0 }, max = { 1, 1, 1, 65535, 65535, 65535, 65535, 65535 };
    HMODULE k = GetModuleHandleA( "kernel32" );
    WCHAR buffer[10];
    int ret;

    pEx = (void *)GetProcAddress( k, "GetDurationFormatEx" );
    pLcid = (void *)GetProcAddress( k, "GetDurationFormat" );

    format( &a, 0, L"d:hh:mm:ss", L"14:02:45:12" );
    format( &a, 0, L"hh:mm:ss:ff", L"338:45:12:24" );
    format( &a, 0, L"hh:mm:ss:fff", L"338:45:12:247" );
    format( &a, 0, L"h' h 'mm' m 'ss' s'", L"338 h 45 m 12 s" );
    format( &b, 0, L"hh:mm:ss", L"00:05:45" );
    format( &b, 0, L"h:mm:ss", L"0:05:45" );
    format( &b, 0, L"mm:ss", L"05:45" );
    format( &b, 0, L"m:ss", L"5:45" );
    format( &b, 0, L"mm' m 'ss' s'", L"05 m 45 s" );
    format( &b, 0, L"ss", L"345" );
    format( &b, 0, L"ss' seconds'", L"345 seconds" );
    format( NULL, 51234567, L"s.fff", L"5.123" );
    format( NULL, 51234567, L"s.ffffff", L"5.123456" );
    format( NULL, 51234567, L"s.fffffffff", L"5.123456700" );
    format( NULL, 51234567, L"fff 'ms'", L"5123 ms" );
    format( NULL, 51234567, L"ffffff 'microseconds'", L"5123456 microseconds" );
    format( NULL, 51234567, L"fffffffff 'ns'", L"5123456700 ns" );
    format( &a, 1, L"H", L"338" );                       /* the SYSTEMTIME goes first */
    format( NULL, 0, L"m:ss", L"0:00" );
    format( NULL, 0, L"'it''s' s", L"it's 0" );
    format( NULL, 0, L"", L"" );
    format( NULL, ~(ULONGLONG)0, L"fffffffff", L"18446744073709551615" L"00" );
    GetLocaleInfoW( 0x409, LOCALE_SDURATION, buffer, 10 );
    format( NULL, 37230000000ull, NULL, buffer[1] == 'h' ? L"01:02:03" : L"1:02:03" );
    pLcid( 0x409, 0, &max, 0, L"fffffffff", NULL, 0 );

    SetLastError( 0 );
    buffer[5] = 'x';
    ret = pLcid( 0x409, 0, &a, 0, L"h:mm", buffer, 5 );
    check( !ret && GetLastError() == ERROR_INSUFFICIENT_BUFFER && buffer[5] == 'x', "short buffer", ret, GetLastError() );
    SetLastError( 0 );
    ret = pLcid( 0x409, LOCALE_NOUSEROVERRIDE, &a, 0, L"h:mm", buffer, 10 );
    check( !ret && GetLastError() == ERROR_INVALID_PARAMETER, "flags with a format", ret, GetLastError() );
    SetLastError( 0 );
    ret = pLcid( 0x409, 0, &a, 0, L"h:mm", buffer, -1 );
    check( !ret && GetLastError() == ERROR_INVALID_PARAMETER, "negative size", ret, GetLastError() );
    SetLastError( 0 );
    ret = pLcid( 0x409, 0, &a, 0, L"h:mm", NULL, 10 );
    check( !ret && GetLastError() == ERROR_INSUFFICIENT_BUFFER, "no buffer", ret, GetLastError() );
    printf( "%d failed\n", failed );
    return failed;
}
