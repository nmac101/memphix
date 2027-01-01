/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* automation.exe: the windows and controls of Windows for a program that drives
 * the session. session/automation.cpp starts it and asks on its standard input,
 * one request a line: WHAT, the window in hex, two numbers and a text, with tabs
 * between them. The answer is one line; "!allow" and "!no" are the user's answer
 * to the question. Actions are messages to the controls, as a program would post
 * them, so neither the mouse nor the keyboard moves. What only the program of a
 * window can tell, automation.dll (automation-hook.c) asks there. Their names and
 * answers are those of yesterdesk-9x/tools/host_automation_linux.h. */
#include "automation-hook.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <mmsystem.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#define REQUEST (WM_APP + 1)
enum { ALLOW = 1, LEFT = 10 };
static WCHAR out[1 << 20];
static size_t length;
static struct automation *shared;
static HHOOK hook;
static HMODULE inside; /* automation.dll */
static DWORD hooked;
static UINT asked;
static HWND window, question;
static HFONT font;

static void say(const WCHAR *format, ...)
{
    va_list arguments;
    int wrote;
    va_start(arguments, format);
    wrote = _vsnwprintf(out + length, ARRAYSIZE(out) - length - 1, format, arguments);
    va_end(arguments);
    if (wrote > 0) length += wrote;
    out[length] = 0;
}

/* Lines are kept whole: a backslash and a line's end are written as two characters. */
static void answer(const WCHAR *text)
{
    static char utf8[3 * ARRAYSIZE(out)];
    WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), NULL, NULL);
    for (const char *c = utf8; *c; c++)
        if (*c == '\n') fputs("\\n", stdout);
        else if (*c == '\\') fputs("\\\\", stdout);
        else if (*c != '\r') putchar(*c);
    putchar('\n');
    fflush(stdout);
}

static const WCHAR *ask(HWND hwnd, const WCHAR *what, int a, int b, const WCHAR *text)
{
    DWORD thread = GetWindowThreadProcessId(hwnd, NULL);
    DWORD_PTR result;
    if (thread != hooked)
    {
        if (hook) UnhookWindowsHookEx(hook);
        hook = SetWindowsHookExW(WH_CALLWNDPROC, (HOOKPROC)(void *)GetProcAddress(inside, "automation_hook"), inside, thread);
        hooked = hook ? thread : 0;
    }
    lstrcpynW(shared->what, what, ARRAYSIZE(shared->what));
    lstrcpynW(shared->text, text, ARRAYSIZE(shared->text));
    shared->a = a;
    shared->b = b;
    shared->length = shared->out[0] = shared->done = 0;
    SendMessageTimeoutW(hwnd, asked, 0, 0, SMTO_ABORTIFHUNG, 5000, &result);
    return shared->done ? shared->out : L"error: the program does not answer";
}

static LRESULT query(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(hwnd, message, wp, lp, SMTO_ABORTIFHUNG, 1000, &result) ? (LRESULT)result : 0;
}

static BOOL is_class(HWND hwnd, const WCHAR *part)
{
    WCHAR name[128] = L"";
    GetClassNameW(hwnd, name, ARRAYSIZE(name));
    return StrStrIW(name, part) != NULL;
}

static BOOL is_edit(HWND hwnd) { return (is_class(hwnd, L"edit") || is_class(hwnd, L"richtext")) && !is_class(hwnd, L"combo"); }
static BOOL has_rows(HWND hwnd)
{
    static const WCHAR *const names[] = {L"syslistview", L"systreeview", L"systabcontrol", L"toolbarwindow", L"listbox", L"combobox", L"combolbox", L"statusbar"};
    for (unsigned i = 0; i < ARRAYSIZE(names); i++) if (is_class(hwnd, names[i])) return !is_class(hwnd, L"comboboxex");
    return FALSE;
}

/* The text of a control or a window, to be freed. */
static WCHAR *text_of(HWND hwnd)
{
    BOOL child = GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD;
    size_t size = (child ? query(hwnd, WM_GETTEXTLENGTH, 0, 0) : GetWindowTextLengthW(hwnd)) + 1;
    WCHAR *text = calloc(size, sizeof(*text));
    if (!text) exit(1);
    if (child) query(hwnd, WM_GETTEXT, size, (LPARAM)text);
    else GetWindowTextW(hwnd, text, (int)size);
    return text;
}

