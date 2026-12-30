// SPDX-License-Identifier: GPL-2.0-or-later
// The counters of the Linux kernel for System Monitor and every program that
// reads HKEY_DYN_DATA\\PerfStats. In Windows 98 the drivers PERF.VXD, VMM.VXD
// and VFAT.VXD keep them; the names and descriptions are theirs.
#pragma once
#include "../src/host_devices.h"
#include "../src/registry.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

namespace LinuxCounters
{
struct Counter { const char *key, *name, *text; bool rate; };
inline constexpr Counter Counters[] = {
    {"KERNEL\\CPUUsage", "Processor Usage (%)", "The percent of processor time that is not spent idle.  This value is approximate.", false},
    {"KERNEL\\Threads", "Threads", "The number of processor threads present in the system.", false},
    {"VMM\\cpgFree", "Unused physical memory", "Amount of physical memory (RAM) not currently in use.", false},
    {"VMM\\cpgCommit", "Allocated memory", "Number of bytes of memory committed in the system.  This is the total amount of memory that has been allocated in the system, across all components and applications.", false},
    {"VMM\\cPageFaults", "Page faults", "Number of page faults taken per second.", true},
    {"VMM\\cpgSwapfile", "Swapfile size", "Size of swap file in bytes.", false},
    {"VMM\\cpgSwapfileInUse", "Swapfile in use", "Number of bytes in the swap file currently in use.", false},
    {"VMM\\cpgDiskcache", "Disk cache size", "Current size of disk cache.", false},
    {"VFAT\\BReadsSec", "Bytes read/second", "Bytes read from the file system per second", true},
    {"VFAT\\BWritesSec", "Bytes written/second", "Bytes written to the file system per second", true},
    {"VFAT\\DirtyData", "Dirty data", "The number of bytes waiting to be written to the disk.", false},
};
// The number after a word at the start of a line, as in /proc/meminfo.
inline unsigned long long Field(const char *file, const char *word)
{
    std::ifstream in(file);
    std::string name; unsigned long long value = 0;
    while (in >> name) { if (name == word && in >> value) return value; in.clear(); in.ignore(4096, '\n'); }
    return 0;
}
inline unsigned Processor()
{
    using Clock = std::chrono::steady_clock;
    static unsigned long long busy_then, all_then; static unsigned percent; static Clock::time_point then;
    // Two programs asking at once must not leave each other an empty interval.
    if (then != Clock::time_point{} && Clock::now() - then < std::chrono::milliseconds(250)) return percent;
    std::ifstream in("/proc/stat"); std::string cpu; unsigned long long t[8] = {};
    in >> cpu; for (auto &v : t) in >> v;
    unsigned long long all = 0; for (auto v : t) all += v;
    const unsigned long long busy = all - t[3] - t[4]; // idle, iowait
    if (all > all_then) percent = unsigned((busy - busy_then) * 100 / (all - all_then));
    busy_then = busy; all_then = all; then = Clock::now();
    return std::min(percent, 100u);
}
inline bool Read(const char *name, unsigned &value)
{
    const char *memory = "/proc/meminfo";
    unsigned long long v = 0;
    const auto is = [&](const char *key) { return !strcasecmp(name, key); };
    if (is("KERNEL\\CPUUsage")) v = Processor();
    else if (is("KERNEL\\Threads")) { std::ifstream in("/proc/loadavg"); std::string load; unsigned running; char slash; in >> load >> load >> load >> running >> slash >> v; }
    else if (is("VMM\\cpgFree")) v = Field(memory, "MemAvailable:") * 1024;
    else if (is("VMM\\cpgCommit")) v = Field(memory, "Committed_AS:") * 1024;
    else if (is("VMM\\cPageFaults")) { value = unsigned(Field("/proc/vmstat", "pgfault")); return true; }
    else if (is("VMM\\cpgSwapfile")) v = Field(memory, "SwapTotal:") * 1024;
    else if (is("VMM\\cpgSwapfileInUse")) v = (Field(memory, "SwapTotal:") - Field(memory, "SwapFree:")) * 1024;
    else if (is("VMM\\cpgDiskcache")) v = Field(memory, "Cached:") * 1024;
    else if (is("VFAT\\DirtyData")) v = Field(memory, "Dirty:") * 1024;
    // Kilobytes that went to and from the disks. A rate may wrap around.
    else if (is("VFAT\\BReadsSec")) { value = unsigned(Field("/proc/vmstat", "pgpgin") * 1024); return true; }
    else if (is("VFAT\\BWritesSec")) { value = unsigned(Field("/proc/vmstat", "pgpgout") * 1024); return true; }
    else return false;
    value = unsigned(std::min(v, 0xffffffffull));
    return true;
}
inline void Publish(Registry::Store &store)
{
    const auto key = [&](unsigned root, const std::string &path) { Registry::U node = 0; bool created = false; store.Open(root, path.c_str(), true, node, created); return node; };
    const auto text = [&](Registry::U node, const char *name, const char *value) { store.Set(node, name, 1, value, unsigned(strlen(value) + 1)); };
    const std::string names = "System\\CurrentControlSet\\Control\\PerfStats\\Enum\\";
    text(key(store.roots[2], names + "KERNEL"), "Name", "Kernel");
    text(key(store.roots[2], names + "VMM"), "Name", "Memory Manager");
    text(key(store.roots[2], names + "VFAT"), "Name", "File System");
    const unsigned zero = 0;
    for (const auto &c : Counters)
    {
        const auto node = key(store.roots[2], names + c.key);
        text(node, "Name", c.name); text(node, "Description", c.text); text(node, "Differentiate", c.rate ? "TRUE" : "FALSE");
        // Reading a counter under StartStat starts it and under StopStat ends it; the kernel always counts.
        for (const char *part : {"StartStat", "StatData", "StopStat"}) store.Set(key(store.roots[6], std::string("PerfStats\\") + part), c.key, 3, &zero, sizeof zero);
    }
    for (const char *part : {"StartSrv", "StopSrv"}) for (const char *server : {"KERNEL", "VMM", "VFAT"})
        store.Set(key(store.roots[6], std::string("PerfStats\\") + part), server, 3, &zero, sizeof zero);
    Registry::StatData = key(store.roots[6], "PerfStats\\StatData");
    HostDevices::counter = Read;
}
} // namespace LinuxCounters
