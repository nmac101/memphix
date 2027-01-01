/* A request for WM_MOUSELEAVE keeps an earlier one for WM_MOUSEHOVER. It moves the pointer.
 *
 * i686-w64-mingw32-gcc -o track-hover.exe track-hover.c -lgdi32 */
#define _WIN32_WINNT 0x0501
#include <windows.h>
#include <stdio.h>

static BOOL asked, hovered;
static DWORD flags;

static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    TRACKMOUSEEVENT track = {sizeof(track), TME_HOVER | TME_LEAVE, window, 300};

    if (message == WM_MOUSEMOVE && !asked)
    {
        asked = TRUE;
        TrackMouseEvent(&track);
        track.dwFlags = TME_LEAVE;
        TrackMouseEvent(&track);
        track.dwFlags = TME_QUERY;
        TrackMouseEvent(&track);
        flags = track.dwFlags;
    }
    if (message == WM_MOUSEHOVER) hovered = TRUE;
    if (message == WM_TIMER) PostQuitMessage(0);
    return DefWindowProcA(window, message, wp, lp);
}

int main(void)
{
    WNDCLASSA class = {0, proc, 0, 0, NULL, NULL, NULL, (HBRUSH)(COLOR_WINDOW + 1), NULL, "track-hover"};
    HWND window;
    MSG message;

    RegisterClassA(&class);
    window = CreateWindowExA(WS_EX_TOPMOST, "track-hover", "", WS_POPUP | WS_VISIBLE, 300, 300, 200, 200, NULL, NULL, NULL, NULL);
    UpdateWindow(window);
    SetCursorPos(390, 400);
    SetCursorPos(400, 400);
    SetTimer(window, 1, 2000, NULL);
    while (GetMessageA(&message, NULL, 0, 0)) DispatchMessageA(&message);
    printf("%s: the pointer came\n", asked ? "ok" : "FAILED");
    printf("%s: both are asked for (%lx)\n", flags == (TME_HOVER | TME_LEAVE) ? "ok" : "FAILED", flags);
    printf("%s: WM_MOUSEHOVER\n", hovered ? "ok" : "FAILED");
    return !asked || !hovered || flags != (TME_HOVER | TME_LEAVE);
}
