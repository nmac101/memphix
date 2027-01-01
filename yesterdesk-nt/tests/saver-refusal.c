/* A window for the question before a screen saver (session/linux-desktop.c --saver):
 *
 *   saver-refusal passes    passes WM_SYSCOMMAND to DefWindowProc
 *   saver-refusal refuses   does not pass SC_SCREENSAVE on, and returns 0
 *   saver-refusal hangs     does not look at its messages for 6 seconds, then passes
 *   saver-refusal modal     passes, but is disabled, with an owned window in front that refuses
 *   saver-refusal send      sends SC_SCREENSAVE to DefWindowProc itself and ends
 *
 * It prints each SC_SCREENSAVE with its low bits (1: SCF_ISSECURE), and ends after 5 seconds (hangs: 10). */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static BOOL refuses;

static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_SYSCOMMAND && (wparam & 0xfff0) == SC_SCREENSAVE)
    {
        printf("asked %u\n", (unsigned)(wparam & 15));
        if (refuses && IsWindowEnabled(hwnd)) return 0;
    }
    if (message == WM_TIMER) ExitProcess(0);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

int main(int argc, char **argv)
{
    WNDCLASSW class = {0};
    const char *what = argc > 1 ? argv[1] : "passes";
    HWND window, owned;
    MSG message;

    setvbuf(stdout, NULL, _IONBF, 0);
    refuses = !strcmp(what, "refuses") || !strcmp(what, "modal");
    class.lpfnWndProc = procedure;
    class.hInstance = GetModuleHandleW(NULL);
    class.lpszClassName = L"SaverRefusal";
    RegisterClassW(&class);
    window = CreateWindowW(class.lpszClassName, L"saver-refusal", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, NULL,
                           NULL, class.hInstance, NULL);
    SetForegroundWindow(window);
    if (!strcmp(what, "send")) return (int)DefWindowProcW(window, WM_SYSCOMMAND, SC_SCREENSAVE, 0);
    if (!strcmp(what, "modal"))
    {
        owned = CreateWindowW(class.lpszClassName, L"saver-refusal dialog", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 90, 90, 200, 100,
                              window, NULL, class.hInstance, NULL);
        EnableWindow(window, FALSE);
        SetForegroundWindow(owned);
    }
    SetTimer(window, 1, strcmp(what, "hangs") ? 5000 : 10000, NULL);
    printf("ready\n");
    if (!strcmp(what, "hangs"))
    {
        DWORD start = GetTickCount();
        for (; GetTickCount() - start < 1500; Sleep(10))
            while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        Sleep(6000);
    }
    while (GetMessageW(&message, NULL, 0, 0)) DispatchMessageW(&message);
    return 0;
}
