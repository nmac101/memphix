/* What Windows' controls look like now, for Linux programs:
 *
 *   look.exe FOLDER PROGRAM     FOLDER as Windows, PROGRAM as Linux names it
 *
 * It writes the colours and fonts of the user's scheme to FOLDER\look.txt and,
 * when a visual style is on, draws each part of it in each state to
 * FOLDER\look.raw (32-bit BGRA, one after the other). Then it runs PROGRAM
 * (session/look-theme.cpp), which makes the themes of GTK and Qt from them, now
 * and after each change. It asks uxtheme, as programs do, so that every style
 * that Windows programs can have here is the one of Linux programs too. */
#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdio.h>
#include <wchar.h>

#define INTERNET_SETTINGS L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings"

/* The states 1 to STATES of a part, and its size: 0 for that of its picture,
 * negative for a system metric. Parts with a glyph in the middle are drawn in
 * the size they have on the screen. */
#define CAPTION_BUTTON -SM_CYSIZE, -SM_CYSIZE
static const struct {
    const WCHAR *name;
    int part, states, width, height;
} parts[] = {
    { L"BUTTON", 1, 5, 0, 0 }, { L"BUTTON", 2, 8, 0, 0 }, { L"BUTTON", 3, 12, 0, 0 }, { L"BUTTON", 4, 2, 0, 0 },
    { L"COMBOBOX", 1, 4, 17, 19 }, { L"COMBOBOX", 4, 4, 0, 0 }, { L"COMBOBOX", 5, 4, 0, 0 }, { L"COMBOBOX", 6, 4, 17, 21 },
    { L"EDIT", 1, 7, 0, 0 }, { L"EDIT", 6, 4, 0, 0 },
    { L"SPIN", 1, 4, 15, 9 }, { L"SPIN", 2, 4, 15, 9 },
    { L"SCROLLBAR", 1, 20, -SM_CXVSCROLL, -SM_CXVSCROLL },
    { L"SCROLLBAR", 2, 5, 0, -SM_CYHSCROLL }, { L"SCROLLBAR", 3, 5, -SM_CXVSCROLL, 0 }, { L"SCROLLBAR", 4, 5, 0, 0 }, { L"SCROLLBAR", 5, 5, 0, 0 },
    { L"SCROLLBAR", 6, 5, 0, 0 }, { L"SCROLLBAR", 7, 5, 0, 0 }, { L"SCROLLBAR", 8, 1, 0, 0 }, { L"SCROLLBAR", 9, 1, 0, 0 },
    { L"TRACKBAR", 1, 1, 0, 0 }, { L"TRACKBAR", 2, 1, 0, 0 }, { L"TRACKBAR", 3, 5, 11, 21 }, { L"TRACKBAR", 4, 5, 0, 0 },
    { L"TRACKBAR", 5, 5, 0, 0 }, { L"TRACKBAR", 6, 5, 21, 11 }, { L"TRACKBAR", 7, 5, 0, 0 }, { L"TRACKBAR", 8, 5, 0, 0 },
    { L"PROGRESS", 1, 1, 0, 0 }, { L"PROGRESS", 2, 1, 0, 0 }, { L"PROGRESS", 3, 1, 0, 0 }, { L"PROGRESS", 4, 1, 0, 0 },
    { L"PROGRESS", 5, 1, 0, 0 }, { L"PROGRESS", 6, 1, 0, 0 },
    { L"TAB", 1, 5, 0, 0 }, { L"TAB", 2, 5, 0, 0 }, { L"TAB", 5, 5, 0, 0 }, { L"TAB", 6, 5, 0, 0 }, { L"TAB", 9, 1, 0, 0 }, { L"TAB", 10, 1, 0, 0 },
    { L"TOOLBAR", 1, 6, 0, 0 }, { L"TOOLBAR", 5, 1, 0, 0 }, { L"TOOLBAR", 6, 1, 0, 0 },
    { L"HEADER", 1, 3, 0, 0 }, { L"HEADER", 4, 2, 0, 0 },
    { L"TREEVIEW", 2, 2, 0, 0 },
    { L"TOOLTIP", 1, 1, 0, 0 },
    { L"STATUS", 0, 1, 0, 0 }, { L"STATUS", 1, 1, 0, 0 }, { L"STATUS", 3, 1, 0, 0 },
    { L"MENU", 7, 1, 0, 0 }, { L"MENU", 8, 6, 0, 0 }, { L"MENU", 9, 1, 0, 0 }, { L"MENU", 10, 1, 0, 0 }, { L"MENU", 11, 4, 0, 0 },
    { L"MENU", 12, 2, 0, 0 }, { L"MENU", 13, 1, 0, 0 }, { L"MENU", 14, 4, 0, 0 }, { L"MENU", 15, 1, 0, 0 }, { L"MENU", 16, 2, 0, 0 },
    { L"WINDOW", 1, 2, 0, 0 }, { L"WINDOW", 7, 2, -SM_CXSIZEFRAME, 0 }, { L"WINDOW", 8, 2, -SM_CXSIZEFRAME, 0 }, { L"WINDOW", 9, 2, 0, -SM_CYSIZEFRAME },
    { L"WINDOW", 15, 8, CAPTION_BUTTON }, { L"WINDOW", 17, 8, CAPTION_BUTTON }, { L"WINDOW", 18, 8, CAPTION_BUTTON }, { L"WINDOW", 21, 8, CAPTION_BUTTON },
};

