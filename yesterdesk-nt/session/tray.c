/* YesterDesk's icon in the notification area and its menu, as in yesterdesk-9x
 * (its tools/host_tray_linux.h): what this desktop can do and Windows has no
 * place for. A Windows program, so that menu and dialogs look as Windows' own.
 *
 *   yesterdesk-tray.exe RESTART [COMMAND]
 *
 * RESTART is the file that says that only Windows is to restart
 * (session/supervisor.c), COMMAND what Ctrl+Alt+Del starts instead of Task
 * Manager (Windows 2000's security dialog).
 *
 * While a program drives the session the icon is a robot with a flashing dot:
 * the registered message "YesterDeskBusy" to the window of the class
 * "YesterDeskTray", wParam 1 or 0. Its icon's number is 1, for balloons. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <wchar.h>
#include "tray.h"
#include "../../yesterdesk-shared/tray/art.h"

#define WM_ICON (WM_APP + 1)
#define STEP 5
#define LOWEST 30
#define HIGHEST 240
#define NO_LIMIT (HIGHEST / STEP + 1)
#define DRIVER L"Software\\Wine\\X11 Driver"
#define PORTS L"Software\\Wine\\Ports"
#define MUSIC L"Software\\Microsoft\\DirectMusic"

enum { OPEN = 1, RESTART, SECURITY, MICROPHONE, INSTRUMENTS_OWN, INSTRUMENTS_CHOOSE, REPORT, LIMIT, DISC, ABOUT, COM, RATE = 1000 };

static HINSTANCE instance;
static HWND window;
static HICON icons[3]; /* the icon, the robot, the robot with its dot */
static UINT taskbar_created, busy_message;
static BOOL busy, dot, open_dialog;
static HWND dialog_window;
static WCHAR *restart_file, *security;

static HICON draw_icon(int robot, int with_dot)
{
    int size = GetSystemMetrics(SM_CXSMICON), x, y;
    BITMAPINFO info = { { sizeof(info.bmiHeader), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    DWORD *pixels;
    ICONINFO icon = { TRUE, 0, 0, NULL, NULL };
    HICON result;
    BYTE *mask;
    int stride = (size + 15) / 16 * 2;

    if (!(icon.hbmColor = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0))) return NULL;
    mask = calloc(stride, size);
    for (y = 0; y < size; y++)
        for (x = 0; x < size; x++)
        {
            char c = yd_icon(x * 16 / size, y * 16 / size, robot, with_dot);
            pixels[y * size + x] = c == '.' ? 0 : 0xff000000 | yd_colour(c);
            if (c == '.' && mask) mask[y * stride + x / 8] |= 0x80 >> x % 8;
        }
    icon.hbmMask = CreateBitmap(size, size, 1, 1, mask);
    result = CreateIconIndirect(&icon);
    free(mask);
    DeleteObject(icon.hbmMask);
    DeleteObject(icon.hbmColor);
    return result;
}

static void show_icon(DWORD what)
{
    NOTIFYICONDATAW data;
    memset(&data, 0, sizeof(data));
    data.cbSize = NOTIFYICONDATAW_V2_SIZE;
    data.hWnd = window;
    data.uID = 1;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.uCallbackMessage = WM_ICON;
    data.hIcon = icons[busy ? 1 + dot : 0];
    wcscpy(data.szTip, busy ? L"YesterDesk: a large language model is using this computer" : L"YesterDesk");
    Shell_NotifyIconW(what, &data);
}

static BOOL run(const WCHAR *line, DWORD wait)
{
    STARTUPINFOW startup = { .cb = sizeof(startup) };
    PROCESS_INFORMATION process;
    WCHAR *copy = _wcsdup(line);
    BOOL ok = copy && CreateProcessW(NULL, copy, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process);
    free(copy);
    if (!ok) return FALSE;
    if (wait) WaitForSingleObject(process.hProcess, wait);
    else AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return TRUE;
}

static BOOL choose(WCHAR *path, const WCHAR *title, const WCHAR *filter)
{
    OPENFILENAMEW dialog;
    memset(&dialog, 0, sizeof(dialog));
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrTitle = title;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    *path = 0;
    return GetOpenFileNameW(&dialog);
}

/* By linux-launch.exe, which lies beside this program. */
static void mount_disc(const WCHAR *image)
{
    WCHAR line[2 * MAX_PATH + 40], *name;
    line[0] = '"';
    GetModuleFileNameW(NULL, line + 1, MAX_PATH);
    if (!(name = wcsrchr(line, '\\'))) return;
    swprintf(name + 1, MAX_PATH + 40, L"linux-launch.exe\" --mount-iso \"%ls\"", image);
    run(line, 0);
}

static void open_program(void)
{
    static const WCHAR *discs[] = { L".iso", L".cue", L".nrg", L".img", L".ima", L".flp", L".vfd" };
    WCHAR path[MAX_PATH], folder[MAX_PATH], *extension;
    unsigned i;
    if (!choose(path, L"Open program", L"Programs\0*.exe;*.com;*.bat;*.cmd;*.pif;*.lnk;*.msi;*.desktop\0All files\0*.*\0")) return;
    if ((extension = wcsrchr(path, '.')))
        for (i = 0; i < ARRAYSIZE(discs); i++)
            if (!_wcsicmp(extension, discs[i])) { mount_disc(path); return; }
    wcscpy(folder, path);
    if (wcsrchr(folder, '\\')) wcsrchr(folder, '\\')[1] = 0;
    ShellExecuteW(window, NULL, path, NULL, folder, SW_SHOWNORMAL); /* it shows its own errors */
}

/* Windows' usual way, with its questions of open programs; the file tells the
 * session to start Windows again instead of the computer. */
static void restart_windows(void)
{
    HANDLE file, token;
    TOKEN_PRIVILEGES shutdown = { 1, { { { 0, 0 }, SE_PRIVILEGE_ENABLED } } };
    if (MessageBoxW(window, L"Restart Windows? Linux programs stay open.", L"YesterDesk", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) != IDYES) return;
    file = CreateFileW(restart_file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) { MessageBoxW(window, L"Windows could not be restarted.", L"YesterDesk", MB_ICONERROR); return; }
    CloseHandle(file);
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &token))
    {
        if (LookupPrivilegeValueW(NULL, L"SeShutdownPrivilege", &shutdown.Privileges[0].Luid))
            AdjustTokenPrivileges(token, FALSE, &shutdown, 0, NULL, NULL);
        CloseHandle(token);
    }
    if (!ExitWindowsEx(EWX_REBOOT, 0)) DeleteFileW(restart_file);
}

