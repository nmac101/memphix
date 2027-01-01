/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* The Windows half of what this session does for Linux programs, one process for
 * each thing that the Linux half (session/linux-desktop.cpp) asks:
 *
 *   linux-desktop.exe --dialog      Open, Save As, Browse For Folder, a message box,
 *                                   or the list of what to share of the screen;
 *                                   also the files of sounds
 *   linux-desktop.exe --key NAME    what a key of the keyboard is for
 *   linux-desktop.exe --power NAME  suspend, resume or status: WM_POWERBROADCAST; with
 *                                   status also the power settings that windows follow
 *   linux-desktop.exe --session NAME
 *                                   lock or unlock: WM_WTSSESSION_CHANGE
 *   linux-desktop.exe --saver SECURE XID
 *                                   whether the program in front lets the screen saver
 *                                   start (session/screen.c): 1 yes, 0 no, as exit code
 *
 * The dialogs are those of comdlg32, shell32 and user32, so each version of Windows
 * shows its own. What to show comes on the standard input until its end, as UTF-8
 * texts that each end with a zero byte:
 *
 *   KIND OWNER NUMBER TITLE ...     KIND: open, several, save, folder, message, pick;
 *                                   OWNER: the X11 window that asks, in decimal
 *   message: NUMBER is MessageBox's type; then the text
 *   pick: the choices; NUMBER is not used
 *   sounds: keys of HKEY_CURRENT_USER; the answer is their Linux files, "" for none
 *   the others: NUMBER is the filter to start with; then the folder as a Linux path,
 *   the name, how many controls the program adds, for each what is on, its label and
 *   "check", or "list" and its rows with "" after them; and for each filter its name
 *   and its patterns ("*.txt;*.doc")
 *
 * The answer on the standard output, ended in the same way: a number (the button, the
 * choice or the filter), for open and save what is on in each control, then the Linux
 * paths that were chosen. Nothing: cancelled.
 *
 * The owner is the window of proxy.exe that has the title bar of the Linux window:
 * Windows keeps it from input as long as the dialog is there, as any owner.
 *
 * --key prints 1 when a player of Windows took the key. Public Win32 APIs only.
 * Built by bridge-wm/build.sh as .local/bridge/linux-desktop.exe. */
#define _WIN32_WINNT 0x0501
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "linux-desktop.h"
#include "../../yesterdesk-shared/portal/dialog_controls.h"

/* Japanese, or the English that every other language gets (session/linux-launch.c). */
#define T(english, japanese) (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE ? L##japanese : L##english)
#define CP_UNIXCP 65010
#define FILES 65536

static char *input;
static size_t left;

static void read_input(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    size_t room = 65536;
    DWORD got;

    input = malloc(room);
    while (input && ReadFile(in, input + left, (DWORD)(room - left), &got, NULL) && got)
    {
        left += got;
        if (left == room && !(input = realloc(input, room *= 2))) break;
    }
    if (!input || (left && input[left - 1])) ExitProcess(2);
}

/* The next text, NULL after the last. */
static const char *next(void)
{
    const char *text = input;

    if (!left) return NULL;
    input += strlen(text) + 1;
    left -= strlen(text) + 1;
    return text;
}

static WCHAR *next_wide(void)
{
    const char *text = next();
    int length = text ? MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0) : 0;
    WCHAR *wide = calloc(length + 1, sizeof(WCHAR));

    if (length && wide) MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, length);
    return wide ? wide : (WCHAR *)L"";
}

static void answer(const char *text)
{
    DWORD wrote;

    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text, (DWORD)strlen(text) + 1, &wrote, NULL);
}

static void answer_number(unsigned number)
{
    char text[16];

    wsprintfA(text, "%u", number);
    answer(text);
}

static BOOL answer_path(const WCHAR *path)
{
    typedef char *(CDECL *unix_file_name)(const WCHAR *);
    unix_file_name get = (unix_file_name)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
    char *name = get ? get(path) : NULL;

    if (!name) return FALSE;
    answer(name);
    HeapFree(GetProcessHeap(), 0, name);
    return TRUE;
}

/* The Windows path of a Linux one. */
static void dos_path(const char *unix_path, WCHAR *out, size_t size)
{
    typedef WCHAR *(CDECL *dos_file_name)(const char *);
    dos_file_name get = (dos_file_name)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_dos_file_name");
    WCHAR *name = get && unix_path && *unix_path ? get(unix_path) : NULL;

    *out = 0;
    if (!name) return;
    if (wcslen(name) < size) wcscpy(out, name);
    HeapFree(GetProcessHeap(), 0, name);
}

