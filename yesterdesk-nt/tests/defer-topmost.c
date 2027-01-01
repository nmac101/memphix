/* A DeferWindowPos batch as Explorer's after Show Desktop: the windows that come after a
 * topmost one do not become topmost. Exit code 0 when all is well.
 * i686-w64-mingw32-gcc -o defer-topmost.exe defer-topmost.c -lgdi32 */
#include <windows.h>
#include <stdio.h>

static int topmost(HWND w) { return !!(GetWindowLongA(w, GWL_EXSTYLE) & WS_EX_TOPMOST); }

int main(void)
{
    HWND w[4];
    UINT keep = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    HDWP batch = BeginDeferWindowPos(3);
    int i, bad = 0;
    for (i = 0; i < 4; i++)   /* 0: Task Manager, 3: the taskbar */
        w[i] = CreateWindowExA(i % 3 ? 0 : WS_EX_TOPMOST, "STATIC", "", WS_POPUP | WS_VISIBLE, 10 * i, 10 * i, 50, 50, 0, 0, 0, 0);
    batch = DeferWindowPos(batch, w[0], HWND_TOP, 0, 0, 0, 0, keep);
    batch = DeferWindowPos(batch, w[1], w[0], 0, 0, 0, 0, keep);
    batch = DeferWindowPos(batch, w[2], w[1], 0, 0, 0, 0, keep);
    bad |= !EndDeferWindowPos(batch);
    for (i = 0; i < 4; i++)
    {
        printf("%d topmost %d\n", i, topmost(w[i]));
        bad |= topmost(w[i]) != !(i % 3);
    }
    bad |= GetWindow(w[1], GW_HWNDNEXT) != w[2];   /* in their order */
    printf("%s\n", bad ? "FAILED" : "ok");
    return bad;
}
