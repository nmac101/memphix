/*
 * SetThreadExecutionState: each thread has its own state, which the function
 * returns as it was before, and a state with ES_CONTINUOUS holds the idle time
 * of the X server off until it is set again or the thread ends.
 *
 * With "hold SECONDS" a thread asks for the display that long and ends; the
 * program goes on as long again. tests/x-idle.c shows the idle time meanwhile.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef ES_AWAYMODE_REQUIRED
#define ES_AWAYMODE_REQUIRED 0x40
#endif

static unsigned failures;

static void check(BOOL ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

static DWORD WINAPI other_thread(void *arg)
{
    return SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
}

static DWORD WINAPI hold(void *arg)
{
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
    Sleep((DWORD)(DWORD_PTR)arg * 1000);
    return 0;
}

int main(int argc, char **argv)
{
    const EXECUTION_STATE system = ES_CONTINUOUS | ES_SYSTEM_REQUIRED;
    HANDLE thread;
    DWORD state;

    setvbuf(stdout, NULL, _IONBF, 0);
    GetDesktopWindow();  /* there is no idle time to hold without a desktop */
    if (argc == 3 && !strcmp(argv[1], "hold"))
    {
        int seconds = atoi(argv[2]);
        thread = CreateThread(NULL, 0, hold, (void *)(DWORD_PTR)seconds, 0, NULL);
        WaitForSingleObject(thread, INFINITE);
        printf("the thread ended\n");
        Sleep(seconds * 1000);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "once"))
    {
        check(SetThreadExecutionState(ES_SYSTEM_REQUIRED) == ES_CONTINUOUS, "reset once");
        return 0;
    }
    check(SetThreadExecutionState(system) == ES_CONTINUOUS, "nothing was required at first");
    thread = CreateThread(NULL, 0, other_thread, NULL, 0, NULL);
    WaitForSingleObject(thread, INFINITE);
    GetExitCodeThread(thread, &state);
    check(state == ES_CONTINUOUS, "nor by another thread");
    check(SetThreadExecutionState(ES_DISPLAY_REQUIRED) == system, "the state is the thread's own");
    check(SetThreadExecutionState(ES_DISPLAY_REQUIRED) == system, "a state for once does not stay");
    check(!SetThreadExecutionState(ES_CONTINUOUS | ES_USER_PRESENT), "ES_USER_PRESENT is refused");
    check(!SetThreadExecutionState(ES_AWAYMODE_REQUIRED), "ES_AWAYMODE_REQUIRED without ES_CONTINUOUS too");
    check(SetThreadExecutionState(ES_CONTINUOUS) == system, "they changed nothing");
    check(SetThreadExecutionState(ES_CONTINUOUS) == ES_CONTINUOUS, "nothing is required any more");
    printf("%u failures\n", failures);
    return failures != 0;
}