struct owner
{
    ULONG_PTR window;
    HWND found;
};

static BOOL CALLBACK find_owner(HWND hwnd, LPARAM param)
{
    struct owner *owner = (struct owner *)param;
    WCHAR name[32];

    if (!GetClassNameW(hwnd, name, 32) || wcscmp(name, L"YesterDeskNtProxy") ||
        (ULONG_PTR)GetWindowLongPtrW(hwnd, GWLP_USERDATA) != owner->window) return TRUE;
    owner->found = hwnd;
    return FALSE;
}

static int CALLBACK folder_shown(HWND hwnd, UINT message, LPARAM lparam, LPARAM folder)
{
    (void)lparam;
    if (message == BFFM_INITIALIZED && *(const WCHAR *)folder) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, folder);
    return 0;
}

static void browse(HWND owner, const WCHAR *title)
{
    static WCHAR folder[MAX_PATH], path[MAX_PATH];
    BROWSEINFOW info = {0};
    ITEMIDLIST *item;

    dos_path(next(), folder, MAX_PATH);
    info.hwndOwner = owner;
    info.lpszTitle = title;
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    info.lpfn = folder_shown;
    info.lParam = (LPARAM)folder;
    OleInitialize(NULL);
    if (!(item = SHBrowseForFolderW(&info))) return;
    if (SHGetPathFromIDListW(item, path))
    {
        answer_number(0);
        answer_path(path);
    }
    CoTaskMemFree(item);
}

/* 0, or why a file cannot be made or written as PATH. */
static DWORD cannot_write(const WCHAR *path)
{
    HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD error;

    if (file != INVALID_HANDLE_VALUE)
    {
        CloseHandle(file);
        return 0;
    }
    error = GetLastError();
    if (error != ERROR_FILE_NOT_FOUND) return error;
    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (file == INVALID_HANDLE_VALUE) return GetLastError();
    CloseHandle(file);
    return 0;
}

/* What the program adds to its dialog. */
static void read_controls(void)
{
    static WCHAR rows[FILES];
    WCHAR *at = rows, *text;
    const char *count = next(), *active, *kind;
    int i;

    for (i = 0; count && i < atoi(count) && (active = next()); ++i)
    {
        WCHAR *label = next_wide();
        BOOL list = (kind = next()) && !strcmp(kind, "list"), shown = i < CONTROLS;

        if (shown)
        {
            controls[i].active = atoi(active);
            controls[i].label = label;
            controls[i].rows = list ? at : NULL;
            control_count = i + 1;
        }
        while (list && *(text = next_wide()))
            if (shown && at + wcslen(text) + 2 < rows + FILES)
            {
                wcscpy(at, text);
                at += wcslen(text) + 1;
            }
        if (list && shown && at + 1 < rows + FILES) *at++ = 0;
    }
}

