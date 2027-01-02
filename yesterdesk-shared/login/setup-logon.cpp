// SPDX-License-Identifier: GPL-2.0-or-later
// setup-logon PRODUCT: what the login screen shows for a Windows that is not installed
// (LOGIN-SCREEN.md). Setup puts it in the home folder of a user, so this asks who that is,
// on the screen of Setup. The session that follows is Setup itself.
#include "host_setup_linux.h"
#include <glib-unix.h>
#include <sys/socket.h>
int main(int argc, char **argv)
{
    using namespace LinuxSetup;
    const char *number = getenv("YESTERDESK_LOGON_SOCKET"), *names = getenv("YESTERDESK_LOGON");
    if (argc != 2 || !number || !names) { fprintf(stderr, "usage: setup-logon PRODUCT, by yesterdesk-dm\n"); return 2; }
    gdk_set_allowed_backends("x11");
    if (!LinuxGtk::Init()) return 1;
    static DosScreen *screen; // the monitor gets its mode back in its destructor
    screen = new DosScreen(argv[1]);
    g_unix_signal_add(SIGTERM, +[](gpointer) -> gboolean { delete screen; _exit(0); }, nullptr);
    const std::string product = argv[1], last = std::string("When the name shown above is correct, press ENTER to continue Setup.");
    std::string user(names, strcspn(names, "\n")), password, note;
    using Answer = DosScreen::Answer;
    for (bool named = false;;)
    {
        const Answer answer = named
            ? screen->Ask("Type the password of " + user + ":", {"It is the password that this user logs in with.", "The letters do not appear while you type."},
                          "To continue Setup, press ENTER.", password, DosScreen::Kind::Password, true, note)
            : screen->Ask(product + " is not installed yet. Setup installs it for one user of this computer. Type the user name:",
                          {"Setup puts " + product + " in the home folder of this user.", "To use another name, press the BACKSPACE key to erase the one shown."}, last, user, DosScreen::Kind::Name, false);
        note.clear();
        if (answer == Answer::Exit || (answer == Answer::Back && !named)) break;
        if (answer == Answer::Back || !named) { named = !named; password.clear(); continue; }
        std::string packet = std::string("login") + '\0' + user + '\0' + password;
        const int daemon = atoi(number);
        const bool sent = send(daemon, packet.data(), packet.size(), MSG_NOSIGNAL) >= 0;
        explicit_bzero(packet.data(), packet.size()); explicit_bzero(password.data(), password.size()); password.clear();
        char reply[1024] = {};
        if (!sent || recv(daemon, reply, sizeof reply - 1, 0) <= 0 || !strcmp(reply, "done")) break;
        note = reply[strlen(reply) + 1] ? reply + strlen(reply) + 1 : "The user name or the password is not correct.";
    }
    delete screen;
    return 0;
}