static void task_manager(void)
{
    WCHAR path[MAX_PATH + 32];
    if (security) { run(security, 0); return; }
    /* Windows 7's is the 64-bit one. */
    GetWindowsDirectoryW(path, MAX_PATH);
    wcscat(path, L"\\sysnative\\taskmgr.exe");
    if (!GetEnvironmentVariableW(L"YESTERDESK_NT_SHELL", NULL, 0) || !run(path, 0)) run(L"taskmgr.exe", 0);
}

/* The Linux sound server's microphone, as no Windows before 7 could switch it off for all programs. */
static BOOL microphone(BOOL change)
{
    WCHAR temp[MAX_PATH], answer[MAX_PATH], line[MAX_PATH * 3];
    char text[64] = "", *name = NULL;
    char *(CDECL *unix_name)(const WCHAR *) = (void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
    DWORD size = 0;
    HANDLE file;
    if (change) { run(L"/usr/bin/env pactl set-source-mute @DEFAULT_SOURCE@ toggle", 2000); return TRUE; }
    if (!unix_name || !GetTempPathW(MAX_PATH, temp) || !GetTempFileNameW(temp, L"mic", 0, answer)) return TRUE;
    if ((name = unix_name(answer)) && !strpbrk(name, "'\"\\$`"))
    {
        swprintf(line, ARRAYSIZE(line), L"/usr/bin/env sh -c \"LC_ALL=C pactl get-source-mute @DEFAULT_SOURCE@ > '%hs'\"", name);
        run(line, 2000);
        file = CreateFileW(answer, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (file != INVALID_HANDLE_VALUE) { if (!ReadFile(file, text, sizeof(text) - 1, &size, NULL)) size = 0; CloseHandle(file); }
        text[size] = 0;
    }
    if (name) HeapFree(GetProcessHeap(), 0, name);
    DeleteFileW(answer);
    return !strstr(text, "yes");
}

static BOOL read_value(HKEY root, const WCHAR *key, const WCHAR *name, WCHAR *value, DWORD count)
{
    HKEY handle;
    DWORD size = (count - 1) * sizeof(WCHAR), type;
    BOOL ok = FALSE;
    memset(value, 0, count * sizeof(WCHAR));
    if (RegOpenKeyExW(root, key, 0, KEY_READ | KEY_WOW64_64KEY, &handle)) return FALSE;
    ok = !RegQueryValueExW(handle, name, NULL, &type, (BYTE *)value, &size) && type == REG_SZ && *value;
    RegCloseKey(handle);
    return ok;
}

/* An empty VALUE deletes it. */
static void write_value(HKEY root, const WCHAR *key, const WCHAR *name, const WCHAR *value, REGSAM view)
{
    HKEY handle;
    if (RegCreateKeyExW(root, key, 0, NULL, 0, KEY_WRITE | view, NULL, &handle, NULL)) return;
    if (*value) RegSetValueExW(handle, name, 0, REG_SZ, (const BYTE *)value, (wcslen(value) + 1) * sizeof(WCHAR));
    else RegDeleteValueW(handle, name);
    RegCloseKey(handle);
}

static void own_instruments(WCHAR *path)
{
    GetSystemDirectoryW(path, MAX_PATH - 20);
    wcscat(path, L"\\drivers\\gm.dls");
}

static void set_instruments(const WCHAR *path)
{
    /* Each bitness of DirectMusic reads its own. */
    write_value(HKEY_LOCAL_MACHINE, MUSIC, L"GMFilePath", path, KEY_WOW64_32KEY);
    write_value(HKEY_LOCAL_MACHINE, MUSIC, L"GMFilePath", path, KEY_WOW64_64KEY);
}

static void choose_instruments(void)
{
    WCHAR path[MAX_PATH];
    if (choose(path, L"Choose instruments", L"DLS instruments\0*.dls\0")) set_instruments(path);
}

/* The logs of the session, on the desktop. */
static void write_report(void)
{
    WCHAR path[MAX_PATH], line[MAX_PATH * 4];
    char *name, *(CDECL *unix_name)(const WCHAR *) = (void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
    HANDLE file;
    if (!unix_name || !SHGetSpecialFolderPathW(NULL, path, CSIDL_DESKTOPDIRECTORY, TRUE) || wcslen(path) > MAX_PATH - 30) return;
    wcscat(path, L"\\YesterDesk report.txt");
    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    CloseHandle(file);
    if ((name = unix_name(path)) && !strpbrk(name, "'\"\\$`"))
    {
        swprintf(line, ARRAYSIZE(line), L"/usr/bin/env sh -c \"uname -a > '%hs'; tail -n 400 ${XDG_STATE_HOME:-$HOME/.local/state}/yesterdesk-nt/*.log >> '%hs' 2>&1\"", name, name);
        run(line, 10000);
        ShellExecuteW(window, NULL, path, NULL, NULL, SW_SHOWNORMAL);
    }
    if (name) HeapFree(GetProcessHeap(), 0, name);
}

static void show_dialog(HWND dialog)
{
    dialog_window = dialog;
    SendMessageW(dialog, WM_SETICON, ICON_SMALL, (LPARAM)icons[0]);
    SetForegroundWindow(dialog);
}

static void limit_changed(HWND dialog, BOOL write)
{
    BOOL monitor = IsDlgButtonChecked(dialog, IDC_MONITOR);
    int value = SendDlgItemMessageW(dialog, IDC_SLIDER, TBM_GETPOS, 0, 0), i;
    static const int parts[] = { IDC_LABEL, IDC_CHOSEN, IDC_SLIDER, IDC_LOWEST, IDC_HIGHEST };
    WCHAR text[16] = L"";
    for (i = 0; i < (int)ARRAYSIZE(parts); i++) EnableWindow(GetDlgItem(dialog, parts[i]), !monitor);
    if (value < NO_LIMIT) swprintf(text, 16, L"%d", value * STEP);
    SetDlgItemTextW(dialog, IDC_CHOSEN, *text ? text : L"No limit");
    if (write) write_value(HKEY_CURRENT_USER, DRIVER, L"FrameLimit", monitor ? L"monitor" : text, 0);
}

static unsigned monitor_rate(void)
{
    DEVMODEW mode = { .dmSize = sizeof(mode) };
    EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode);
    return mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : 60;
}

static INT_PTR CALLBACK limit_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam)
{
    WCHAR text[64];
    int value;
    (void)lparam;
    switch (message)
    {
    case WM_INITDIALOG:
        swprintf(text, 64, L"&Use monitor limit (%u Hz)", monitor_rate());
        SetDlgItemTextW(dialog, IDC_MONITOR, text);
        SendDlgItemMessageW(dialog, IDC_SLIDER, TBM_SETRANGE, FALSE, MAKELPARAM(LOWEST / STEP, NO_LIMIT));
        value = read_value(HKEY_CURRENT_USER, DRIVER, L"FrameLimit", text, 64) ? _wtoi(text) / STEP : NO_LIMIT;
        CheckDlgButton(dialog, IDC_MONITOR, text[0] == 'm');
        SendDlgItemMessageW(dialog, IDC_SLIDER, TBM_SETPOS, TRUE, text[0] == 'm' ? (int)monitor_rate() / STEP : value);
        limit_changed(dialog, FALSE);
        show_dialog(dialog);
        return TRUE;
    case WM_HSCROLL:
        limit_changed(dialog, TRUE);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDC_MONITOR) limit_changed(dialog, TRUE);
        if (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL) EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}

static INT_PTR CALLBACK com_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam)
{
    WCHAR text[256];
    switch (message)
    {
    case WM_INITDIALOG:
        SetWindowTextW(dialog, (const WCHAR *)lparam);
        read_value(HKEY_LOCAL_MACHINE, PORTS, (const WCHAR *)lparam, text, 256);
        SetDlgItemTextW(dialog, IDC_DEVICE, text);
        show_dialog(dialog);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wparam) == IDOK)
        {
            WCHAR name[8];
            GetWindowTextW(dialog, name, 8);
            GetDlgItemTextW(dialog, IDC_DEVICE, text, 256);
            write_value(HKEY_LOCAL_MACHINE, PORTS, name, text, KEY_WOW64_64KEY);
        }
        if (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL) EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}

