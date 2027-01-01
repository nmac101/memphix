/* The network names of drive letters. N: is connected and Y: is only remembered
 * (run-mpr.sh prepares them), C: is local, Q: is free. */
#include "check.h"
#include <winnetwk.h>

int main(void)
{
    WCHAR buf[300], full[] = L"\\\\server\\share"; char bufA[300]; DWORD size, err, need;
    UNIVERSAL_NAME_INFOW *info = (void *)buf; REMOTE_NAME_INFOW *rinfo = (void *)buf;
    UNIVERSAL_NAME_INFOA *infoA = (void *)bufA;

    CHECK( GetDriveTypeW( L"N:\\" ) == DRIVE_REMOTE, "%u", GetDriveTypeW( L"N:\\" ) );

    /* WNetGetConnection */
#define CONN(name) (size = 300, memset( buf, 0, sizeof(buf) ), WNetGetConnectionW( name, buf, &size ))
#define CONNA(name) (size = 300, memset( bufA, 0, sizeof(bufA) ), WNetGetConnectionA( name, bufA, &size ))
    err = CONN( L"N:" );
    CHECK( !err && !wcscmp( buf, full ), "%lu %ls", err, buf );
    err = CONNA( "N:" );
    CHECK( !err && !strcmp( bufA, "\\\\server\\share" ), "%lu %s", err, bufA );
    size = 3; err = WNetGetConnectionW( L"N:", buf, &size );
    CHECK( err == ERROR_MORE_DATA && size == wcslen( full ) + 1, "%lu %lu", err, size );
    size = 0; err = WNetGetConnectionW( L"N:", NULL, &size );
    CHECK( err == ERROR_MORE_DATA && size == wcslen( full ) + 1, "%lu %lu", err, size );
    size = 3; err = WNetGetConnectionA( "N:", bufA, &size );
    CHECK( err == ERROR_MORE_DATA && size == wcslen( full ) + 1, "%lu %lu", err, size );
    {   /* a name too long for WNetGetConnectionA's own buffer */
        char big[600] = ""; size = sizeof(big); err = WNetGetConnectionA( "O:", big, &size );
        CHECK( !err && strlen( big ) == 410 && !strncmp( big, "\\\\server\\aaa", 12 ), "%lu %u", err, (unsigned)strlen( big ) );
    }
    err = CONN( L"C:" ); CHECK( err == ERROR_NOT_CONNECTED, "%lu", err );
    err = CONN( L"Q:" ); CHECK( err == ERROR_NOT_CONNECTED, "%lu", err );
    err = CONNA( "Q:" ); CHECK( err == ERROR_NOT_CONNECTED, "%lu", err );
    err = CONN( L"foo" ); CHECK( err == ERROR_BAD_DEVICE, "%lu", err );
    err = CONN( L"" ); CHECK( err == ERROR_BAD_DEVICE, "%lu", err );
    err = CONN( L"Y:" ); CHECK( err == ERROR_CONNECTION_UNAVAIL, "%lu", err );
    CHECK( GetLastError() == err, "%lu", GetLastError() );
    err = CONNA( "Y:" ); CHECK( err == ERROR_CONNECTION_UNAVAIL, "%lu", err );

    /* WNetGetUniversalName */
#define UNIV(name) (size = sizeof(buf), WNetGetUniversalNameW( name, UNIVERSAL_NAME_INFO_LEVEL, buf, &size ))
#define UNIVA(name) (size = sizeof(bufA), WNetGetUniversalNameA( name, UNIVERSAL_NAME_INFO_LEVEL, bufA, &size ))
    err = UNIV( L"N:\\dir\\a.txt" );
    CHECK( !err && !wcscmp( info->lpUniversalName, L"\\\\server\\share\\dir\\a.txt" ), "%lu", err );
    size = sizeof(buf); err = WNetGetUniversalNameW( L"N:\\dir", REMOTE_NAME_INFO_LEVEL, buf, &size );
    CHECK( !err && !wcscmp( rinfo->lpUniversalName, L"\\\\server\\share\\dir" ) && !wcscmp( rinfo->lpConnectionName, full )
           && !wcscmp( rinfo->lpRemainingPath, L"\\dir" ), "%lu", err );
    size = 0; err = WNetGetUniversalNameW( L"N:\\dir", UNIVERSAL_NAME_INFO_LEVEL, NULL, &size );
    need = size; CHECK( err == ERROR_MORE_DATA && need, "%lu %lu", err, size );
    size = need - 1; err = WNetGetUniversalNameW( L"N:\\dir", UNIVERSAL_NAME_INFO_LEVEL, buf, &size );
    CHECK( err == ERROR_MORE_DATA && size == need, "%lu %lu", err, size );
    err = WNetGetUniversalNameW( L"N:\\dir", UNIVERSAL_NAME_INFO_LEVEL, buf, &size ); CHECK( !err, "%lu", err );
    err = UNIVA( "N:\\dir" );
    CHECK( !err && !strcmp( infoA->lpUniversalName, "\\\\server\\share\\dir" ), "%lu", err );
    err = UNIV( L"C:\\windows" ); CHECK( err == ERROR_NOT_CONNECTED, "%lu", err );
    err = UNIV( L"Q:\\x" ); CHECK( err == ERROR_NOT_CONNECTED, "%lu", err );
    err = UNIV( L"Y:\\x" ); CHECK( err == ERROR_CONNECTION_UNAVAIL, "%lu", err );
    err = UNIVA( "Y:\\x" ); CHECK( err == ERROR_CONNECTION_UNAVAIL, "%lu", err );
    err = UNIV( L"foo" ); CHECK( err == ERROR_BAD_DEVICE, "%lu", err );
    err = UNIV( L"" ); CHECK( err == ERROR_BAD_DEVICE, "%lu", err );
    err = UNIVA( "foo" ); CHECK( err == ERROR_BAD_DEVICE, "%lu", err );
    size = sizeof(buf); err = WNetGetUniversalNameW( L"N:\\", 3, buf, &size ); CHECK( err, "%lu", err );

    /* XP's shell: 0 connected, 1 disconnected */
    {
        DWORD (WINAPI *get3)(LPCWSTR,LPCWSTR,DWORD,void *,DWORD *) = PROC( "mpr", "WNetGetConnection3W" );
        DWORD state = 9;
        size = 4; err = get3( L"Y:", NULL, 1, &state, &size ); CHECK( !err && state == 1, "%lu %lu", err, state );
        size = 4; err = get3( L"C:", NULL, 1, &state, &size ); CHECK( err == ERROR_NOT_CONNECTED, "%lu", err );
    }
    DONE( "mpr" );
}
