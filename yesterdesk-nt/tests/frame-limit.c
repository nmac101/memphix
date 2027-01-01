/* Wine patch win32u-frame-limit: frames that OpenGL shows with each limit, which
 * counts while the program runs. It deletes the limit that was set.
 * i686-w64-mingw32-gcc tests/frame-limit.c -o frame-limit.exe -lopengl32 -lgdi32 */
#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
int main(void)
{
    int failed = 0;
    HWND w = CreateWindowA("STATIC", "fps", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 200, 150, 0, 0, 0, 0);
    PIXELFORMATDESCRIPTOR f = { sizeof f, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, 0, 24 };
    HDC dc = GetDC(w); SetPixelFormat(dc, ChoosePixelFormat(dc, &f), &f);
    wglMakeCurrent(dc, wglCreateContext(dc));
    const char *limits[] = { NULL, "30", "75", "monitor", NULL };
    HKEY key; RegCreateKeyA(HKEY_CURRENT_USER, "Software\\Wine\\X11 Driver", &key);
    for (int i = 0; i < 5; i++) {
        if (limits[i]) RegSetValueExA(key, "FrameLimit", 0, REG_SZ, (const BYTE *)limits[i], strlen(limits[i]) + 1);
        else RegDeleteValueA(key, "FrameLimit");
        for (DWORD t = GetTickCount(); GetTickCount() - t < 1200;) { glClear(GL_COLOR_BUFFER_BIT); SwapBuffers(dc); }
        int n = 0; DWORD t = GetTickCount();
        while (GetTickCount() - t < 2000) { glClear(GL_COLOR_BUFFER_BIT); SwapBuffers(dc); n++; }
        int wanted = limits[i] ? atoi(limits[i]) : 0;
        int bad = wanted && abs(n / 2 - wanted) > 2;
        printf("%s: %d a second%s\n", limits[i] ? limits[i] : "none", n / 2, bad ? " (wrong)" : ""); fflush(stdout);
        failed |= bad;
    }
    return failed;
}
