// SPDX-License-Identifier: GPL-2.0-or-later
// The time zone of Linux as Windows keeps it, and the proxy of Internet Options.
//     python3 tools/test_linux_folder.py
#include "host_clock_linux.h"
#include "host_counters_linux.h"
#include "../../yesterdesk-shared/session/proxy.h"
#include "printer_port_host.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
using namespace LinuxClock;
static void Zone(const char *city) { setenv("TZ", (std::string(":") + city).c_str(), 1); tzset(); }
int main(int, char **folder)
{
    // Europe: the last Sunday of March at 1:00 UTC, in Lisbon 1:00, in Paris 2:00.
    struct tm t{}; t.tm_year = 126; t.tm_mon = 2; t.tm_mday = 29; t.tm_hour = 1;
    const time_t march = timegm(&t);
    const Rule lisbon = At(march, 0), paris = At(march, 3600);
    assert(lisbon.field[1] == 3 && lisbon.field[2] == 0 && lisbon.field[3] == 5 && lisbon.field[4] == 1);
    assert(paris.field[4] == 2);
    // America: the second Sunday of March at 2:00.
    t = {}; t.tm_year = 126; t.tm_mon = 2; t.tm_mday = 8; t.tm_hour = 7;
    const Rule york = At(timegm(&t), -5 * 3600);
    assert(york.field[1] == 3 && york.field[3] == 2 && york.field[4] == 2);
    assert(City("Romance Standard Time") == "Europe/Paris" && City("Nowhere").empty());
    Zone("Europe/Lisbon");
    assert(NameOf(2026, "Europe/Lisbon", Year(2026, nullptr)) == "GMT");
    Zone("America/New_York");
    assert(NameOf(2026, "America/Toronto", Year(2026, nullptr)) == "Eastern");
    assert(getenv("TZ") == std::string(":America/New_York"));

    using LinuxControl::Proxy;
    Proxy p = Proxy::Parse(true, "http://box:3128", "*.lan;<local>", "");
    assert(p.servers["http"] == "box:3128" && p.servers["https"] == "box:3128" && !p.servers.count("socks") && p.without == "*.lan,localhost,127.0.0.1");
    p = Proxy::Parse(true, "http=a:1;ftp=b:2;socks=c:3", "", "");
    assert(p.servers.size() == 2 && p.servers["socks"] == "c:3");
    assert(Proxy::Parse(false, "a:1", "", "").servers.empty());

    // What the kernel counts, for System Monitor.
    unsigned value = 0;
    assert(LinuxCounters::Read("KERNEL\\CPUUsage", value) && value <= 100);
    for (const char *name : {"KERNEL\\Threads", "VMM\\cpgFree", "VMM\\cpgCommit", "VMM\\cPageFaults", "VMM\\cpgDiskcache"})
        assert(LinuxCounters::Read(name, value) && value);
    assert(!LinuxCounters::Read("KERNEL\\Unknown", value));

    // A PostScript job goes to the printer of Linux, here a stand-in for lp.
    const std::string at = folder[1];
    std::ofstream(at + "/lp") << "#!/bin/sh\ncat \"$3\" > " << at << "/printed\n";
    chmod((at + "/lp").c_str(), 0755);
    setenv("PATH", (at + ":" + getenv("PATH")).c_str(), 1);
    PrinterPortHost::Directory port(at, true);
    const unsigned char job[] = "%!PS\nshowpage\n";
    assert(port.Open(1) && port.Write(1, job, sizeof job - 1));
    port.Close(1);
    std::string line; std::ifstream printed(at + "/printed");
    assert(std::getline(printed, line) && line == "%!PS");
    puts("Linux control: ok");
}