static WCHAR folder[MAX_PATH], program[MAX_PATH];

static void font(FILE *out, const char *name, const LOGFONTW *log)
{
    char face[LF_FACESIZE * 3 + 1];
    WideCharToMultiByte(CP_UTF8, 0, log->lfFaceName, -1, face, sizeof(face), NULL, NULL);
    fprintf(out, "font %s %ld %ld %d %s\n", name, labs(log->lfHeight), log->lfWeight, log->lfItalic, face);
}

/* The part on BACK (0 or white). */
static void draw(HTHEME theme, HDC dc, DWORD *dots, int part, int state, SIZE size, DWORD back)
{
    RECT rect = { 0, 0, size.cx, size.cy };
    for (int i = 0; i < size.cx * size.cy; i++) dots[i] = back;
    DrawThemeBackground(theme, dc, part, state, &rect, NULL);
    GdiFlush();
}

static BOOL write_part(FILE *text, FILE *raw, HDC screen, HTHEME theme, int index, int state)
{
    const int part = parts[index].part;
    BITMAPINFO info = { .bmiHeader = { .biSize = sizeof(BITMAPINFOHEADER), .biPlanes = 1, .biBitCount = 32 } };
    MARGINS margins = { 0 };
    SIZE size = { 0 };
    DWORD *black = NULL, *white = NULL;
    COLORREF color, border;
    int sizing = ST_STRETCH, kind = BT_IMAGEFILE, width = 1;
    BOOL ok = FALSE;

    GetThemeEnumValue(theme, part, state, TMT_BGTYPE, &kind);
    if (kind == BT_NONE) return TRUE;
    if (kind == BT_IMAGEFILE)
    {
        GetThemePartSize(theme, screen, part, state, NULL, TS_TRUE, &size);
        GetThemeMargins(theme, screen, part, state, TMT_SIZINGMARGINS, NULL, &margins);
        GetThemeEnumValue(theme, part, state, TMT_SIZINGTYPE, &sizing);
    }
    else
    {
        GetThemeInt(theme, part, state, TMT_BORDERSIZE, &width);
        margins = (MARGINS){ width, width, width, width };
        size.cx = size.cy = 2 * width + 1;
    }
    /* A caption button leaves 2 dots above and below it. */
    const int around = parts[index].width == -SM_CYSIZE ? 4 : 0;
    if (parts[index].width) size.cx = parts[index].width < 0 ? GetSystemMetrics(-parts[index].width) - around : parts[index].width;
    if (parts[index].height) size.cy = parts[index].height < 0 ? GetSystemMetrics(-parts[index].height) - around : parts[index].height;
    if (size.cx <= 0 || size.cy <= 0 || size.cx > 1024 || size.cy > 1024) return TRUE;
    if (FAILED(GetThemeColor(theme, part, state, TMT_TEXTCOLOR, &color))) color = CLR_INVALID;
    if (FAILED(GetThemeColor(theme, part, state, TMT_BORDERCOLOR, &border))) border = CLR_INVALID;

    HDC dc = CreateCompatibleDC(screen);
    info.bmiHeader.biWidth = size.cx;
    info.bmiHeader.biHeight = -size.cy;
    HBITMAP one = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&black, NULL, 0);
    HBITMAP two = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&white, NULL, 0);
    if (dc && one && two)
    {
        const size_t count = (size_t)size.cx * size.cy;
        HGDIOBJ old = SelectObject(dc, one);
        draw(theme, dc, black, part, state, size, 0);
        SelectObject(dc, two);
        draw(theme, dc, white, part, state, size, 0xffffff);
        SelectObject(dc, old);
        for (size_t i = 0; i < count; i++)
        {
            /* What shines through of the white is what the part leaves out. */
            const int alpha = 255 - (int)(white[i] >> 8 & 255) + (int)(black[i] >> 8 & 255);
            DWORD dot = 0;
            if (alpha > 0)
                for (int shift = 0; shift < 24; shift += 8)
                    dot |= (DWORD)min(255, (int)(black[i] >> shift & 255) * 255 / min(alpha, 255)) << shift;
            black[i] = dot | (DWORD)max(0, min(alpha, 255)) << 24;
        }
        ok = fwrite(black, 4, count, raw) == count;
        fprintf(text, "part %ls-%d-%d %ld %ld %d %d %d %d %d %d %d\n", parts[index].name, part, state, size.cx, size.cy,
                margins.cyTopHeight, margins.cxRightWidth, margins.cyBottomHeight, margins.cxLeftWidth, sizing == ST_TILE,
                color == CLR_INVALID ? -1 : (int)RGB(GetBValue(color), GetGValue(color), GetRValue(color)),
                border == CLR_INVALID ? -1 : (int)RGB(GetBValue(border), GetGValue(border), GetRValue(border)));
    }
    if (one) DeleteObject(one);
    if (two) DeleteObject(two);
    DeleteDC(dc);
    return ok;
}