/* The rates of the monitor at its resolution, each once. */
static void rates(HMENU menu)
{
    DEVMODEW now = { .dmSize = sizeof(now) }, mode = { .dmSize = sizeof(mode) };
    WCHAR text[32];
    DWORD i;
    EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &now);
    for (i = 0; EnumDisplaySettingsW(NULL, i, &mode); i++)
    {
        if (mode.dmPelsWidth != now.dmPelsWidth || mode.dmPelsHeight != now.dmPelsHeight || mode.dmBitsPerPel != now.dmBitsPerPel) continue;
        if (mode.dmDisplayFrequency <= 1 || GetMenuState(menu, RATE + mode.dmDisplayFrequency, MF_BYCOMMAND) != (UINT)-1) continue;
        swprintf(text, 32, L"%u Hz", (unsigned)mode.dmDisplayFrequency);
        AppendMenuW(menu, mode.dmDisplayFrequency == now.dmDisplayFrequency ? MF_CHECKED : 0, RATE + mode.dmDisplayFrequency, text);
    }
    if (!GetMenuItemCount(menu)) AppendMenuW(menu, MF_GRAYED, 0, L"The monitor does not say");
}

static void set_rate(DWORD rate)
{
    DEVMODEW mode = { .dmSize = sizeof(mode) };
    EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode);
    mode.dmDisplayFrequency = rate;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
    if (ChangeDisplaySettingsExW(NULL, &mode, NULL, CDS_UPDATEREGISTRY, NULL) != DISP_CHANGE_SUCCESSFUL)
        MessageBoxW(window, L"The monitor does not take this refresh rate.", L"YesterDesk", MB_ICONWARNING);
}

