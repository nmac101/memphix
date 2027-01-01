// SPDX-License-Identifier: GPL-2.0-or-later
// The host as the login screen (yesterdesk-shared/login/LOGIN-SCREEN.md): yesterdesk-dm starts it with
// the names of the users in YESTERDESK_LOGON and one end of a socket. The packets
// are fields with a zero between them: login USER PASSWORD goes out; done, or
// fail REASON, comes back.
#pragma once
#include "../src/host_devices_abi.h"
#include <cstdlib>
#include <cstring>
#include <glib.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
namespace LinuxLogon
{
inline bool On() { static const bool on = getenv("YESTERDESK_LOGON"); return on; }
// Windows waits meanwhile, as it does for a server of its network.
inline unsigned Ask(const AH_Desktop &asked, AH_Desktop &answer)
{
    const char *number = getenv("YESTERDESK_LOGON_SOCKET");
    if (!On() || !number) return 50;
    const int daemon = atoi(number);
    const auto field = [](const char *text, size_t size) {
        gchar *utf8 = g_convert(text, gssize(strnlen(text, size)), "UTF-8", "WINDOWS-1252", nullptr, nullptr, nullptr);
        std::string out = utf8 ? utf8 : ""; g_free(utf8); return out; };
    // Windows gives the name in capitals.
    std::string user = field(reinterpret_cast<const char *>(asked.pixels), sizeof asked.pixels);
    bool listed = false;
    for (const char *at = getenv("YESTERDESK_LOGON"), *end; (end = strchr(at, '\n')); at = end + 1)
        if (size_t(end - at) == user.size() && !g_ascii_strncasecmp(at, user.c_str(), user.size())) { user.assign(at, end); listed = true; break; }
    if (!listed) for (char &letter : user) letter = g_ascii_tolower(letter); // one of a network
    std::string password = field(asked.text, sizeof asked.text), packet = std::string("login") + '\0' + user + '\0' + password;
    const bool sent = send(daemon, packet.data(), packet.size(), MSG_NOSIGNAL) >= 0;
    explicit_bzero(packet.data(), packet.size()); explicit_bzero(password.data(), password.size());
    char reply[1024] = {};
    // Accepted, or yesterdesk-dm is gone. This copy of Windows has nothing to save.
    if (!sent || recv(daemon, reply, sizeof reply - 1, 0) <= 0 || !strcmp(reply, "done")) _exit(0);
    gchar *text = g_convert_with_fallback(reply + strlen(reply) + 1, -1, "WINDOWS-1252", "UTF-8", "?", nullptr, nullptr, nullptr);
    g_strlcpy(answer.text, text ? text : "", sizeof answer.text);
    g_free(text);
    return 0;
}
}
