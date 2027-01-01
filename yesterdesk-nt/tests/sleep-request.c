/*
 * SetSystemPowerState, powrprof's SetSuspendState and NtInitiatePowerAction ask
 * the session's settings helper (YESTERDESK_NT_SETTINGS) for standby and for
 * hibernation, and tell when it fails.
 *
 * NEVER run it with the real helper: the computer would sleep. Give it a script:
 *   echo "$*" >> /tmp/sleep-request.log; sleep 1; test ! -e /tmp/sleep-request.fail
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static unsigned failures;

static void check(BOOL ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

/* The only line in the helper's log is LINE; empty the log. */
static BOOL asked(const char *line)
{
    static const WCHAR log[] = L"\\\\?\\unix\\tmp\\sleep-request.log";
    char text[256] = "";
    DWORD size = 0;
    HANDLE file = CreateFileW(log, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        ReadFile(file, text, sizeof(text) - 1, &size, NULL);
        CloseHandle(file);
        DeleteFileW(log);
    }
    if (size) text[size - 1] = 0;  /* the line feed; one of a second line stays */
    return !strcmp(text, line);
}

int main(void)
{
    static const WCHAR fail[] = L"\\\\?\\unix\\tmp\\sleep-request.fail";
    LONG (WINAPI *initiate)(int, int, ULONG, BOOLEAN);
    BOOLEAN (WINAPI *suspend)(BOOLEAN, BOOLEAN, BOOLEAN);
    char helper[MAX_PATH];
    DWORD start;

    setvbuf(stdout, NULL, _IONBF, 0);
    initiate = (void *)GetProcAddress(GetModuleHandleW(L"ntdll"), "NtInitiatePowerAction");
    suspend = (void *)GetProcAddress(LoadLibraryW(L"powrprof"), "SetSuspendState");
    if (!GetEnvironmentVariableA("YESTERDESK_NT_SETTINGS", helper, sizeof(helper)))
    {
        check(SetSystemPowerState(TRUE, FALSE) && suspend(FALSE, FALSE, FALSE), "without a helper nothing happens");
        check(initiate(2, 2, 0, FALSE) == (LONG)0xC0000002, "and the system call says so");
        return failures != 0;
    }
    if (!strstr(helper, "sleep-request"))
    {
        printf("the helper is not the test's: skipped\n");
        return 0;
    }
    asked("");
    check(SetSystemPowerState(TRUE, FALSE) && asked("sleep suspend"), "SetSystemPowerState: standby");
    check(SetSystemPowerState(FALSE, TRUE) && asked("sleep hibernate"), "SetSystemPowerState: hibernation");
    check(suspend(FALSE, FALSE, FALSE) && asked("sleep suspend"), "SetSuspendState: standby");
    check(suspend(TRUE, FALSE, FALSE) && asked("sleep hibernate"), "SetSuspendState: hibernation");
    start = GetTickCount();
    check(!initiate(2, 2, 0, FALSE) && asked("sleep suspend"), "PowerActionSleep");
    check(GetTickCount() - start >= 900, "waits for the system to wake up");
    start = GetTickCount();
    check(!initiate(3, 5, 0, TRUE), "PowerActionHibernate");
    check(GetTickCount() - start < 900, "does not wait when asynchronous");
    Sleep(500);
    check(asked("sleep hibernate"), "and is done");
    check(initiate(4, 6, 0, FALSE) == (LONG)0xC0000002 && asked(""), "PowerActionShutdown is not sleep");
    CloseHandle(CreateFileW(fail, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL));
    SetLastError(0);
    check(!SetSystemPowerState(TRUE, FALSE) && GetLastError() == ERROR_ACCESS_DENIED, "SetSystemPowerState tells of a failure");
    SetLastError(0);
    check(!suspend(FALSE, FALSE, FALSE) && GetLastError() == ERROR_ACCESS_DENIED, "and SetSuspendState");
    DeleteFileW(fail);
    asked("");
    printf("%u failures\n", failures);
    return failures != 0;
}