/* Places are those of the X11 screen, which begins with the leftmost and topmost monitor. */
static void screen(POINT *at) { at->x -= GetSystemMetrics(SM_XVIRTUALSCREEN); at->y -= GetSystemMetrics(SM_YVIRTUALSCREEN); }

static void line(HWND hwnd)
{
    WCHAR class[128] = L"", *text;
    RECT r = {0};
    DWORD style = GetWindowLongW(hwnd, GWL_STYLE);
    GUITHREADINFO focus = {.cbSize = sizeof(focus)};
    POINT at;
    LRESULT check;
    GetWindowRect(hwnd, &r);
    at.x = r.left; at.y = r.top;
    screen(&at);
    GetClassNameW(hwnd, class, ARRAYSIZE(class));
    text = text_of(hwnd);
    for (WCHAR *c = text; *c; c++) if (*c < ' ') *c = ' ';
    if (is_edit(hwnd) && style & ES_PASSWORD) { free(text); text = _wcsdup(L"(password)"); }
    /* The window around one of a Linux program has the same name in every YesterDesk. */
    say(L"[%x] %ls \"%.200ls%ls\" at %d,%d size %dx%d", (unsigned)(UINT_PTR)hwnd, wcscmp(class, L"YesterDeskNtProxy") ? class : L"YesterDeskProxy",
        text, wcslen(text) > 200 ? L"..." : L"", (int)at.x, (int)at.y, (int)(r.right - r.left), (int)(r.bottom - r.top));
    free(text);
    if (!IsWindowEnabled(hwnd)) say(L" disabled");
    if (IsIconic(hwnd)) say(L" minimized");
    if (!wcscmp(class, L"Button") && (check = query(hwnd, BM_GETCHECK, 0, 0))) say(check == 1 ? L" checked" : L" mixed");
    if (has_rows(hwnd)) say(L" rows");
    if (hwnd == GetForegroundWindow()) say(L" active");
    if (GetGUIThreadInfo(0, &focus) && focus.hwndFocus == hwnd) say(L" focus");
    say(L"\n");
}

static void tree(HWND hwnd, int depth)
{
    say(L"%*ls", depth * 2, L"");
    line(hwnd);
    if (is_class(hwnd, L"#32768") || (!(GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD) && GetMenu(hwnd)))
    {
        const WCHAR *menu = ask(hwnd, L"menu", depth + 1, 0, L"");
        if (wcsncmp(menu, L"error", 5)) say(L"%ls", menu);
    }
    if (depth < 32)
        for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            if (IsWindowVisible(child)) tree(child, depth + 1);
}

static BOOL notice; /* our balloon, which the taskbar shows, is no window to use */
static BOOL CALLBACK top_window(HWND hwnd, LPARAM unused)
{
    RECT r;
    (void)unused;
    if (notice && is_class(hwnd, L"tooltips_class32") && GetWindowLongW(hwnd, GWL_STYLE) & TTS_BALLOON &&
        GetWindowThreadProcessId(hwnd, NULL) == GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", NULL), NULL)) return TRUE;
    if (IsWindowVisible(hwnd) && GetWindowRect(hwnd, &r) && !IsRectEmpty(&r)) line(hwnd);
    return TRUE;
}

struct owned { DWORD process; unsigned count; };
static BOOL CALLBACK owned_window(HWND hwnd, LPARAM data)
{
    struct owned *owned = (struct owned *)data;
    DWORD process;
    RECT r;
    WCHAR *text;
    GetWindowThreadProcessId(hwnd, &process);
    if (process != owned->process || !IsWindowVisible(hwnd) || !GetWindowRect(hwnd, &r) || IsRectEmpty(&r)) return TRUE;
    text = text_of(hwnd);
    say(L"%ls%x \"%ls\"", owned->count++ ? L", " : L" windows ", (unsigned)(UINT_PTR)hwnd, text);
    free(text);
    return TRUE;
}

static void programs(void)
{
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W each = {.dwSize = sizeof(each)};
    for (BOOL more = Process32FirstW(all, &each); more; more = Process32NextW(all, &each))
    {
        struct owned owned = {each.th32ProcessID, 0};
        WCHAR path[MAX_PATH];
        DWORD size = ARRAYSIZE(path);
        HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, each.th32ProcessID);
        if (!process || !QueryFullProcessImageNameW(process, 0, path, &size)) lstrcpynW(path, each.szExeFile, ARRAYSIZE(path));
        if (process) CloseHandle(process);
        say(L"%x %ls", (unsigned)each.th32ProcessID, path);
        if (each.th32ParentProcessID) say(L" started by %x", (unsigned)each.th32ParentProcessID);
        EnumWindows(owned_window, (LPARAM)&owned);
        say(owned.count ? L"\n" : L" no window\n");
    }
    CloseHandle(all);
}

