// SPDX-License-Identifier: GPL-2.0-or-later
// Which program a file type gets (LinuxTypes::Choose).
//     python3 tools/test_linux_folder.py
#include "host_types_linux.h"
#undef NDEBUG
#include <cassert>
int main()
{
    using LinuxTypes::Choose;
    assert(Choose("", "", false, "Memphix.a", false) == "Memphix.a");            // Windows has none
    assert(Choose("txtfile", "", true, "Memphix.a", false) == "");               // Windows keeps its own
    assert(Choose("txtfile", "", true, "Memphix.a", true) == "Memphix.a");       // but for a choice in Linux
    assert(Choose("Memphix.a", "txtfile", true, "Memphix.a", false) == "txtfile"); // which was taken back
    assert(Choose("Memphix.a", "", false, "", false) == "-");                    // the program is gone
    assert(Choose("Memphix.a", "", false, "Memphix.a", false) == "");            // as it is
    assert(Choose("zzz_auto_file", "", true, "Memphix.a", true) == "");          // chosen in Windows
    puts("Linux types: ok");
}
