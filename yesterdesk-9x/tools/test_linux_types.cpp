// SPDX-License-Identifier: GPL-2.0-or-later
// Which side chose the program of a file type last (LinuxTypes::Latest).
//     python3 tools/test_linux_folder.py
#include "host_types_linux.h"
#undef NDEBUG
#include <cassert>
int main()
{
    using namespace LinuxTypes;
    // Seen for the first time.
    assert(Latest("", "", "iexplore", false, false) == Last::Nobody);
    assert(Latest("", "gimp.desktop", "iexplore", false, false) == Last::Linux);
    assert(Latest("", "", "winzip", false, true) == Last::Windows);
    assert(Latest("", "", "linux", true, true) == Last::Nobody);
    // As it was.
    assert(Latest(Remember("gimp.desktop", false, "linux"), "gimp.desktop", "linux", true, false) == Last::Linux);
    assert(Latest(Remember("gimp.desktop", true, "winzip"), "gimp.desktop", "winzip", false, true) == Last::Windows);
    // The side that changed has it, whatever the other one says.
    assert(Latest(Remember("gimp.desktop", false, "linux"), "gimp.desktop", "winzip", false, true) == Last::Windows);
    assert(Latest(Remember("gimp.desktop", true, "winzip"), "vlc.desktop", "winzip", false, true) == Last::Linux);
    assert(Latest(Remember("", false, "linux"), "", "iexplore", false, false) == Last::Windows); // "make it the default" of a program of Windows itself
    // Taken back in Linux, and gone in Windows.
    assert(Latest(Remember("gimp.desktop", false, "linux"), "", "linux", true, false) == Last::Nobody);
    assert(Latest(Remember("", true, "winzip"), "", "", false, false) == Last::Nobody);
    assert(Stock("\"C:\\PROGRA~1\\INTERN~1\\iexplore.exe\" -nohome") && Stock("rundll32.exe x.dll,Open %1") && !Stock("C:\\Program Files\\WinZip\\winzip32.exe \"%1\""));
    assert(Link("HTTP://a") && Link("mailto:a@b") && !Link("C:\\http") && !Link("file:///etc/passwd"));
    assert(CdImage("application/vnd.efi.iso") && CdImage("application/x-cue") && !CdImage("application/vnd.efi.img"));
    puts("Linux types: ok");
}
