/*
 * Windows' own Task Manager changes the priority class (Linux's nice value) and
 * the affinity of Linux processes, in all their threads, and learns when Linux
 * refuses; it reads their I/O counters. Like tests/task-manager-windows.c it
 * runs itself again as taskmgr.exe.
 *
 * Give it the name of a Linux process of this user with several threads, which
 * is at nice 0 (tests/linux-threads.c): task-manager-priority.exe NAME.
 * Linux lets an ordinary user lower a priority but not raise it again, unless
 * RLIMIT_NICE says otherwise: either answer is right.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned failures;

static void check(BOOL ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

static DWORD find(const char *name)
{
    LONG (WINAPI *query)(int, void *, ULONG, ULONG *) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll"), "NtQuerySystemInformation");
    const unsigned id_offset = sizeof(void *) == 8 ? 0x50 : 0x44, name_offset = sizeof(void *) == 8 ? 0x40 : 0x3c;
    ULONG size = 0x200000, length;
    BYTE *buffer = malloc(size), *process = buffer;
    WCHAR nameW[64];
    DWORD id = 0;
    LONG status = query(5, buffer, size, &length);
    MultiByteToWideChar(CP_ACP, 0, name, -1, nameW, 64);
    while (!status && !id)
    {
        const WCHAR *found = *(WCHAR **)(process + name_offset);
        if (found && !wcscmp(found, nameW)) id = *(DWORD *)(process + id_offset);
        if (!*(ULONG *)process) break;
        process += *(ULONG *)process;
    }
    free(buffer);
    return id;
}

static int task_manager(const char *name)
{
    static const DWORD classes[] = { BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS };
    static const DWORD raised[] = { NORMAL_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS, HIGH_PRIORITY_CLASS,
                                    REALTIME_PRIORITY_CLASS };
    DWORD id = find(name), other;
    DWORD_PTR mask, system, half;
    IO_COUNTERS io = {0};
    HANDLE process;
    unsigned i;

    check(id != 0, "the Linux process is in the list");
    process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_SET_INFORMATION, FALSE, id);
    check(process != NULL, "it can be opened");
    check(GetPriorityClass(process) == NORMAL_PRIORITY_CLASS, "its priority is normal");
    for (i = 0; i < ARRAYSIZE(classes); i++)
        check(SetPriorityClass(process, classes[i]) && GetPriorityClass(process) == classes[i], "a lower priority");
    for (i = 0; i < ARRAYSIZE(raised); i++)
    {
        SetLastError(0);
        if (SetPriorityClass(process, raised[i]))
            check(GetPriorityClass(process) == raised[i], "a higher one");
        else
            check(GetLastError() == ERROR_ACCESS_DENIED && GetPriorityClass(process) == (i ? raised[i - 1] : classes[1]),
                  "a higher one is refused");
        if (GetLastError()) break;
    }
    check(GetProcessAffinityMask(process, &mask, &system) && mask == system, "it runs on all processors");
    half = system & 0x5555;
    check(SetProcessAffinityMask(process, half) && GetProcessAffinityMask(process, &mask, &system) && mask == half,
          "on every other one");
    SetLastError(0);
    check(!SetProcessAffinityMask(process, 0) && GetLastError() == ERROR_INVALID_PARAMETER, "not on none");
    check(GetProcessIoCounters(process, &io) && io.ReadTransferCount, "its I/O");
    CloseHandle(process);

    if ((other = find("systemd")) || (other = find("init")))
    {
        process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_SET_INFORMATION, FALSE, other);
        SetLastError(0);
        check(!SetPriorityClass(process, IDLE_PRIORITY_CLASS) && GetLastError() == ERROR_ACCESS_DENIED,
              "another user's process is refused");
        SetLastError(0);
        check(!SetProcessAffinityMask(process, 1) && GetLastError() == ERROR_ACCESS_DENIED, "so is its affinity");
        io.ReadTransferCount = 1;
        check(GetProcessIoCounters(process, &io) && !io.ReadTransferCount, "its I/O is hidden");
        CloseHandle(process);
    }
    printf("%u failures\n", failures);
    return failures != 0;
}

int main(int argc, char **argv)
{
    char directory[MAX_PATH], self[MAX_PATH], copy[MAX_PATH], command[MAX_PATH + 64];
    STARTUPINFOA startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION information;
    DWORD code = 1;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) return 1;
    GetModuleFileNameA(NULL, self, MAX_PATH);
    if (!lstrcmpiA(strrchr(self, '\\') + 1, "taskmgr.exe")) return task_manager(argv[1]);
    if (!GetEnvironmentVariableA("YESTERDESK_NT_EXTERNAL_SHELL", copy, MAX_PATH))
    {
        printf("no external shell: skipped\n");
        return 0;
    }
    GetTempPathA(MAX_PATH, directory);
    lstrcatA(directory, "w4w-task-manager-priority");
    CreateDirectoryA(directory, NULL);
    snprintf(copy, sizeof(copy), "%s\\taskmgr.exe", directory);
    CopyFileA(self, copy, FALSE);
    snprintf(command, sizeof(command), "\"%s\" %s", copy, argv[1]);
    if (CreateProcessA(copy, command, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &information))
    {
        WaitForSingleObject(information.hProcess, INFINITE);
        GetExitCodeProcess(information.hProcess, &code);
    }
    DeleteFileA(copy);
    RemoveDirectoryA(directory);
    return code;
}
