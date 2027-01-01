// SPDX-License-Identifier: GPL-2.0-or-later
// The media keys and the players of Linux (MPRIS).
#pragma once
#include <cstring>
#include <gio/gio.h>
#include <string>
namespace Players
{
// The Linux player (MPRIS) that plays, or without one any that is open.
inline std::string Find(GDBusConnection *bus, bool playing)
{
    std::string found;
    if (!bus) return found;
    // shortcut: waits up to 0.2 s for each player, ask without waiting when one hangs the desktop.
    const auto call = [&](const char *name, const char *path, const char *interface, const char *method, GVariant *arguments) {
        return g_dbus_connection_call_sync(bus, name, path, interface, method, arguments, nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START, 200, nullptr, nullptr); };
    GVariant *names = call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames", nullptr);
    if (!names) return found;
    GVariantIter *each = nullptr; const char *name = nullptr;
    g_variant_get(names, "(as)", &each);
    while (found.empty() && g_variant_iter_next(each, "&s", &name))
    {
        if (!g_str_has_prefix(name, "org.mpris.MediaPlayer2.")) continue;
        if (!playing) { found = name; break; }
        if (GVariant *answer = call(name, "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get",
                                    g_variant_new("(ss)", "org.mpris.MediaPlayer2.Player", "PlaybackStatus")))
        {
            GVariant *status = nullptr; g_variant_get(answer, "(v)", &status);
            if (g_variant_is_of_type(status, G_VARIANT_TYPE_STRING) && !strcmp(g_variant_get_string(status, nullptr), "Playing")) found = name;
            g_variant_unref(status); g_variant_unref(answer);
        }
    }
    g_variant_iter_free(each); g_variant_unref(names);
    return found;
}
// METHOD is PlayPause, Stop, Previous or Next.
inline void Tell(GDBusConnection *bus, const std::string &player, const char *method)
{
    g_dbus_connection_call(bus, player.c_str(), "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", method, nullptr, nullptr,
                           G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, nullptr, nullptr);
}
}
