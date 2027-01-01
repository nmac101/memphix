/*
 * ProcessorInformation (PROCESSOR_POWER_INFORMATION): CurrentMhz is the clock
 * of the moment that Linux's cpufreq gives, within the limits it gives too.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { ULONG Number, MaxMhz, CurrentMhz, MhzLimit, MaxIdleState, CurrentIdleState; } SPEED;

static ULONG khz(unsigned cpu, const char *name)
{
    char path[128], text[32] = "";
    HANDLE file;
    DWORD size;
    snprintf(path, sizeof(path), "\\\\?\\unix\\sys\\devices\\system\\cpu\\cpu%u\\cpufreq\\%s", cpu, name);
    file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    ReadFile(file, text, sizeof(text) - 1, &size, NULL);
    CloseHandle(file);
    return strtoul(text, NULL, 10);
}

int main(void)
{
    LONG (WINAPI *power)(int, void *, ULONG, void *, ULONG) =
        (void *)GetProcAddress(GetModuleHandleW(L"ntdll"), "NtPowerInformation");
    SPEED speeds[64];
    SYSTEM_INFO system;
    unsigned i, differ = 0, failures = 0;
    DWORD start;

    GetSystemInfo(&system);
    start = GetTickCount();
    if (power(11, NULL, 0, speeds, sizeof(speeds))) return 1;
    printf("%lu ms for %lu processors\n", GetTickCount() - start, system.dwNumberOfProcessors);
    for (i = 0; i < system.dwNumberOfProcessors; i++)
    {
        printf("%u: now %lu, max %lu, limit %lu; Linux %lu kHz\n", i, speeds[i].CurrentMhz, speeds[i].MaxMhz,
               speeds[i].MhzLimit, khz(i, "scaling_cur_freq"));
        if (!speeds[i].CurrentMhz) failures++;
        if (khz(i, "scaling_cur_freq") && speeds[i].CurrentMhz != speeds[i].MaxMhz) differ++;
    }
    if (khz(0, "scaling_cur_freq") && !differ) failures++;  /* never all at their highest in an idle system */
    printf("%u failures\n", failures);
    return failures != 0;
}
