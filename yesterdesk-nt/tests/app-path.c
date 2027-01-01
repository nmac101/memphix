/* ShellExecute by a name of App Paths whose value has quotes and a variable, as XP's WordPad.
 * Exit code 0 when the program starts.
 * i686-w64-mingw32-gcc -o app-path.exe app-path.c -lshell32 -ladvapi32 */
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>

#define KEY "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\ydapppath.exe"

int main(void)
{
    static const char value[] = "\"%SystemRoot%\\system32\\rundll32.exe\"";
    SHELLEXECUTEINFOA e = {sizeof(e), SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS};
    HKEY key;
    BOOL ok;
    if (RegCreateKeyA(HKEY_LOCAL_MACHINE, KEY, &key)) return 2;
    RegSetValueExA(key, NULL, 0, REG_EXPAND_SZ, (const BYTE *)value, sizeof(value));
    e.lpFile = "ydapppath";
    ok = ShellExecuteExA(&e);
    printf("%s (error %lu)\n", ok ? "ok" : "FAILED", ok ? 0 : GetLastError());
    RegCloseKey(key);
    RegDeleteKeyA(HKEY_LOCAL_MACHINE, KEY);
    return !ok;
}