/* The system colours by their names in the registry. Without text, tells them;
 * else sets those of "Name #rrggbb" on each line, for good. */
static void colors(WCHAR *text)
{
    static const WCHAR *const names[] = {L"Scrollbar", L"Background", L"ActiveTitle", L"InactiveTitle", L"Menu", L"Window", L"WindowFrame",
        L"MenuText", L"WindowText", L"TitleText", L"ActiveBorder", L"InactiveBorder", L"AppWorkspace", L"Hilight", L"HilightText", L"ButtonFace",
        L"ButtonShadow", L"GrayText", L"ButtonText", L"InactiveTitleText", L"ButtonHilight", L"ButtonDkShadow", L"ButtonLight", L"InfoText",
        L"InfoWindow", L"ButtonAlternateFace", L"HotTrackingColor", L"GradientActiveTitle", L"GradientInactiveTitle", L"MenuHilight", L"MenuBar"};
    INT which[ARRAYSIZE(names)];
    COLORREF set[ARRAYSIZE(names)];
    int count = 0;
    HKEY key;
    if (!text[0])
    {
        for (unsigned i = 0; i < ARRAYSIZE(names); i++)
        {
            COLORREF c = GetSysColor(i);
            say(L"%ls #%02x%02x%02x\n", names[i], GetRValue(c), GetGValue(c), GetBValue(c));
        }
        return;
    }
    for (WCHAR *each = text, *next; each && *each; each = next)
    {
        WCHAR name[64];
        unsigned r, g, b, i = 0;
        int used = 0;
        if ((next = wcschr(each, '\n'))) *next++ = 0;
        if (swscanf(each, L"%63ls #%2x%2x%2x%n", name, &r, &g, &b, &used) != 4 || each[used]) { say(L"error: \"%ls\" is no name with a colour like #008080", each); return; }
        while (i < ARRAYSIZE(names) && _wcsicmp(names[i], name)) i++;
        if (i == ARRAYSIZE(names)) { say(L"error: no colour \"%ls\"; get_colors lists them", name); return; }
        if (count == ARRAYSIZE(names)) break;
        which[count] = i;
        set[count++] = RGB(r, g, b);
    }
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Colors", 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL)) { say(L"error: the colours cannot be kept"); return; }
    for (int i = 0; i < count; i++)
    {
        WCHAR value[16];
        int size = swprintf(value, ARRAYSIZE(value), L"%u %u %u", GetRValue(set[i]), GetGValue(set[i]), GetBValue(set[i]));
        RegSetValueExW(key, names[which[i]], 0, REG_SZ, (const BYTE *)value, (size + 1) * sizeof(WCHAR));
    }
    RegCloseKey(key);
    SetSysColors(count, which, set);
    say(L"ok");
}

static void post(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) { PostMessageW(hwnd, message, wp, lp); }

