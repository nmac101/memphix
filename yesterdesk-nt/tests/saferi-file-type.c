/* SaferiIsExecutableFileType: bFromShellExecute leaves .exe files out.
 *   x86_64-w64-mingw32-gcc saferi-file-type.c -o saferi-file-type.exe */
#include <windows.h>
#include <stdio.h>

int main(void)
{
    BOOL (WINAPI *type)( LPCWSTR, BOOLEAN ) = (void *)GetProcAddress( LoadLibraryA( "advapi32" ), "SaferiIsExecutableFileType" );
    static const struct { const WCHAR *path; BOOLEAN shell; BOOL want; } tests[] =
    {
        { L"C:\\a\\b.exe", FALSE, TRUE }, { L"C:\\a\\b.exe", TRUE, FALSE }, { L"b.EXE", TRUE, FALSE },
        { L"b.bat", TRUE, TRUE }, { L"b.Lnk", FALSE, TRUE }, { L"b.url", TRUE, TRUE }, { L"b.txt", FALSE, FALSE },
        { L"b.exe.txt", FALSE, FALSE }, { L"C:\\a.exe\\b", FALSE, FALSE }, { L"", FALSE, FALSE }, { NULL, FALSE, FALSE },
    };
    int i, failed = 0;

    for (i = 0; i < ARRAYSIZE(tests); i++)
    {
        BOOL got = type( tests[i].path, tests[i].shell );
        if (!!got != tests[i].want) failed++;
        printf( "%s %ls %d: %d\n", !!got == tests[i].want ? "ok  " : "FAIL", tests[i].path ? tests[i].path : L"(null)", tests[i].shell, got );
    }
    printf( "%d failed\n", failed );
    return failed;
}
