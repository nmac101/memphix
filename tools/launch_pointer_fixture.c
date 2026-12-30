/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program that hides the pointer while the one that started it still shows
 * the "starting" pointer, as a screen saver (tools/test_launch_pointer_host.py).
 * It fills the screen with black, hides the pointer once and is ready for
 * messages only a second later.
 */
#include <windows.h>
#include <string.h>

static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SETCURSOR) return TRUE;
    return DefWindowProcA(h, m, w, l);
}
void mainCRTStartup(void)
{
    MSG m;
    if (!strstr(GetCommandLineA(), "saver"))
    {
        STARTUPINFOA start;
        PROCESS_INFORMATION child;
        LoadCursorA(0, IDC_ARROW);
        LoadCursorA(0, IDC_APPSTARTING); /* a process has the standard pointers once it asked for them */
        ZeroMemory(&start, sizeof start);
        start.cb = sizeof start;
        CreateProcessA(0, "C:\\LAUNCH.EXE saver", 0, 0, FALSE, 0, 0, 0, &start, &child);
        for (;;) if (GetMessageA(&m, 0, 0, 0) > 0) DispatchMessageA(&m);
    }
    WNDCLASSA c;
    ZeroMemory(&c, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = GetStockObject(BLACK_BRUSH);
    c.lpszClassName = "Saver";
    RegisterClassA(&c);
    HWND h = CreateWindowExA(WS_EX_TOPMOST, "Saver", "starting", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, 0, 0, c.hInstance, 0);
    UpdateWindow(h);
    SetCursor(0);
    Sleep(1000);
    SetTimer(h, 1, 1500, 0);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        if (m.message == WM_TIMER) SetWindowTextA(h, "ready");
        DispatchMessageA(&m);
    }
    ExitProcess(0);
}