static BOOL write_look(void)
{
    WCHAR path[MAX_PATH + 16];
    NONCLIENTMETRICSW metrics = { .cbSize = sizeof(metrics) };
    BOOL flat = FALSE, gradient = TRUE, shadows = FALSE, ok = TRUE;

    swprintf(path, ARRAYSIZE(path), L"%ls\\look.txt", folder);
    FILE *text = _wfopen(path, L"wb");
    swprintf(path, ARRAYSIZE(path), L"%ls\\look.raw", folder);
    FILE *raw = _wfopen(path, L"wb");
    if (!text || !raw)
    {
        if (text) fclose(text);
        if (raw) fclose(raw);
        return FALSE;
    }
    SystemParametersInfoW(SPI_GETFLATMENU, 0, &flat, 0);
    SystemParametersInfoW(SPI_GETGRADIENTCAPTIONS, 0, &gradient, 0);
    SystemParametersInfoW(SPI_GETDROPSHADOW, 0, &shadows, 0);
    for (int i = 0; i <= COLOR_MENUBAR; i++)
    {
        /* Without gradients Windows draws a caption in one colour. */
        const COLORREF c = GetSysColor(!gradient && i == COLOR_GRADIENTACTIVECAPTION ? COLOR_ACTIVECAPTION
                                       : !gradient && i == COLOR_GRADIENTINACTIVECAPTION ? COLOR_INACTIVECAPTION : i);
        fprintf(text, "color %d %02x%02x%02x\n", i, GetRValue(c), GetGValue(c), GetBValue(c));
    }
    const UINT caret = GetCaretBlinkTime();
    fprintf(text, "clicks %u %u\n", GetDoubleClickTime(), caret == INFINITE ? 0 : caret);
    fprintf(text, "dropshadow %d\nflat %d\ndpi %u\nbar %d\n", shadows, flat, GetDpiForSystem(), GetSystemMetrics(SM_CYCAPTION) - 1);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
    {
        font(text, "message", &metrics.lfMessageFont);
        font(text, "menu", &metrics.lfMenuFont);
        font(text, "caption", &metrics.lfCaptionFont);
    }
    if (IsThemeActive())
    {
        HDC screen = GetDC(NULL);
        for (size_t i = 0; i < ARRAYSIZE(parts); i++)
        {
            HTHEME theme = OpenThemeData(NULL, parts[i].name);
            if (theme && (!parts[i].part || IsThemePartDefined(theme, parts[i].part, 0)))
                for (int state = 1; state <= parts[i].states; state++) ok = write_part(text, raw, screen, theme, (int)i, state) && ok;
            if (theme) CloseThemeData(theme);
        }
        ReleaseDC(NULL, screen);
        /* The title of Luna's active windows has a shadow. */
        HTHEME theme = OpenThemeData(NULL, L"WINDOW");
        COLORREF shadow;
        int kind = TST_NONE;
        if (theme && SUCCEEDED(GetThemeEnumValue(theme, WP_CAPTION, CS_ACTIVE, TMT_TEXTSHADOWTYPE, &kind)) && kind != TST_NONE
            && SUCCEEDED(GetThemeColor(theme, WP_CAPTION, CS_ACTIVE, TMT_TEXTSHADOWCOLOR, &shadow)))
            fprintf(text, "shadow %02x%02x%02x\n", GetRValue(shadow), GetGValue(shadow), GetBValue(shadow));
        if (theme) CloseThemeData(theme);
    }
    ok = !fflush(text) && !fflush(raw) && ok;
    fclose(text);
    fclose(raw);
    return ok;
}

