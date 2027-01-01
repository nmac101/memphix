// SPDX-License-Identifier: GPL-2.0-or-later
// Films and calls keep the screen saver away: org.freedesktop.ScreenSaver.
#pragma once
#include <cstring>
#include <functional>
#include <gio/gio.h>
#include <iterator>
#include <map>
#include <string>
namespace LinuxSession
{
class Inhibitors
{
    std::map<unsigned, std::string> all; // who asked
    unsigned cookies = 0;
    static void Serve(GDBusConnection *bus, const char *, gpointer data)
    {
        static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='org.freedesktop.ScreenSaver'>"
            "<method name='Inhibit'><arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='u' direction='out'/></method>"
            "<method name='UnInhibit'><arg type='u' direction='in'/></method></interface></node>", nullptr);
        static const GDBusInterfaceVTable table = {[](GDBusConnection *connection, const char *sender, const char *, const char *, const char *method, GVariant *arguments,
                                                      GDBusMethodInvocation *invocation, gpointer to) {
            auto *self = static_cast<Inhibitors *>(to);
            if (!strcmp(method, "UnInhibit"))
            {
                unsigned cookie = 0; g_variant_get(arguments, "(u)", &cookie); self->all.erase(cookie);
                g_dbus_method_invocation_return_value(invocation, nullptr);
                return;
            }
            self->all[++self->cookies] = sender;
            g_bus_watch_name_on_connection(connection, sender, G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr, [](GDBusConnection *, const char *gone, gpointer from) {
                auto &those = static_cast<Inhibitors *>(from)->all;
                for (auto at = those.begin(); at != those.end();) at = at->second == gone ? those.erase(at) : std::next(at);
            }, self, nullptr);
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(u)", self->cookies));
            if (self->asked) self->asked();
        }, nullptr, nullptr, {}};
        for (const char *path : {"/org/freedesktop/ScreenSaver", "/ScreenSaver"}) g_dbus_connection_register_object(bus, path, node->interfaces[0], &table, data, nullptr, nullptr);
    }
public:
    std::function<void()> asked; // after each request
    bool Any() const { return !all.empty(); }
    void Own() { g_bus_own_name(G_BUS_TYPE_SESSION, "org.freedesktop.ScreenSaver", G_BUS_NAME_OWNER_FLAGS_NONE, Serve, nullptr, nullptr, this, nullptr); }
};
}
