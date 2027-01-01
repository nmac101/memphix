/* Devices, displays, routes, multimedia files. */
#include "check.h"
#include <initguid.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <devguid.h>
#include <mmsystem.h>
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>

/* a device that no other call of this process has named yet */
static void locate(void)
{
    HKEY root, a, b, c; WCHAR n1[100], n2[200], n3[200], id[400]; DWORD i, j, k; DEVINST inst; CONFIGRET ret;
    RegOpenKeyW( HKEY_LOCAL_MACHINE, L"System\\CurrentControlSet\\Enum", &root );
    for (i = 0; !RegEnumKeyW( root, i, n1, 100 ); i++)
    for (RegOpenKeyW( root, n1, &a ), j = 0; !RegEnumKeyW( a, j, n2, 200 ); j++)
    for (RegOpenKeyW( a, n2, &b ), k = 0; !RegEnumKeyW( b, k, n3, 200 ); k++)
    {
        RegOpenKeyW( b, n3, &c );
        if (RegQueryValueExW( c, L"ClassGUID", NULL, NULL, NULL, NULL )) continue;
        swprintf( id, 400, L"%ls\\%ls\\%ls", n1, n2, n3 );
        ret = CM_Locate_DevNodeW( &inst, id, CM_LOCATE_DEVNODE_NORMAL );
        CHECK( !ret, "locate %ls: %lu", id, ret );
        return;
    }
    CHECK( 0, "no device in the registry" );
}

static void devices(void)
{
    HDEVINFO set = SetupDiCreateDeviceInfoList( NULL, NULL ); SP_DEVINFO_DATA dev = { sizeof(dev) };
    ULONG status = 7, problem = 7; CONFIGRET ret; HICON icon = NULL; int index = -1;

    /* written to the registry, but no such device is there */
    CHECK( SetupDiCreateDeviceInfoW( set, L"ROOT\\CHECKTEST\\0000", &GUID_DEVCLASS_SYSTEM, NULL, NULL, 0, &dev ), "%#lx", GetLastError() );
    SetupDiRegisterDeviceInfo( set, &dev, 0, NULL, NULL, NULL );
    ret = CM_Get_DevNode_Status( &status, &problem, dev.DevInst, 0 );
    printf( "registered root device: ret %lu status %#lx problem %lu\n", ret, status, problem );
    SetupDiRemoveDevice( set, &dev );
    ret = CM_Get_DevNode_Status( &status, &problem, dev.DevInst, 0 );
    CHECK( ret == CR_NO_SUCH_DEVNODE, "removed device: %lu %#lx", ret, status );
    SetupDiDestroyDeviceInfoList( set );
    {   /* what is there is started */
        set = SetupDiGetClassDevsW( NULL, NULL, NULL, DIGCF_ALLCLASSES | DIGCF_PRESENT );
        for (int i = 0; SetupDiEnumDeviceInfo( set, i, &dev ); i++)
        {
            ret = CM_Get_DevNode_Status( &status, &problem, dev.DevInst, 0 );
            CHECK( !ret && (status & DN_STARTED), "present device %d: %lu %#lx", i, ret, status );
        }
        SetupDiDestroyDeviceInfoList( set );
    }
    CHECK( SetupDiLoadClassIcon( &GUID_DEVCLASS_MOUSE, &icon, NULL ) && icon, "%#lx", GetLastError() );
    CHECK( SetupDiLoadClassIcon( &GUID_DEVCLASS_MOUSE, NULL, NULL ), "%#lx", GetLastError() );
    CHECK( SetupDiLoadClassIcon( &GUID_DEVCLASS_MOUSE, &icon, &index ) && icon && index >= 0, "%#lx %d", GetLastError(), index );
    CHECK( index == 5, "mouse %d", index );
    CHECK( SetupDiGetClassBitmapIndex( &GUID_DEVCLASS_KEYBOARD, &index ) && index == 6, "%d", index );
    SetLastError( 0 );
    CHECK( !SetupDiGetClassBitmapIndex( NULL, &index ) && GetLastError() == ERROR_NO_DEVICE_ICON && index == 18, "%d %#lx", index, GetLastError() );
}