static DWORD run(const WCHAR *application, WCHAR *line)
{
    STARTUPINFOW startup = { .cb = sizeof(startup) };
    PROCESS_INFORMATION process;
    DWORD code = 1;
    if (!CreateProcessW(application, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process))
    {
        fprintf(stderr, "%ls: error %lu\n", application, GetLastError());
        return 1;
    }
    WaitForSingleObject(process.hProcess, 30000);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

static int once(void)
{
    WCHAR line[MAX_PATH + 64];
    if (!write_look())
    {
        fprintf(stderr, "the look was not written\n");
        return 1;
    }
    /* Wine runs a Unix program that CreateProcess is given natively. */
    swprintf(line, ARRAYSIZE(line), L"/usr/bin/env -u WINEDEBUG \"%ls\"", program);
    return (int)run(L"Z:\\usr\\bin\\env", line);
}

/* In a process of its own: uxtheme keeps the theme that it began with. */
static void look(void)
{
    WCHAR self[MAX_PATH], line[3 * MAX_PATH + 32];
    if (!GetModuleFileNameW(NULL, self, ARRAYSIZE(self))) return;
    swprintf(line, ARRAYSIZE(line), L"\"%ls\" \"%ls\" \"%ls\" once", self, folder, program);
    run(self, line);
}

/* Another sound scheme: session/linux-desktop.cpp, which looks at this file, makes Linux programs' sounds of it. */
static void sounds_changed(void)
{
    WCHAR path[MAX_PATH + 8];
    HANDLE file;

    swprintf(path, ARRAYSIZE(path), L"%ls\\sounds", folder);
    file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
}

/* Internet Options' proxy server, for session/linux-desktop.cpp: on or off, and its texts. */
static void write_proxy(void)
{
    static const WCHAR *names[] = {L"ProxyServer", L"ProxyOverride", L"AutoConfigURL"};
    WCHAR path[MAX_PATH + 8], value[2048];
    DWORD on = 0, size = sizeof(on);
    FILE *file;

    swprintf(path, ARRAYSIZE(path), L"%ls\\proxy", folder);
    if (!(file = _wfopen(path, L"wb"))) return;
    RegGetValueW(HKEY_CURRENT_USER, INTERNET_SETTINGS, L"ProxyEnable", RRF_RT_REG_DWORD, NULL, &on, &size);
    fprintf(file, "%d\n", on != 0);
    for (size_t i = 0; i < ARRAYSIZE(names); i++)
    {
        char text[3 * ARRAYSIZE(value)] = "";
        size = sizeof(value);
        if (!RegGetValueW(HKEY_CURRENT_USER, INTERNET_SETTINGS, names[i], RRF_RT_REG_SZ, NULL, value, &size))
            WideCharToMultiByte(CP_UTF8, 0, value, -1, text, sizeof(text), NULL, NULL);
        fprintf(file, "%s\n", text);
    }
    fclose(file);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    switch (message)
    {
    case WM_THEMECHANGED: case WM_SYSCOLORCHANGE: case WM_SETTINGCHANGE:
        /* A change comes as several of them; once they are over. */
        SetTimer(window, 1, 700, NULL);
        break;
    case WM_TIMER:
        KillTimer(window, wparam);
        if (wparam == 2) sounds_changed();
        else if (wparam == 3) write_proxy();
        else look();
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

int wmain(int argc, WCHAR **argv)
{
    WNDCLASSW class = { .lpfnWndProc = window_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"YesterdeskLook" };
    MSG message;
    static const WCHAR *keys[] = {L"AppEvents\\Schemes\\Apps", INTERNET_SETTINGS};
    HKEY watched[ARRAYSIZE(keys)];
    HANDLE changes[ARRAYSIZE(keys)];
    BOOL first[ARRAYSIZE(keys)] = {TRUE, TRUE};

    if (argc < 3 || argc > 4 || wcslen(argv[1]) >= MAX_PATH || wcslen(argv[2]) >= MAX_PATH) return 2;
    wcscpy(folder, argv[1]);
    wcscpy(program, argv[2]);
    if (argc == 4) return once();
    if (!RegisterClassW(&class)) return 1;
    /* A top-level window, never shown: they alone hear of changes. */
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, class.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, class.hInstance, NULL);
    if (!window) return 1;
    look();
    write_proxy();
    for (size_t i = 0; i < ARRAYSIZE(keys); i++)
    {
        /* Signalled once, to begin with. */
        changes[i] = CreateEventW(NULL, FALSE, TRUE, NULL);
        if (RegCreateKeyExW(HKEY_CURRENT_USER, keys[i], 0, NULL, 0, KEY_NOTIFY, NULL, &watched[i], NULL)) watched[i] = NULL;
    }
    for (;;)
    {
        const DWORD i = MsgWaitForMultipleObjects(ARRAYSIZE(changes), changes, FALSE, INFINITE, QS_ALLINPUT) - WAIT_OBJECT_0;
        if (i < ARRAYSIZE(changes))
        {
            if (watched[i]) RegNotifyChangeKeyValue(watched[i], TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET, changes[i], TRUE);
            if (!first[i]) SetTimer(window, 2 + i, 700, NULL);
            first[i] = FALSE;
        }
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT) return 0;
            DispatchMessageW(&message);
        }
    }
}
