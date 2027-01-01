/* Play an event of the sound scheme: playsound.exe EVENT (SystemStart,
 * WindowsLogon, WindowsLogoff, SystemExit, ...), as XP and Windows 7 play them
 * at logon, log off and shut down. The scheme is the user's (Control Panel,
 * Sounds and Audio Devices or Sound), and an event without a sound plays
 * nothing. Waits until the sound ends. playsound.exe --no-startup: keeps Windows
 * 7's explorer, started next, from playing its startup sound, by the policy for
 * that, which the next event takes back. Public Win32 APIs only. */
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>

#ifndef KEY_WOW64_64KEY
#define KEY_WOW64_64KEY 0x0100
#endif
#define OURS 2 /* not zero, as the policy's own 1: that one stays */

static void startup_sound(BOOL play)
{
    static const WCHAR name[] = L"DisableStartupSound";
    DWORD value = 0, size = sizeof(value);
    HKEY key;

    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\System", 0, NULL, 0,
                        KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY, NULL, &key, NULL))
        return;
    RegQueryValueExW(key, name, NULL, NULL, (BYTE *)&value, &size);
    if (play && value == OURS) RegDeleteValueW(key, name);
    else if (!play && !value)
    {
        value = OURS;
        RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
    }
    RegCloseKey(key);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *command, int show)
{
    int argc;
    WCHAR **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)instance; (void)previous; (void)command; (void)show;
    if (!argv || argc < 2) return 2;
    if (!lstrcmpW(argv[1], L"--no-startup"))
    {
        startup_sound(FALSE);
        return 0;
    }
    int played = PlaySoundW(argv[1], NULL, SND_ALIAS | SND_SYNC | SND_NODEFAULT);
    if (!lstrcmpW(argv[1], L"WindowsLogon")) Sleep(5000); /* shortcut: explorer has read the policy by then, wait for its thread if an old computer needs longer */
    startup_sound(TRUE);
    return played ? 0 : 1;
}
