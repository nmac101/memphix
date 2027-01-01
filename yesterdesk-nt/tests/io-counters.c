/*
 * The I/O counters of processes (GetProcessIoCounters and the list of
 * processes) and the disks' (SystemPerformanceInformation) are Linux's.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define MEGABYTES 8

static LONG (WINAPI *query)(int, void *, ULONG, ULONG *);
static unsigned failures;

static void check(BOOL ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++failures;
}

/* SYSTEM_PROCESS_INFORMATION ends with the I/O counters, before the threads. */
#define ID_OFFSET (sizeof(void *) == 8 ? 0x50 : 0x44)
#define IO_OFFSET (sizeof(void *) == 8 ? 0xd0 : 0x88)

static BOOL listed(DWORD id, IO_COUNTERS *io)
{
    ULONG size = 0x80000, length;
    BYTE *buffer = malloc(size), *process = buffer;
    BOOL ret = FALSE;
    LONG status = query(5, buffer, size, &length);
    while (!status && !ret)
    {
        if ((ret = *(DWORD *)(process + ID_OFFSET) == id)) memcpy(io, process + IO_OFFSET, sizeof(*io));
        if (!*(ULONG *)process) break;
        process += *(ULONG *)process;
    }
    free(buffer);
    return ret;
}

int main(int argc, char **argv)
{
    static char block[1 << 20];
    WCHAR directory[MAX_PATH], path[MAX_PATH], command[MAX_PATH + 16], self[MAX_PATH];
    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION child;
    IO_COUNTERS before, after, io = {0};
    LARGE_INTEGER disk[2][40];
    HANDLE file;
    DWORD size;
    unsigned i;

    setvbuf(stdout, NULL, _IONBF, 0);
    query = (void *)GetProcAddress(GetModuleHandleW(L"ntdll"), "NtQuerySystemInformation");
    if (argc == 1)
    {
        check(!query(2, disk[0], sizeof(disk[0]), &size) , "the computer's counters");
        check(GetProcessIoCounters(GetCurrentProcess(), &before), "this process's");
    }
    GetTempPathW(MAX_PATH, directory);
    GetTempFileNameW(directory, L"ioc", 0, path);
    file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    for (i = 0; i < MEGABYTES; i++) WriteFile(file, block, sizeof(block), &size, NULL);
    FlushFileBuffers(file);
    SetFilePointer(file, 0, NULL, FILE_BEGIN);
    for (i = 0; i < MEGABYTES / 2; i++) ReadFile(file, block, sizeof(block), &size, NULL);
    CloseHandle(file);
    DeleteFileW(path);
    if (argc > 1)
    {
        Sleep(3000);
        return 0;
    }
    GetProcessIoCounters(GetCurrentProcess(), &after);
    printf("read %llu in %llu, wrote %llu in %llu\n", after.ReadTransferCount - before.ReadTransferCount,
           after.ReadOperationCount - before.ReadOperationCount, after.WriteTransferCount - before.WriteTransferCount,
           after.WriteOperationCount - before.WriteOperationCount);
    check(after.WriteTransferCount - before.WriteTransferCount >= MEGABYTES << 20 &&
          after.WriteTransferCount - before.WriteTransferCount < (MEGABYTES + 1) << 20 &&
          after.WriteOperationCount - before.WriteOperationCount >= MEGABYTES, "what was written");
    check(after.ReadTransferCount - before.ReadTransferCount >= (MEGABYTES / 2) << 20 &&
          after.ReadTransferCount - before.ReadTransferCount < (MEGABYTES / 2 + 1) << 20 &&
          after.ReadOperationCount - before.ReadOperationCount >= MEGABYTES / 2, "what was read");
    check(listed(GetCurrentProcessId(), &io) && io.WriteTransferCount >= after.WriteTransferCount, "the list has them");
    query(2, disk[1], sizeof(disk[1]), &size);
    printf("disks: read %lld, wrote %lld\n", disk[1][1].QuadPart, disk[1][2].QuadPart);
    check(disk[1][1].QuadPart > 0 && disk[1][2].QuadPart >= disk[0][2].QuadPart, "the disks' bytes");

    GetModuleFileNameW(NULL, self, MAX_PATH);
    swprintf(command, ARRAYSIZE(command), L"\"%ls\" child", self);
    check(CreateProcessW(self, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &child), "another process");
    Sleep(2000);
    memset(&io, 0, sizeof(io));
    check(GetProcessIoCounters(child.hProcess, &io) && io.WriteTransferCount >= MEGABYTES << 20, "its counters");
    memset(&io, 0, sizeof(io));
    check(listed(child.dwProcessId, &io) && io.WriteTransferCount >= MEGABYTES << 20, "and in the list");
    WaitForSingleObject(child.hProcess, INFINITE);
    check(GetProcessIoCounters(child.hProcess, &io) && !io.WriteTransferCount, "zeros once it is gone");
    SetLastError(0);
    check(!GetProcessIoCounters((HANDLE)0xdead, &io) && GetLastError() == ERROR_INVALID_HANDLE, "no process");
    printf("%u failures\n", failures);
    return failures != 0;
}