static void key(HWND hwnd, const WCHAR *name)
{
    static const struct { const WCHAR *name; WORD code; } keys[] = {{L"backspace", VK_BACK}, {L"tab", VK_TAB}, {L"enter", VK_RETURN}, {L"escape", VK_ESCAPE},
        {L"space", VK_SPACE}, {L"pageup", VK_PRIOR}, {L"pagedown", VK_NEXT}, {L"end", VK_END}, {L"home", VK_HOME}, {L"left", VK_LEFT}, {L"up", VK_UP},
        {L"right", VK_RIGHT}, {L"down", VK_DOWN}, {L"insert", VK_INSERT}, {L"delete", VK_DELETE}};
    WORD code = 0;
    int number;
    for (unsigned i = 0; i < ARRAYSIZE(keys); i++) if (!_wcsicmp(name, keys[i].name)) code = keys[i].code;
    if ((name[0] == 'f' || name[0] == 'F') && (number = _wtoi(name + 1)) >= 1 && number <= 12) code = VK_F1 + number - 1;
    if (!code) { say(L"error: no such key: one of backspace tab enter escape space pageup pagedown end home left up right down insert delete f1 to f12"); return; }
    /* The extended keys say so, or an edit control takes them for the number pad. */
    LPARAM data = 1 | (LPARAM)MapVirtualKeyW(code, MAPVK_VK_TO_VSC) << 16 | (code >= VK_PRIOR && code <= VK_DELETE ? 1 << 24 : 0);
    post(hwnd, WM_KEYDOWN, code, data);
    post(hwnd, WM_KEYUP, code, data | (LPARAM)0xc0000000);
    say(L"ok");
}

/* START.EXE's way: a file with its arguments, or a file or address alone. */
static void run(const WCHAR *file, const WCHAR *arguments)
{
    WCHAR home[MAX_PATH] = L"";
    SHELLEXECUTEINFOW what = {.cbSize = sizeof(what), .fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC, .lpFile = file, .lpParameters = arguments,
                              .lpDirectory = home, .nShow = SW_SHOWNORMAL};
    ExpandEnvironmentStringsW(L"%USERPROFILE%", home, ARRAYSIZE(home));
    if (!file[0]) say(L"error: no program");
    else if (ShellExecuteExW(&what)) say(L"ok");
    else say(L"error: the program could not be started");
}

/* As in Start > Run: the program and the rest of the line. */
static void command(WCHAR *text)
{
    WCHAR *arguments = PathGetArgsW(text);
    if (*arguments) { WCHAR *end = arguments; while (end > text && end[-1] == ' ') *--end = 0; }
    PathUnquoteSpacesW(text);
    run(text, arguments);
}

static HWND top_of(HWND hwnd) { return GetAncestor(hwnd, GA_ROOT); }
static void to_front(HWND hwnd)
{
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    if (!SetForegroundWindow(hwnd)) SwitchToThisWindow(hwnd, TRUE); /* as in proxy.c: we get no input of our own */
}

static void type(HWND hwnd, const WCHAR *text, BOOL replace, BOOL enter)
{
    /* As a user does it: a click into the field, which is then the one with the keys. */
    if (is_edit(hwnd))
    {
        RECT r;
        GetClientRect(hwnd, &r);
        to_front(top_of(hwnd));
        post(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(r.right / 2, r.bottom / 2));
        post(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(r.right / 2, r.bottom / 2));
        if (!replace) post(hwnd, EM_SETSEL, 0x7fffffff, 0x7fffffff); /* added at the end */
    }
    if (replace) post(hwnd, EM_SETSEL, 0, -1);
    if (replace && !text[0]) post(hwnd, WM_CHAR, '\b', 1);
    for (; *text; text++) if (*text != '\r') post(hwnd, WM_CHAR, *text == '\n' ? '\r' : *text, 1);
    if (enter) key(hwnd, L"enter"); else say(L"ok");
}

/* What a user could not reach is refused, as behind a question of the program. */
static BOOL reachable(HWND hwnd)
{
    for (; hwnd; hwnd = GetAncestor(hwnd, GA_PARENT)) if (!IsWindowEnabled(hwnd)) return FALSE;
    return TRUE;
}