static void display(void)
{
    UINT32 np = 0, nm = 0; DISPLAYCONFIG_PATH_INFO *p; DISPLAYCONFIG_MODE_INFO *m; LONG r;
    static const UINT32 bad[] = { 0, SDC_APPLY, SDC_VALIDATE, SDC_TOPOLOGY_CLONE, SDC_APPLY | SDC_VALIDATE | SDC_TOPOLOGY_EXTEND,
        SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_TOPOLOGY_EXTEND, SDC_VALIDATE | SDC_NO_OPTIMIZATION | SDC_TOPOLOGY_EXTEND,
        SDC_APPLY | SDC_TOPOLOGY_EXTEND | SDC_SAVE_TO_DATABASE, SDC_APPLY | SDC_TOPOLOGY_EXTEND | SDC_FORCE_MODE_ENUMERATION,
        SDC_APPLY | SDC_TOPOLOGY_EXTEND | SDC_ALLOW_PATH_ORDER_CHANGES };
    static const UINT32 bad2[] = { SDC_USE_SUPPLIED_DISPLAY_CONFIG, SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_APPLY | SDC_VALIDATE,
        SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_VALIDATE | SDC_TOPOLOGY_INTERNAL,
        SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_VALIDATE | SDC_PATH_PERSIST_IF_REQUIRED, SDC_APPLY | SDC_TOPOLOGY_EXTEND };
    unsigned i;
    for (i = 0; i < ARRAYSIZE(bad); i++)
    { r = SetDisplayConfig( 0, NULL, 0, NULL, bad[i] ); CHECK( r == ERROR_INVALID_PARAMETER, "flags %#x: %ld", bad[i], r ); }
    r = SetDisplayConfig( 0, NULL, 0, NULL, SDC_VALIDATE | SDC_USE_SUPPLIED_DISPLAY_CONFIG );
    CHECK( r == ERROR_INVALID_PARAMETER, "supplied nothing: %ld", r );
    r = SetDisplayConfig( 0, NULL, 0, NULL, SDC_VALIDATE | SDC_TOPOLOGY_EXTEND ); CHECK( !r, "%ld", r );
    r = SetDisplayConfig( 0, NULL, 0, NULL, SDC_APPLY | SDC_USE_DATABASE_CURRENT ); CHECK( !r, "%ld", r );

    r = GetDisplayConfigBufferSizes( QDC_ONLY_ACTIVE_PATHS, &np, &nm ); CHECK( !r, "%ld", r );
    p = calloc( np + 1, sizeof(*p) ); m = calloc( nm + 1, sizeof(*m) );
    r = QueryDisplayConfig( QDC_ONLY_ACTIVE_PATHS, &np, p, &nm, m, NULL ); CHECK( !r && np, "%ld %u", r, np );
    for (i = 0; i < ARRAYSIZE(bad2); i++)
    { r = SetDisplayConfig( np, p, nm, m, bad2[i] ); CHECK( r == ERROR_INVALID_PARAMETER, "flags %#x: %ld", bad2[i], r ); }
    r = SetDisplayConfig( np, p, nm, m, SDC_VALIDATE | SDC_USE_SUPPLIED_DISPLAY_CONFIG ); CHECK( !r, "%ld", r );
    r = SetDisplayConfig( np, p, nm, m, SDC_VALIDATE | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_ALLOW_CHANGES ); CHECK( !r, "%ld", r );
    r = SetDisplayConfig( np, p, nm, m, SDC_APPLY | SDC_USE_SUPPLIED_DISPLAY_CONFIG | SDC_SAVE_TO_DATABASE ); CHECK( !r, "%ld", r );
    for (i = 0; i < np; i++) p[i].sourceInfo.modeInfoIdx = p[i].targetInfo.modeInfoIdx = DISPLAYCONFIG_PATH_MODE_IDX_INVALID;
    r = SetDisplayConfig( np, p, 0, NULL, SDC_VALIDATE | SDC_USE_SUPPLIED_DISPLAY_CONFIG ); CHECK( !r, "paths alone: %ld", r );
}