static HMENU below(HMENU menu, const WCHAR *name)
{
    HMENU created = CreatePopupMenu();
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)created, name);
    return created;
}

static int ask_menu(void)
{
    HMENU menu = CreatePopupMenu(), part, last;
    WCHAR text[MAX_PATH], own[MAX_PATH];
    POINT at;
    int chosen, i;
    BOOL others;

    part = below(menu, L"&File");
    AppendMenuW(part, 0, OPEN, L"&Open program...");
    part = below(menu, L"&Machine");
    AppendMenuW(part, 0, RESTART, L"&Restart...");
    AppendMenuW(part, 0, SECURITY, L"Send Ctrl+Alt+&Delete");
    AppendMenuW(part, microphone(FALSE) ? MF_CHECKED : 0, MICROPHONE, L"&Microphone");
    last = below(part, L"MIDI &instruments");
    own_instruments(own);
    others = read_value(HKEY_LOCAL_MACHINE, MUSIC, L"GMFilePath", text, MAX_PATH) && !wcsstr(_wcslwr(text), L"\\drivers\\gm.dls");
    AppendMenuW(last, others ? 0 : MF_CHECKED, INSTRUMENTS_OWN, L"&Those of Windows");
    AppendMenuW(last, others ? MF_CHECKED : 0, INSTRUMENTS_CHOOSE, L"&Choose instruments (DLS)...");
    AppendMenuW(part, MF_SEPARATOR, 0, NULL);
    AppendMenuW(part, 0, REPORT, L"&Write report");
    part = below(menu, L"&View");
    AppendMenuW(part, 0, LIMIT, L"Frame rate &limit...");
    rates(below(part, L"&Refresh rate"));
    part = below(menu, L"&Drives");
    AppendMenuW(part, 0, DISC, L"&Mount disc image...");
    last = below(part, L"&Serial ports");
    for (i = 1; i <= 4; i++)
    {
        swprintf(text, 32, L"COM&%d...", i);
        AppendMenuW(last, 0, COM + i, text);
    }
    part = below(menu, L"&Help");
    AppendMenuW(part, 0, ABOUT, L"&About YesterDesk");

    GetCursorPos(&at);
    /* The menu closes at a click elsewhere, and gets the keys, only from the
     * foreground, which Wine refuses to a program without input of its own. */
    if (!SetForegroundWindow(window) || GetForegroundWindow() != window) SwitchToThisWindow(window, TRUE);
    chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_RIGHTALIGN | TPM_BOTTOMALIGN, at.x, at.y, 0, window, NULL);
    PostMessageW(window, WM_NULL, 0, 0);
    DestroyMenu(menu);
    return chosen;
}

