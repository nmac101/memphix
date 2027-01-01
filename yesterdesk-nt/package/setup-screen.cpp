// SPDX-License-Identifier: GPL-2.0-or-later
// setup-screen PRODUCT DISC INSTALLER...: the text screen of Windows 98's Setup for
// another Windows. INSTALLER is the command that installs it from the ISO file.
#include "host_setup_linux.h"
int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: setup-screen PRODUCT DISC INSTALLER...\n"); return 2; }
    return LinuxSetup::OtherForm(argv[1], argv[2], {argv + 3, argv + argc});
}