static void files(HWND owner, const WCHAR *title, unsigned index, BOOL save, BOOL several)
{
    static WCHAR names[FILES], folder[MAX_PATH], path[MAX_PATH * 2], filter[FILES], extension[16];
    WCHAR *at = filter, *end = filter + FILES - 2, *text, *dot, *name, *why = NULL;
    OPENFILENAMEW info = {0};
    DWORD error;

    dos_path(next(), folder, MAX_PATH);
    text = next_wide();
    if (wcslen(text) < MAX_PATH) wcscpy(names, text);
    read_controls();
    dot = wcsrchr(names, '.');
    if (dot && wcslen(dot) < ARRAYSIZE(extension)) wcscpy(extension, dot + 1);
    while (left)
    {
        text = next_wide();
        if (at + wcslen(text) + 1 >= end) break;
        wcscpy(at, text);
        at += wcslen(text) + 1;
    }
    info.lStructSize = sizeof(info);
    info.hwndOwner = owner;
    info.lpstrFilter = at == filter ? NULL : filter;
    info.nFilterIndex = index + 1;
    info.lpstrFile = names;
    info.nMaxFile = FILES;
    info.lpstrInitialDir = folder;
    info.lpstrTitle = *title ? title : NULL;
    info.lpstrDefExt = *extension ? extension : NULL;
    info.Flags = OFN_EXPLORER | OFN_ENABLESIZING | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                 (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST) | (several ? OFN_ALLOWMULTISELECT : 0);
    for (;;)
    {
        if (control_count && (info.hInstance = controls_template()))
        {
            info.Flags |= CONTROL_FLAGS;
            info.lpfnHook = (LPOFNHOOKPROC)(void *)controls_hook;
        }
        if (!(save ? GetSaveFileNameW(&info) : GetOpenFileNameW(&info))) return;
        if (!save || !(error = cannot_write(names))) break;
        /* As Windows says it, in its language. */
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, error, 0,
                       (WCHAR *)&why, 0, NULL);
        _snwprintf(path, ARRAYSIZE(path) - 1, L"%ls\n%ls", names, why ? why : L"");
        MessageBoxW(owner, path, info.lpstrTitle, MB_OK | MB_ICONWARNING);
        LocalFree(why);
        why = NULL;
    }
    answer_number(info.nFilterIndex ? info.nFilterIndex - 1 : 0);
    for (int i = 0; i < (int)control_count; ++i)
    {
        char number[16];

        wsprintfA(number, "%d", controls[i].active);
        answer(number);
    }
    /* Of several the first is their folder. */
    name = names + wcslen(names) + 1;
    if (!several || !*name)
    {
        answer_path(names);
        return;
    }
    for (; *name; name += wcslen(name) + 1)
    {
        _snwprintf(path, ARRAYSIZE(path) - 1, L"%ls%ls%ls", names, names[wcslen(names) - 1] == '\\' ? L"" : L"\\", name);
        answer_path(path);
    }
}

/* The files that the keys name as their default values. */
static void sounds(void)
{
    WCHAR value[MAX_PATH], path[MAX_PATH];

    while (left)
    {
        DWORD size = sizeof(value);

        if (SHGetValueW(HKEY_CURRENT_USER, next_wide(), NULL, NULL, value, &size) || !*value ||
            !ExpandEnvironmentStringsW(value, path, MAX_PATH) ||
            (!wcschr(path, '\\') && !SearchPathW(L"C:\\windows\\media", value, NULL, MAX_PATH, path, NULL)) ||
            GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES || !answer_path(path)) answer("");
    }
}

static INT_PTR CALLBACK pick_procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    HWND list = GetDlgItem(hwnd, PICK_LIST);

    switch (message)
    {
    case WM_INITDIALOG:
        SetWindowTextW(hwnd, (const WCHAR *)lparam);
        SetDlgItemTextW(hwnd, PICK_TEXT, T("&Choose what to share:", "共有するものを選んでください(&C):"));
        SetDlgItemTextW(hwnd, IDCANCEL, T("Cancel", "キャンセル"));
        while (left) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)next_wide());
        SendMessageW(list, LB_SETCURSEL, 0, 0);
        SetForegroundWindow(hwnd);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wparam) == PICK_LIST && HIWORD(wparam) == LBN_DBLCLK) wparam = IDOK;
        if (wparam == IDOK) EndDialog(hwnd, 1 + SendMessageW(list, LB_GETCURSEL, 0, 0));
        else if (wparam == IDCANCEL) EndDialog(hwnd, 0);
        return TRUE;
    }
    return FALSE;
}

static int dialog(HINSTANCE instance)
{
    const char *kind, *window, *number;
    struct owner owner = {0};
    WCHAR *title;
    INT_PTR chosen;

    read_input();
    kind = next();
    window = next();
    number = next();
    if (!kind || !window || !number) return 2;
    title = next_wide();
    owner.window = strtoul(window, NULL, 10);
    if (owner.window) EnumWindows(find_owner, (LPARAM)&owner);
    if (!strcmp(kind, "message"))
        /* In front, as the program that asks may have no window at all. */
        answer_number(MessageBoxW(owner.found, next_wide(), title, strtoul(number, NULL, 10) | MB_SETFOREGROUND));
    else if (!strcmp(kind, "pick"))
    {
        chosen = DialogBoxParamW(instance, MAKEINTRESOURCEW(PICK), owner.found, pick_procedure, (LPARAM)title);
        if (chosen > 0) answer_number((unsigned)chosen - 1);
    }
    else if (!strcmp(kind, "sounds")) sounds();
    else if (!strcmp(kind, "folder")) browse(owner.found, title);
    else files(owner.found, title, strtoul(number, NULL, 10), !strcmp(kind, "save"), !strcmp(kind, "several"));
    return 0;
}