static void chosen(int what)
{
    WCHAR text[MAX_PATH];
    switch (what)
    {
    case 0: return;
    case OPEN: open_program(); return;
    case RESTART: restart_windows(); return;
    case SECURITY: task_manager(); return;
    case MICROPHONE: microphone(TRUE); return;
    case INSTRUMENTS_OWN: own_instruments(text); set_instruments(text); return;
    case INSTRUMENTS_CHOOSE: choose_instruments(); return;
    case REPORT: write_report(); return;
    case LIMIT: DialogBoxW(instance, MAKEINTRESOURCEW(IDD_LIMIT), NULL, limit_proc); return;
    case DISC:
        if (choose(text, L"Mount disc image", L"Disc images\0*.iso;*.cue;*.nrg;*.img;*.ima;*.flp;*.vfd\0All files\0*.*\0")) mount_disc(text);
        return;
    case ABOUT:
        MessageBoxW(window, L"YesterDesk\nWindows as the desktop of Linux.", L"About YesterDesk", MB_ICONINFORMATION | MB_SETFOREGROUND);
        return;
    }
    if (what > RATE) set_rate(what - RATE);
    else if (what > COM)
    {
        swprintf(text, 8, L"COM%d", what - COM);
        DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_COM), NULL, com_proc, (LPARAM)text);
    }
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == taskbar_created) { show_icon(NIM_ADD); return 0; }
    if (message == busy_message)
    {
        if (busy == !!wparam) return 0;
        busy = dot = !!wparam;
        if (busy) SetTimer(hwnd, 1, 500, NULL);
        else KillTimer(hwnd, 1);
        show_icon(NIM_MODIFY);
        return 0;
    }
    switch (message)
    {
    case WM_TIMER:
        dot = !dot;
        show_icon(NIM_MODIFY);
        return 0;
    case WM_ICON:
        /* One menu or dialog at a time. */
        if (lparam != WM_RBUTTONUP && lparam != WM_LBUTTONUP) return 0;
        if (open_dialog) SwitchToThisWindow(IsWindow(dialog_window) ? dialog_window : GetLastActivePopup(hwnd), TRUE);
        else
        {
            open_dialog = TRUE;
            chosen(ask_menu());
            open_dialog = FALSE;
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

int WINAPI wWinMain(HINSTANCE self, HINSTANCE previous, WCHAR *line, int show)
{
    WNDCLASSW class = { .lpfnWndProc = window_proc, .hInstance = self, .lpszClassName = L"YesterDeskTray" };
    int count, i;
    WCHAR **arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    MSG message;
    (void)previous; (void)line; (void)show;
    if (!arguments || count < 2) return 2;
    instance = self;
    restart_file = arguments[1];
    if (count > 2) security = arguments[2];
    InitCommonControls();
    for (i = 0; i < 3; i++) icons[i] = draw_icon(i > 0, i == 2);
    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    busy_message = RegisterWindowMessageW(L"YesterDeskBusy");
    RegisterClassW(&class);
    /* Not message-only: those do not hear of a new taskbar. */
    if (!(window = CreateWindowExW(WS_EX_TOOLWINDOW, class.lpszClassName, L"YesterDesk", WS_POPUP, 0, 0, 0, 0, NULL, NULL, self, NULL))) return 1;
    show_icon(NIM_ADD);
    while (GetMessageW(&message, NULL, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    show_icon(NIM_DELETE);
    return 0;
}