static void act(const WCHAR *what, HWND hwnd, int a, int b, WCHAR *text)
{
    if (!wcscmp(what, L"run"))
    {
        WCHAR *arguments = wcschr(text, '\n');
        if (arguments) *arguments++ = 0;
        run(text, arguments);
    }
    else if (!wcscmp(what, L"command")) command(text);
    else if (!wcscmp(what, L"programs")) programs();
    else if (!wcscmp(what, L"colors")) colors(text);
    else if (!wcscmp(what, L"windows")) EnumWindows(top_window, 0);
    else if (!IsWindow(hwnd)) say(L"error: there is no such window now");
    else if (!wcscmp(what, L"inspect")) tree(hwnd, 0);
    else if (!wcscmp(what, L"text")) { WCHAR *own = text_of(hwnd); say(L"%ls", own); free(own); }
    else if (!wcscmp(what, L"close")) { post(hwnd, WM_CLOSE, 0, 0); say(L"ok"); }
    else if (!wcscmp(what, L"focus")) { to_front(hwnd); say(L"ok"); }
    else if (!wcscmp(what, L"rows") || !wcscmp(what, L"drawn")) say(L"%ls", ask(hwnd, what, 0, 0, L""));
    else if (!reachable(hwnd)) say(L"error: it is disabled, or a dialog in front of it waits for an answer");
    else if (!wcscmp(what, L"select")) say(L"%ls", ask(hwnd, what, a, b, L""));
    else if (!wcscmp(what, L"menu")) say(L"%ls", ask(hwnd, L"pick", 0, 0, text));
    else if (!wcscmp(what, L"item"))
    {
        const WCHAR *place = ask(hwnd, what, 0, 0, text);
        POINT at;
        if (swscanf(place, L"%ld %ld", &at.x, &at.y) != 2) say(L"%ls", place);
        else { screen(&at); say(L"%d %d", (int)at.x, (int)at.y); }
    }
    else if (!wcscmp(what, L"key")) key(hwnd, text);
    else if (!wcscmp(what, L"type")) type(hwnd, text, a, b);
    else if (!wcscmp(what, L"click") && a < 0)
    {
        if (!is_class(hwnd, L"button")) say(L"error: not a button; give x and y inside it");
        else { post(hwnd, BM_CLICK, 0, 0); say(L"ok"); }
    }
    else if (!wcscmp(what, L"click") || !wcscmp(what, L"double") || !wcscmp(what, L"right"))
    {
        UINT down = what[0] == 'r' ? WM_RBUTTONDOWN : WM_LBUTTONDOWN;
        post(hwnd, down, what[0] == 'r' ? MK_RBUTTON : MK_LBUTTON, MAKELPARAM(a, b));
        post(hwnd, down + 1, 0, MAKELPARAM(a, b));
        if (what[0] == 'd')
        {
            post(hwnd, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(a, b));
            post(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(a, b));
        }
        say(L"ok");
    }
    else say(L"error: unknown action");
}

/* Where the robot goes for a call, and whether it clicks there: "X Y 1", or nothing. */
static void spot(const WCHAR *what, HWND hwnd, int a, int b, WCHAR *text)
{
    BOOL select = !wcscmp(what, L"select"), types = !wcscmp(what, L"type"), keys = !wcscmp(what, L"key"), menu = !wcscmp(what, L"menu");
    BOOL close = !wcscmp(what, L"close"), click = !wcscmp(what, L"click") || !wcscmp(what, L"double") || !wcscmp(what, L"right");
    RECT r, row;
    POINT at;
    if (!(select || types || keys || menu || close || click) || !IsWindowVisible(hwnd) || !GetWindowRect(hwnd, &r)) return;
    at.x = (r.left + r.right) / 2;
    at.y = (r.top + r.bottom) / 2;
    if (close) { at.x = r.right - 12; at.y = r.top + 12; } /* the X of its title bar */
    else if (click && a >= 0) { at.x = a; at.y = b; ClientToScreen(hwnd, &at); }
    else if (menu)
    {
        if (wcschr(text, '|')) *wcschr(text, '|') = 0;
        swscanf(ask(hwnd, L"item", 0, 0, text), L"%ld %ld", &at.x, &at.y);
    }
    else if (select && has_rows(hwnd) && reachable(hwnd) &&
             swscanf(ask(hwnd, L"row", a, 0, L""), L"%ld %ld %ld %ld", &row.left, &row.top, &row.right, &row.bottom) == 4 && row.right > row.left)
    {
        GetClientRect(hwnd, &r);
        at.x = max(0, min((row.left + row.right) / 2, r.right - 1));
        at.y = max(0, min((row.top + row.bottom) / 2, r.bottom - 1));
        ClientToScreen(hwnd, &at);
    }
    else if (keys || (types && !is_edit(hwnd)))
    {
        /* A key to what the pointer is on already, such as an icon that was selected, leaves it there. */
        POINT now;
        if (GetCursorPos(&now) && PtInRect(&r, now)) return;
    }
    screen(&at);
    say(L"%d %d %d", (int)at.x, (int)at.y, !(keys || (types && !is_edit(hwnd))));
}