/* The players of Windows take the key as WM_APPCOMMAND; Media Player 6.4 knows only
 * the commands of its own menu. */
static BOOL player(unsigned command, unsigned old_command)
{
    HWND window = FindWindowW(L"WMPlayerApp", NULL);

    if (window) return PostMessageW(window, WM_APPCOMMAND, (WPARAM)window, MAKELPARAM(0, command));
    window = FindWindowW(L"Media Player 2", NULL);
    return window && PostMessageW(window, WM_COMMAND, old_command, 0);
}

static void open(const WCHAR *what, const WCHAR *argument)
{
    ShellExecuteW(NULL, NULL, what, argument, NULL, SW_SHOWNORMAL);
}

static int key(const WCHAR *name)
{
    static const struct { const WCHAR *name; unsigned command, old_command; } players[] = {
        {L"PlayPause", APPCOMMAND_MEDIA_PLAY_PAUSE, 3047}, {L"Stop", APPCOMMAND_MEDIA_STOP, 3048},
        {L"Previous", APPCOMMAND_MEDIA_PREVIOUSTRACK, 3049}, {L"Next", APPCOMMAND_MEDIA_NEXTTRACK, 3050}};
    WCHAR shell[MAX_PATH], program[MAX_PATH];
    DWORD size;
    size_t i;

    for (i = 0; i < ARRAYSIZE(players); i++)
        if (!wcscmp(name, players[i].name))
        {
            answer_number(player(players[i].command, players[i].old_command));
            return 0;
        }
    if (!wcscmp(name, L"web")) open(L"iexplore.exe", NULL);
    else if (!wcscmp(name, L"mail")) open(L"mailto:", NULL);
    else if (!wcscmp(name, L"calculator")) open(L"calc.exe", NULL);
    else if (!wcscmp(name, L"media"))
    {
        /* The path that Setup registers, of the newest player that is there. */
        size = sizeof(program);
        if (SHGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\wmplayer.exe", NULL,
                        NULL, program, &size)) wcscpy(program, L"mplayer2.exe");
        open(program, NULL);
    }
    else
    {
        static const struct { const WCHAR *name, *folder; int id; } folders[] = {
            {L"documents", L"/n,::{450D8FBA-AD25-11D0-98A8-0800361B1103}", 0}, {L"computer", L"/n,::{20D04FE0-3AEA-1069-A2D8-08002B30309D}", 0},
            {L"pictures", NULL, CSIDL_MYPICTURES}, {L"music", NULL, CSIDL_MYMUSIC}};
        WCHAR folder[MAX_PATH], argument[MAX_PATH + 8];

        /* A folder of the shell's own explorer (session/shells.c). */
        size = GetEnvironmentVariableW(L"YESTERDESK_NT_FOLDER_SHELL", shell, MAX_PATH);
        if (!size || size >= MAX_PATH) wcscpy(shell, L"explorer.exe");
        for (i = 0; i < ARRAYSIZE(folders); i++)
        {
            if (wcscmp(name, folders[i].name)) continue;
            if (folders[i].folder) open(shell, folders[i].folder);
            else if (!SHGetFolderPathW(NULL, folders[i].id, NULL, SHGFP_TYPE_CURRENT, folder))
            {
                wsprintfW(argument, L"/n,\"%s\"", folder);
                open(shell, argument);
            }
        }
    }
    return 0;
}

/* EnumWindows leaves out the message-only windows, with which many programs listen. */
static void each_window(WNDENUMPROC what, LPARAM param)
{
    HWND window = NULL, next;

    EnumWindows(what, param);
    for (; (next = FindWindowExW(HWND_MESSAGE, window, NULL, NULL)); window = next) what(next, param);
}

/* A value that windows follow with RegisterPowerSettingNotification (Wine patch
 * user32-win32u-power-setting-notifications): each has the last one, and 1, as a property. */
struct setting
{
    const WCHAR *property;
    struct { GUID setting; DWORD size, value; } change; /* POWERBROADCAST_SETTING */
};

static BOOL CALLBACK tell_setting(HWND hwnd, LPARAM param)
{
    struct setting *setting = (struct setting *)param;
    DWORD_PTR last = (DWORD_PTR)GetPropW(hwnd, setting->property), now = (DWORD_PTR)setting->change.value + 1, result;

    if (last && last != now && SetPropW(hwnd, setting->property, (HANDLE)now))
        SendMessageTimeoutW(hwnd, WM_POWERBROADCAST, 0x8013 /* PBT_POWERSETTINGCHANGE */, (LPARAM)&setting->change,
                            SMTO_ABORTIFHUNG, 1000, &result);
    return TRUE;
}

