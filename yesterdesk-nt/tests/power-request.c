/* PowerCreateRequest, PowerSetRequest and PowerClearRequest: counts, errors and, with
 * "hold SECONDS", a request for the display that ends with its handle; the program goes
 * on as long again (tests/awake-state.sh). */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { ULONG Version; DWORD Flags; union { struct { HMODULE module; ULONG id, count; WCHAR **strings; } Detailed; WCHAR *Simple; } Reason; } CONTEXT_;
enum { DISPLAY, SYSTEM };
static HANDLE (WINAPI *create)(CONTEXT_ *);
static BOOL (WINAPI *set)(HANDLE, int), (WINAPI *clear)(HANDLE, int);
static unsigned failures;

static void check(BOOL ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

int main(int argc, char **argv)
{
    HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
    WCHAR reason[] = L"test";
    CONTEXT_ context = {0, 1 /* POWER_REQUEST_CONTEXT_SIMPLE_STRING */};
    HANDLE request, copy, event;

    setvbuf(stdout, NULL, _IONBF, 0);
    GetDesktopWindow();  /* there is no idle time to hold without a desktop */
    create = (void *)GetProcAddress(kernel32, "PowerCreateRequest");
    set = (void *)GetProcAddress(kernel32, "PowerSetRequest");
    clear = (void *)GetProcAddress(kernel32, "PowerClearRequest");
    if (!create || !set || !clear) return puts("skipped: before Windows 7"), 0;
    context.Reason.Simple = reason;
    request = create(&context);
    check(request && request != INVALID_HANDLE_VALUE, "create");
    if (argc == 3 && !strcmp(argv[1], "hold"))
    {
        check(set(request, DISPLAY), "set");
        check(set(request, DISPLAY), "set twice");
        check(clear(request, DISPLAY), "clear once");
        Sleep(atoi(argv[2]) * 1000);
        CloseHandle(request);
        printf("closed\n");
        Sleep(atoi(argv[2]) * 1000);
        return failures != 0;
    }
    check(!clear(request, SYSTEM), "clear of what is not set fails");
    check(set(request, SYSTEM) && set(request, SYSTEM), "a request counts");
    check(clear(request, SYSTEM) && clear(request, SYSTEM), "and is cleared as often");
    check(!clear(request, SYSTEM), "but no more");
    check(!set(request, 77) && GetLastError() == ERROR_INVALID_PARAMETER, "an unknown type");
    event = CreateEventW(NULL, TRUE, FALSE, NULL);
    check(!set(event, SYSTEM) && GetLastError() == ERROR_INVALID_HANDLE, "another handle");
    check(DuplicateHandle(GetCurrentProcess(), request, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS) &&
          CloseHandle(request) && set(copy, SYSTEM) && CloseHandle(copy), "a duplicate of the handle");
    check(!set(copy, SYSTEM) && GetLastError() == ERROR_INVALID_HANDLE, "a closed handle");
    context.Version = 5;
    SetLastError(0);
    check(create(&context) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_INVALID_PARAMETER, "an unknown version");
    printf("%u failures\n", failures);
    return failures != 0;
}