/* The balloon of YesterDesk's icon (session/tray.c); without text it goes. */
static void balloon(const WCHAR *title, const WCHAR *text)
{
    NOTIFYICONDATAW data = {.cbSize = NOTIFYICONDATAW_V2_SIZE, .hWnd = FindWindowW(L"YesterDeskTray", NULL), .uID = 1, .uFlags = NIF_INFO, .dwInfoFlags = NIIF_INFO | NIIF_NOSOUND};
    data.uTimeout = 15000;
    lstrcpynW(data.szInfoTitle, text[0] ? title : L"", ARRAYSIZE(data.szInfoTitle));
    lstrcpynW(data.szInfo, text, ARRAYSIZE(data.szInfo));
    notice = text[0] != 0;
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

static void sound(const WCHAR *event, DWORD how) { PlaySoundW(event, NULL, SND_ALIAS | SND_NODEFAULT | how); }

static void answered(const WCHAR *what)
{
    if (!question) return;
    DestroyWindow(question);
    question = NULL;
    answer(what);
}

static INT_PTR CALLBACK question_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    (void)hwnd; (void)lp;
    if (message == WM_COMMAND && LOWORD(wp) == ALLOW) answered(L"!allow");
    else if ((message == WM_COMMAND && LOWORD(wp) == IDCANCEL) || message == WM_CLOSE) answered(L"!no");
    else return FALSE;
    return TRUE;
}

