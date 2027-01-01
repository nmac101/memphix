/* What Windows programs hear of power and of the session's lock:
 *
 *   power-notify           checks the registrations and the messages right after them
 *   power-notify listen    prints each message for 8 seconds (tests/power-notify.sh)
 *   power-notify role      prints PowerDeterminePlatformRole */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <wtsapi32.h>
#include <stdio.h>
#include <string.h>

#ifndef PBT_POWERSETTINGCHANGE
#define PBT_POWERSETTINGCHANGE 0x8013
#endif
static const GUID source = {0x5d3e9a59,0xe9d5,0x4b00,{0xa6,0xbd,0xff,0x34,0xff,0x51,0x65,0x48}},
    percentage = {0xa7ad8041,0xb45a,0x4cae,{0x87,0xa3,0xee,0xcb,0xb4,0x68,0xa9,0xe1}},
    monitor = {0x02731015,0x4510,0x4526,{0x99,0xe6,0xe5,0xa1,0x7e,0xbd,0x1a,0xea}},
    personality = {0x245d8541,0x3943,0x4422,{0xb0,0x25,0x13,0xa7,0x84,0xf6,0x79,0xb7}},
    typical = {0x381b4222,0xf694,0x41f0,{0x96,0x85,0xff,0x5b,0xb2,0x60,0xdf,0x2e}};
static unsigned failures, got_source = ~0u, got_percentage = ~0u, got_monitor = ~0u, got_typical = ~0u, registering;

static void check(BOOL ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_POWERBROADCAST && wparam == PBT_POWERSETTINGCHANGE)
    {
        POWERBROADCAST_SETTING *setting = (POWERBROADCAST_SETTING *)lparam;
        DWORD value = *(DWORD *)setting->Data;

        if (registering) printf("FAIL: within the call\n"), ++failures;
        if (IsEqualGUID(&setting->PowerSetting, &source)) printf("source %u\n", got_source = value);
        if (IsEqualGUID(&setting->PowerSetting, &percentage)) printf("percentage %u\n", got_percentage = value);
        if (IsEqualGUID(&setting->PowerSetting, &monitor)) printf("monitor %u\n", got_monitor = value);
        if (IsEqualGUID(&setting->PowerSetting, &personality))
            got_typical = setting->DataLength == sizeof(GUID) && IsEqualGUID((GUID *)setting->Data, &typical);
        return TRUE;
    }
    if (message == WM_POWERBROADCAST) printf("power event %u\n", (unsigned)wparam);
    if (message == WM_WTSSESSION_CHANGE) printf("session %u, id %d\n", (unsigned)wparam, (int)lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static void pump(DWORD time)
{
    DWORD start = GetTickCount();
    MSG message;

    for (; GetTickCount() - start < time; Sleep(10))
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
}

int main(int argc, char **argv)
{
    WNDCLASSW class = {0};
    HWND window;
    HPOWERNOTIFY one, two, three, four;
    SYSTEM_POWER_STATUS status;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1 && !strcmp(argv[1], "role"))
    {
        int (WINAPI *role)(void) = (void *)GetProcAddress(LoadLibraryA("powrprof.dll"), "PowerDeterminePlatformRole");
        printf("role %d\n", role());
        return 0;
    }
    class.lpfnWndProc = procedure;
    class.hInstance = GetModuleHandleW(NULL);
    class.lpszClassName = L"PowerNotify";
    RegisterClassW(&class);
    /* Programs often listen with a message-only window. */
    window = CreateWindowW(class.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, class.hInstance, NULL);
    registering = 1;
    one = RegisterPowerSettingNotification(window, &source, 0);
    two = RegisterPowerSettingNotification(window, &percentage, 0);
    three = RegisterPowerSettingNotification(window, &monitor, 0);
    four = RegisterPowerSettingNotification(window, &personality, 0);
    registering = 0;
    check(one && two && three && four, "power settings: registered");
    check(WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION), "session: registered");
    check(WTSRegisterSessionNotification(window, NOTIFY_FOR_ALL_SESSIONS), "session: once more");
    if (argc > 1 && !strcmp(argv[1], "listen"))
    {
        pump(8000);
        return 0;
    }
    pump(1000);
    GetSystemPowerStatus(&status);
    check(got_source == (status.ACLineStatus == 0), "the power source comes right away");
    check(got_percentage == (status.BatteryLifePercent == 255 ? ~0u : status.BatteryLifePercent), "the battery's charge, with a battery");
    check(got_monitor == 1, "the monitor is on");
    check(got_typical == 1, "the scheme's personality: balanced");
    check(UnregisterPowerSettingNotification(one) && UnregisterPowerSettingNotification(two) &&
          UnregisterPowerSettingNotification(three) && UnregisterPowerSettingNotification(four), "unregistered");
    check(!RegisterPowerSettingNotification((HWND)0x1234, &source, 0), "no window");
    check(WTSUnRegisterSessionNotification(window) && WTSUnRegisterSessionNotification(window), "session: unregistered twice");
    check(!WTSUnRegisterSessionNotification(window), "but no more");
    check(!WTSRegisterSessionNotification((HWND)0x1234, 0), "session: no window");
    printf("%u failures\n", failures);
    return failures != 0;
}
