/* A window in the shape of a balloon's tip, for tests/window-shape.py (Wine patch
 * win32u-narrow-shape-strips). It stays for 4 seconds. */
#include <windows.h>

int WINAPI WinMain(HINSTANCE instance, HINSTANCE before, LPSTR line, int show)
{
    POINT tip[] = {{16, 0}, {16, 13}, {29, 13}};
    HWND window = CreateWindowExA(WS_EX_TOOLWINDOW, "Static", "window-shape", WS_POPUP, 100, 100, 64, 32, NULL, NULL, instance, NULL);

    (void)before; (void)line; (void)show;
    SetWindowRgn(window, CreatePolygonRgn(tip, 3, ALTERNATE), FALSE);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    for (DWORD end = GetTickCount() + 4000; GetTickCount() < end; Sleep(10))
    {
        MSG message;
        while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&message);
    }
    return 0;
}
