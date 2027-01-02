/* A library that is loaded and freed again while another one is being unloaded must not release its own
 * dependencies more often than it took them (the Windows 7 Device Manager crashed when closed: its devmgr.dll
 * does this with SysClass.dll, and SHLWAPI.dll disappeared from under mmc.exe).
 * One source, four modules:
 *   gcc -shared -DBASE -o ur-base.dll   gcc -shared -DUSER -o ur-user.dll ur-base.dll
 *   gcc -shared -DLEAVING -o ur-leaving.dll   gcc -o unload-references.exe */
#include <windows.h>
#include <stdio.h>
#ifdef BASE
__declspec(dllexport) int base(void) { return 42; }
#elif defined(USER)
__declspec(dllimport) int base(void);
__declspec(dllexport) int user(void) { return base(); }
#elif defined(LEAVING)
BOOL WINAPI DllMain(HINSTANCE dll, DWORD reason, void *reserved)
{
    int i;
    (void)dll;
    if (reason == DLL_PROCESS_DETACH && !reserved)
        for (i = 0; i < 5; i++) FreeLibrary(LoadLibraryA("ur-user.dll"));
    return TRUE;
}
#else
int main(void)
{
    HMODULE base = LoadLibraryA("ur-base.dll"), leaving = LoadLibraryA("ur-leaving.dll");
    int kept, freed;

    LoadLibraryA("ur-base.dll");
    if (!base || !leaving) { printf("FAIL: libraries missing\n"); return 2; }
    FreeLibrary(leaving);
    kept = GetModuleHandleA("ur-base.dll") == base;
    FreeLibrary(base);
    FreeLibrary(base);
    freed = !GetModuleHandleA("ur-base.dll") && !GetModuleHandleA("ur-user.dll");
    printf("%s: library in use %s, and %s after its last release\n", kept && freed ? "PASS" : "FAIL",
           kept ? "stayed" : "was unloaded", freed ? "gone" : "still there");
    return !(kept && freed);
}
#endif
