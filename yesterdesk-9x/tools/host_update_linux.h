// SPDX-License-Identifier: GPL-2.0-or-later
// Windows Update of the desktop session (docs/WINDOWS-UPDATE.md): the address
// of the site stays in Internet Explorer, its connections go to the helper
// tools/yesterdesk/windows-update/server, and its control is YDESKU.DLL
// (tools/host_devices/update.c).
#pragma once
#include "host_types_linux.h"
#include "host_net.h"
#include <sys/uio.h>

namespace LinuxUpdate
{
constexpr const char *Browser = "C:\\Program Files\\Internet Explorer\\IEXPLORE.EXE";
inline bool Site(const std::string &link)
{
    const std::string start = std::string("http://") + HostNet::PosixSockets::UpdateName;
    return !strncasecmp(link.c_str(), start.c_str(), start.size()) && (link.size() == start.size() || strchr("/?:", link[start.size()]));
}
// Wuv3is, and the second control that the pages of Windows Update Restored use.
inline void Register()
{
    for (const char *id : {"{CEBC955E-58AF-11D2-A30A-00A0C903492B}", "{93DBD055-B6A6-4E26-922C-B3B1D567ADA0}"})
    {
        const std::string key = std::string("CLSID\\") + id;
        LinuxTypes::Put(key, "Windows Update control");
        LinuxTypes::Put(key + "\\InprocServer32", "C:\\WINDOWS\\SYSTEM\\YDESKU.DLL");
        LinuxTypes::Put(key + "\\InprocServer32", "Apartment", "ThreadingModel");
    }
}
// Hands `end` to the helper over `line`.
inline bool Hand(int line, int end)
{
    char byte = 0;
    alignas(cmsghdr) char room[CMSG_SPACE(sizeof end)] = {};
    iovec data{&byte, 1};
    msghdr message{};
    message.msg_iov = &data; message.msg_iovlen = 1;
    message.msg_control = room; message.msg_controllen = sizeof room;
    cmsghdr *head = CMSG_FIRSTHDR(&message);
    head->cmsg_level = SOL_SOCKET; head->cmsg_type = SCM_RIGHTS; head->cmsg_len = CMSG_LEN(sizeof end);
    memcpy(CMSG_DATA(head), &end, sizeof end);
    return sendmsg(line, &message, MSG_NOSIGNAL) == 1;
}
// A connection to the site. The helper starts with the first one and ends with the session.
inline int Connection()
{
    static std::mutex guard;
    static int line = -1;
    const std::lock_guard<std::mutex> hold(guard);
    const char *helper = getenv("YESTERDESK_UPDATE");
    int ends[2];
    if (!helper || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends)) return -1;
    if (line >= 0 && !Hand(line, ends[1])) { close(line); line = -1; }   // it ended
    else if (line >= 0) { close(ends[1]); return ends[0]; }
    int control[2];
    if (!socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, control))
    {
        const char *words[] = {helper, nullptr};
        GError *error = nullptr;
        bool started = false;
        // A thread of its own: a program cannot be started from one that runs Windows.
        std::thread([&] { started = g_spawn_async_with_fds(nullptr, const_cast<gchar **>(words), nullptr, G_SPAWN_DEFAULT, nullptr, nullptr, nullptr, control[1], -1, -1, &error); }).join();
        if (started) line = control[0];
        else { fprintf(stderr, "NEO98 desktop: Windows Update: %s\n", error->message); g_error_free(error); close(control[0]); }
        close(control[1]);
        if (line >= 0 && Hand(line, ends[1])) { close(ends[1]); return ends[0]; }
    }
    close(ends[0]); close(ends[1]);
    return -1;
}
}