static void routes(void)
{
    MIB_IPFORWARD_ROW2 f; MIB_UNICASTIPADDRESS_ROW u; UINT8 len = 9; ULONG i, mask;
    VOID (WINAPI *initf)(MIB_IPFORWARD_ROW2 *) = PROC( "iphlpapi", "InitializeIpForwardEntry" );
    VOID (WINAPI *initu)(MIB_UNICASTIPADDRESS_ROW *) = PROC( "iphlpapi", "InitializeUnicastIpAddressEntry" );
    DWORD (WINAPI *tolen)(ULONG, UINT8 *) = PROC( "iphlpapi", "ConvertIpv4MaskToLength" );
    memset( &f, 0xcc, sizeof(f) ); memset( &u, 0xcc, sizeof(u) ); initf( &f ); initu( &u );
    CHECK( f.ValidLifetime == ~0u && f.PreferredLifetime == ~0u && f.Loopback && f.AutoconfigureAddress && f.Immortal, "forward" );
    CHECK( f.Publish == TRUE, "Publish %d", f.Publish );
    CHECK( f.SitePrefixLength > 128, "SitePrefixLength %u", f.SitePrefixLength );
    CHECK( f.Metric == ~0u, "Metric %lu", f.Metric );
    CHECK( !f.InterfaceIndex && !f.Age && !f.Origin && !f.NextHop.si_family, "zeros" );
    CHECK( u.PrefixOrigin == IpPrefixOriginUnchanged && u.SuffixOrigin == IpSuffixOriginUnchanged && u.OnLinkPrefixLength > 128
           && u.ValidLifetime == ~0u && u.PreferredLifetime == ~0u && !u.SkipAsSource && !u.DadState, "unicast" );
    for (i = 0; i <= 32; i++)
    { mask = htonl( i ? ~0u << (32 - i) : 0 ); CHECK( !tolen( mask, &len ) && len == i, "%lu: %u", i, len ); }
    CHECK( tolen( htonl( 0xff00ff00 ), &len ) == ERROR_INVALID_PARAMETER, "bad mask" );
}

static void media(void)
{
    WCHAR buf[MAX_PATH], full[MAX_PATH], dir[MAX_PATH]; char bufA[MAX_PATH]; HMMIO h; MMIOINFO info; HANDLE f;
    GetTempPathW( MAX_PATH, dir ); SetCurrentDirectoryW( dir );
    f = CreateFileW( L"mm\x4e2d.wav", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL ); CloseHandle( f );
    f = CreateFileW( L"mm.wav", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL ); CloseHandle( f );
    swprintf( full, MAX_PATH, L"%lsmm.wav", dir );
    strcpy( bufA, "mm.wav" ); h = mmioOpenA( bufA, NULL, MMIO_PARSE ); CHECK( h == (HMMIO)TRUE && strchr( bufA, ':' ), "%p %s", h, bufA );
    wcscpy( buf, L"mm.wav" ); h = mmioOpenW( buf, NULL, MMIO_PARSE ); CHECK( h == (HMMIO)TRUE && !wcsicmp( buf, full ), "%p %ls", h, buf );
    wcscpy( buf, L"mm.wav" ); h = mmioOpenW( buf, NULL, MMIO_EXIST ); CHECK( h == (HMMIO)TRUE && !wcsicmp( buf, full ), "%p %ls", h, buf );
    swprintf( full, MAX_PATH, L"%lsmm\x4e2d.wav", dir );
    wcscpy( buf, L"mm\x4e2d.wav" ); h = mmioOpenW( buf, NULL, MMIO_PARSE ); CHECK( h == (HMMIO)TRUE && !wcsicmp( buf, full ), "%p", h );
    wcscpy( buf, L"missing" ); h = mmioOpenW( buf, NULL, MMIO_EXIST ); CHECK( !h, "%p", h );
    wcscpy( buf, L"mm\x4e2d.wav" ); h = mmioOpenW( buf, NULL, MMIO_DELETE );
    CHECK( h == (HMMIO)TRUE && GetFileAttributesW( L"mm\x4e2d.wav" ) == INVALID_FILE_ATTRIBUTES, "delete %p", h );
    strcpy( bufA, "mm.wav" ); h = mmioOpenA( bufA, NULL, MMIO_DELETE );
    CHECK( h == (HMMIO)TRUE && GetFileAttributesW( L"mm.wav" ) == INVALID_FILE_ATTRIBUTES, "deleteA %p", h );
    h = mmioOpenA( bufA, NULL, MMIO_DELETE ); CHECK( !h, "%p", h );
    memset( &info, 0, sizeof(info) ); wcscpy( buf, L"missing" ); h = mmioOpenW( buf, &info, MMIO_READ );
    CHECK( !h && info.wErrorRet, "%p %u", h, info.wErrorRet );
}

int main(void) { locate(); devices(); display(); routes(); media(); DONE( "system" ); }
