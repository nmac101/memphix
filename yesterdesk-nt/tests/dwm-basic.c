/* dwmapi's answers to a program of Windows 7's time in the Windows 7 session, where
 * there is no desktop composition (YESTERDESK_NT_EXTERNAL_SHELL=1 YESTERDESK_NT_SHELL=win7).
 *   x86_64-w64-mingw32-gcc dwm-basic.c -o dwm-basic.exe -ldwmapi -luser32 */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <dwmapi.h>
#include <stdio.h>
#ifndef DWM_E_COMPOSITIONDISABLED
#define DWM_E_COMPOSITIONDISABLED ((HRESULT)0x80263001)
#endif

static int failed;
static void check( const char *what, HRESULT got, HRESULT want )
{
    if (got != want) failed++;
    printf( "%s %s: %08lx\n", got == want ? "ok  " : "FAIL", what, got );
}

int main(void)
{
    HWND w = CreateWindowA( "static", "", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, 0, 0, 0, 0 );
    HWND w2 = CreateWindowA( "static", "", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, 0, 0, 0, 0 );
    DWM_BLURBEHIND blur = { DWM_BB_ENABLE, TRUE };
    MARGINS margins = { -1, -1, -1, -1 };
    HTHUMBNAIL thumb = NULL;
    BOOL enabled = TRUE, on = TRUE;

    check( "DwmIsCompositionEnabled", DwmIsCompositionEnabled( &enabled ), S_OK );
    check( "composition", enabled, FALSE );
    check( "DwmIsCompositionEnabled, NULL", DwmIsCompositionEnabled( NULL ), E_INVALIDARG );
    check( "DwmExtendFrameIntoClientArea", DwmExtendFrameIntoClientArea( w, &margins ), DWM_E_COMPOSITIONDISABLED );
    check( "DwmEnableBlurBehindWindow", DwmEnableBlurBehindWindow( w, &blur ), DWM_E_COMPOSITIONDISABLED );
    check( "DwmSetWindowAttribute", DwmSetWindowAttribute( w, 7, &on, sizeof(on) ), DWM_E_COMPOSITIONDISABLED );
    check( "DwmRegisterThumbnail", DwmRegisterThumbnail( w, w2, &thumb ), DWM_E_COMPOSITIONDISABLED );
    printf( "%d failed\n", failed );
    return failed;
}