static HWND part(const WCHAR *class, const WCHAR *text, DWORD style, int x, int y, int wide, int high, int id)
{
    HWND made = CreateWindowExW(0, class, text, WS_CHILD | WS_VISIBLE | style, x, y, wide, high, question, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(made, WM_SETFONT, (WPARAM)font, FALSE);
    return made;
}

/* A message box in front of all, but without the keys: what the user types does
 * not answer it. TEXT is its title and a paragraph on each line. */
static void show_question(WCHAR *text)
{
    NONCLIENTMETRICSW metrics = {.cbSize = sizeof(metrics)};
    int dpi, icon = GetSystemMetrics(SM_CXICON), wide, y, left;
    HDC dc = GetDC(NULL);
    RECT r, work;
    WCHAR *next;
    if (question) DestroyWindow(question);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    if (!font) font = CreateFontIndirectW(&metrics.lfMessageFont);
    dpi = GetDeviceCaps(dc, LOGPIXELSY);
#define PX(n) MulDiv(n, dpi, 96)
    y = PX(14); left = PX(14) + icon + PX(12); wide = left + PX(300) + PX(14);
    if ((next = wcschr(text, '\n'))) *next++ = 0;
    question = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"#32770", text, WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, 10, 10, NULL, NULL, NULL, NULL);
    SetWindowLongPtrW(question, DWLP_DLGPROC, (LONG_PTR)question_proc);
    SendMessageW(part(L"Static", L"", SS_ICON, PX(14), y, icon, icon, 0), STM_SETICON, (WPARAM)LoadIconW(NULL, (const WCHAR *)IDI_QUESTION), 0);
    SelectObject(dc, font);
    for (text = next; text; text = next)
    {
        if ((next = wcschr(text, '\n'))) *next++ = 0;
        SetRect(&r, 0, 0, PX(300), 0);
        DrawTextW(dc, text, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        part(L"Static", text, SS_NOPREFIX, left, y, PX(300), r.bottom, next ? 0 : LEFT); /* the last counts down */
        y += r.bottom + PX(8);
    }
    ReleaseDC(NULL, dc);
    y = max(y, PX(14) + icon) + PX(6);
    part(L"Button", L"&Allow", WS_TABSTOP, wide / 2 - PX(3) - PX(75), y, PX(75), PX(23), ALLOW);
    part(L"Button", L"&Disallow", WS_TABSTOP | BS_DEFPUSHBUTTON, wide / 2 + PX(3), y, PX(75), PX(23), IDCANCEL);
    SetRect(&r, 0, 0, wide, y + PX(23) + PX(11));
    AdjustWindowRectEx(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SetWindowPos(question, HWND_TOPMOST, (work.left + work.right - r.right + r.left) / 2, (work.top + work.bottom - r.bottom + r.top) / 2,
                 r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

/* Whether the window is of a program of the other kind, 32 or 64 bits, which the other automation.exe hooks. */
static BOOL of_other(HWND hwnd)
{
    BOOL own = FALSE, its = FALSE;
    DWORD id = 0;
    HANDLE process;
    GetWindowThreadProcessId(hwnd, &id);
    IsWow64Process(GetCurrentProcess(), &own);
#ifndef _WIN64
    if (!own) return FALSE; /* there is no other */
#endif
    if (!(process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, id))) return FALSE;
    IsWow64Process(process, &its);
    CloseHandle(process);
    return own != its;
}

static void request(WCHAR *text)
{
    WCHAR *fields[5] = {text}, *to;
    HWND hwnd;
    int a, b;
    for (int i = 1; i < 5; i++)
    {
        if (!(fields[i] = wcschr(fields[i - 1], '\t'))) { answer(L"error: a bad request"); return; }
        *fields[i]++ = 0;
    }
    for (WCHAR *from = to = fields[4]; ; from++)
    {
        if (*from == '\\' && from[1]) *to++ = *++from == 'n' ? '\n' : *from;
        else if (!(*to++ = *from)) break;
    }
    hwnd = (HWND)(UINT_PTR)wcstoul(fields[1], NULL, 16);
    a = _wtoi(fields[2]);
    b = _wtoi(fields[3]);
    text = fields[4];
    length = out[0] = 0;
    if (!wcscmp(fields[0], L"question")) { if (text[0]) show_question(text); else if (question) { DestroyWindow(question); question = NULL; } }
    else if (!wcscmp(fields[0], L"count")) SetDlgItemTextW(question, LEFT, text);
    else if (!wcscmp(fields[0], L"start")) balloon(L"This computer is in use", text);
    else if (!wcscmp(fields[0], L"end")) { balloon(L"This computer is ready to use", text); sound(L"SystemNotification", SND_SYNC); }
    else if (!wcscmp(fields[0], L"busy")) PostMessageW(FindWindowW(L"YesterDeskTray", NULL), RegisterWindowMessageW(L"YesterDeskBusy"), a, 0);
    else if (!wcscmp(fields[0], L"ding")) MessageBeep(MB_OK);
    else if (!wcscmp(fields[0], L"clicked")) sound(L"Navigating", SND_ASYNC);
    else if (hwnd && of_other(hwnd)) say(L"!other");
    else if (fields[0][0] == '@') spot(fields[0] + 1, hwnd, a, b, text);
    else act(fields[0], hwnd, a, b, text);
    answer(out);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (message != REQUEST) return DefWindowProcW(hwnd, message, wp, lp);
    if (!lp) PostQuitMessage(0);
    else request((WCHAR *)lp), free((void *)lp);
    return 0;
}

static DWORD WINAPI read_requests(void *unused)
{
    static char text[1 << 18];
    (void)unused;
    while (fgets(text, sizeof(text), stdin))
    {
        int size;
        WCHAR *wide;
        text[strcspn(text, "\n")] = 0;
        size = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
        if (!(wide = calloc(size, sizeof(*wide)))) break;
        MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size);
        PostMessageW(window, REQUEST, 0, (LPARAM)wide);
    }
    PostMessageW(window, REQUEST, 0, 0); /* nobody asks any more */
    return 0;
}

int WINAPI wWinMain(HINSTANCE self, HINSTANCE previous, WCHAR *arguments, int show)
{
    MSG message;
    HANDLE memory;
    (void)self; (void)previous; (void)arguments; (void)show;
    SetProcessDPIAware();
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    asked = RegisterWindowMessageW(AUTOMATION);
    memory = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(*shared), AUTOMATION);
#ifdef _WIN64
    inside = LoadLibraryW(L"automation64.dll");
#else
    inside = LoadLibraryW(L"automation.dll");
#endif
    if (!inside || !memory || !(shared = MapViewOfFile(memory, FILE_MAP_ALL_ACCESS, 0, 0, 0))) return 1;
    window = CreateWindowExW(0, L"Static", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
    SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)window_proc);
    CloseHandle(CreateThread(NULL, 0, read_requests, NULL, 0, NULL));
    while (GetMessageW(&message, NULL, 0, 0) > 0)
        if (!question || !IsDialogMessageW(question, &message))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    if (hook) UnhookWindowsHookEx(hook);
    return 0;
}
