/* linux-devices.c: every present device of SetupDiGetClassDevs, one line each.
 * linux-devices [CLASS-GUID] [-t]   (-t: only how long it took, twice) */
#include <windows.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <stdio.h>
#include <string.h>

int main( int argc, char **argv )
{
    SP_DEVINFO_DATA dev = { sizeof(dev) };
    GUID guid, *class = NULL;
    HDEVINFO set;
    DWORD i;
    char id[256], desc[256], friendly[256], cls[64], mfg[128];
    LARGE_INTEGER a, b, f;

    if (argc > 1 && argv[1][0] == '{')
    {
        WCHAR w[40];
        MultiByteToWideChar( CP_ACP, 0, argv[1], -1, w, 40 );
        if (!CLSIDFromString( w, &guid )) class = &guid;
    }
    QueryPerformanceFrequency( &f );
    if (!strcmp( argv[argc - 1], "-t" ))
    {
        for (i = 0; i < 3; i++)
        {
            QueryPerformanceCounter( &a );
            set = SetupDiGetClassDevsA( class, NULL, NULL, DIGCF_PRESENT | (class ? 0 : DIGCF_ALLCLASSES) );
            QueryPerformanceCounter( &b );
            SetupDiDestroyDeviceInfoList( set );
            printf( "%.2f ms\n", (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart );
        }
        return 0;
    }
    set = SetupDiGetClassDevsA( class, NULL, NULL, DIGCF_PRESENT | (class ? 0 : DIGCF_ALLCLASSES) );
    for (i = 0; SetupDiEnumDeviceInfo( set, i, &dev ); i++)
    {
        ULONG status = 0, problem = 0;
        id[0] = desc[0] = friendly[0] = cls[0] = mfg[0] = 0;
        SetupDiGetDeviceInstanceIdA( set, &dev, id, sizeof(id), NULL );
        SetupDiGetDeviceRegistryPropertyA( set, &dev, SPDRP_DEVICEDESC, NULL, (BYTE *)desc, sizeof(desc), NULL );
        SetupDiGetDeviceRegistryPropertyA( set, &dev, SPDRP_FRIENDLYNAME, NULL, (BYTE *)friendly, sizeof(friendly), NULL );
        SetupDiGetDeviceRegistryPropertyA( set, &dev, SPDRP_CLASS, NULL, (BYTE *)cls, sizeof(cls), NULL );
        SetupDiGetDeviceRegistryPropertyA( set, &dev, SPDRP_MFG, NULL, (BYTE *)mfg, sizeof(mfg), NULL );
        CM_Get_DevNode_Status( &status, &problem, dev.DevInst, 0 );
        printf( "%-12s| %-55s| %s | %s | %s | %lx\n", cls, id, desc, friendly, mfg, status );
    }
    printf( "%lu devices\n", i );
    return 0;
}
