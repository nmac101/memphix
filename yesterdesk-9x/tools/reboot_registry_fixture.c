/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What the registry holds after a restart through ExitWindowsEx
 * (tools/test_reboot_registry_host.py).
 *
 * The first start writes the value "Kept" under HKCU\Software\RebootTest,
 * marks C:\REBOOT\STAGE.TXT and restarts Windows (EWX_REBOOT). The host
 * starts the program again; the second start writes what the value holds
 * then, and switches Windows off (EWX_SHUTDOWN):
 *
 *   value=the text, or "none"
 *
 * into C:\REBOOT\RESULT.TXT.
 *
 * Its own window says no to WM_QUERYENDSESSION, as that of InstallShield
 * does: Windows does not ask the program that restarts it.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static void wait_end(void)
{
    MSG m;
    for (;;)
        if (GetMessageA(&m, 0, 0, 0) > 0)
            DispatchMessageA(&m);
        else
            Sleep(100);
}

static LRESULT CALLBACK refuse(HWND w, UINT m, WPARAM a, LPARAM b)
{
    return m == WM_QUERYENDSESSION ? 0 : DefWindowProcA(w, m, a, b);
}

void mainCRTStartup(void)
{
    WNDCLASSA c = {0, refuse, 0, 0, 0, 0, 0, 0, 0, "Refuses"};
    HKEY key;
    DWORD n;
    HANDLE stage;
    c.hInstance = GetModuleHandleA(0);
    RegisterClassA(&c);
    CreateWindowExA(0, c.lpszClassName, "", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, 0, 0, c.hInstance, 0);
    CreateDirectoryA("C:\\REBOOT", 0);
    stage = CreateFileA("C:\\REBOOT\\STAGE.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (stage == INVALID_HANDLE_VALUE)
    {
        if (RegCreateKeyA(HKEY_CURRENT_USER, "Software\\RebootTest", &key) == ERROR_SUCCESS)
        {
            RegSetValueExA(key, "Value", 0, REG_SZ, (const BYTE *)"written before the restart", 27);
            RegCloseKey(key);
        }
        CloseHandle(CreateFileA("C:\\REBOOT\\STAGE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
        ExitWindowsEx(EWX_REBOOT, 0);
        wait_end();
    }
    CloseHandle(stage);
    {
        char text[100] = "none", line[160];
        DWORD size = sizeof text - 1, type = 0;
        HANDLE out = CreateFileA("C:\\REBOOT\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
        if (RegOpenKeyA(HKEY_CURRENT_USER, "Software\\RebootTest", &key) == ERROR_SUCCESS)
        {
            if (RegQueryValueExA(key, "Value", 0, &type, (BYTE *)text, &size) != ERROR_SUCCESS)
                lstrcpyA(text, "none");
            RegCloseKey(key);
        }
        wsprintfA(line, "value=%s\r\n", text);
        WriteFile(out, line, lstrlenA(line), &n, 0);
        CloseHandle(out);
    }
    ExitWindowsEx(EWX_SHUTDOWN, 0);
    wait_end();
}