static void settings(void)
{
    struct setting source = {L"YesterDeskNtPowerSource",
        {{0x5d3e9a59, 0xe9d5, 0x4b00, {0xa6, 0xbd, 0xff, 0x34, 0xff, 0x51, 0x65, 0x48}}, sizeof(DWORD), 0}};
    struct setting percentage = {L"YesterDeskNtBatteryPercentage",
        {{0xa7ad8041, 0xb45a, 0x4cae, {0x87, 0xa3, 0xee, 0xcb, 0xb4, 0x68, 0xa9, 0xe1}}, sizeof(DWORD), 0}};
    SYSTEM_POWER_STATUS status;

    if (!GetSystemPowerStatus(&status)) return;
    source.change.value = status.ACLineStatus == 0;
    each_window(tell_setting, (LPARAM)&source);
    percentage.change.value = status.BatteryLifePercent;
    if (status.BatteryLifePercent <= 100) each_window(tell_setting, (LPARAM)&percentage);
}

/* A window that asked for it with WTSRegisterSessionNotification (Wine patch
 * wtsapi32-session-notifications) */
static BOOL CALLBACK tell_session(HWND hwnd, LPARAM event)
{
    DWORD session = 0;

    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    if (GetPropW(hwnd, L"YesterDeskNtSessionNotify")) PostMessageW(hwnd, WM_WTSSESSION_CHANGE, (WPARAM)event, session);
    return TRUE;
}

static int session(const WCHAR *name)
{
    each_window(tell_session, wcscmp(name, L"lock") ? WTS_SESSION_UNLOCK : WTS_SESSION_LOCK);
    return 0;
}

static int power(const WCHAR *name)
{
    static const struct { const WCHAR *name; WPARAM event; } events[] = {
        {L"suspend", PBT_APMSUSPEND}, {L"resume", PBT_APMRESUMEAUTOMATIC}, {L"resume", PBT_APMRESUMESUSPEND}, {L"status", PBT_APMPOWERSTATUSCHANGE}};
    DWORD_PTR result;
    size_t i;

    /* A hung program must not hold the others up: logind waits five seconds at most. */
    for (i = 0; i < ARRAYSIZE(events); i++)
        if (!wcscmp(name, events[i].name))
            SendMessageTimeoutW(HWND_BROADCAST, WM_POWERBROADCAST, events[i].event, 0, SMTO_ABORTIFHUNG, 1000, &result);
    if (!wcscmp(name, L"status")) settings();
    return 0;
}

/* As Windows asks the active window before a screen saver: WM_SYSCOMMAND with
 * SC_SCREENSAVE, which a program refuses by not passing it to DefWindowProc. That
 * takes the property away (Wine patch dlls-external-screen-saver-question), as the
 * answer of the message says nothing. A Linux window in front (XID, the active X
 * window) has no say, nor has a hung program. */
static int saver(const WCHAR *arguments)
{
    static const WCHAR asked[] = L"YesterDeskNtSaver";
    WCHAR *end;
    BOOL secure = wcstoul(arguments, &end, 10) != 0;
    struct owner linux_window = {wcstoul(end, NULL, 10), NULL};
    HWND window = GetForegroundWindow();
    DWORD_PTR result;
    BOOL answered;

    if (linux_window.window) EnumWindows(find_owner, (LPARAM)&linux_window);
    if (linux_window.found || !window || !IsWindowEnabled(window) || !SetPropW(window, asked, (HANDLE)1)) return 1;
    /* SCF_ISSECURE is 1. */
    answered = SendMessageTimeoutW(window, WM_SYSCOMMAND, SC_SCREENSAVE | secure, 0, SMTO_ABORTIFHUNG, 2000, &result) != 0;
    return !RemovePropW(window, asked) || !answered;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *line, int show)
{
    (void)previous; (void)show;
    if (!wcscmp(line, L"--dialog")) return dialog(instance);
    if (!wcsncmp(line, L"--key ", 6)) return key(line + 6);
    if (!wcsncmp(line, L"--power ", 8)) return power(line + 8);
    if (!wcsncmp(line, L"--saver ", 8)) return saver(line + 8);
    if (!wcsncmp(line, L"--session ", 10)) return session(line + 10);
    return 2;
}
