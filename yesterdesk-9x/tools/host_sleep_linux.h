// SPDX-License-Identifier: GPL-2.0-or-later
// Stand By: the kernel sleeps through systemd-logind, and Windows programs hear
// of every sleep of the computer, also one that Linux began, as from VPOWERD.
#pragma once
#include "../src/user.h"
#include <cstring>
#include <gio/gio.h>

namespace LinuxSleep
{
constexpr const char *Name = "org.freedesktop.login1", *Path = "/org/freedesktop/login1", *Manager = "org.freedesktop.login1.Manager";
inline void Broadcast(unsigned event)
{
    unsigned windows[User::WindowCapacity], count = 0;
    if (User::WindowSnapshot(0, windows, User::WindowCapacity, count))
        for (unsigned i = 0; i < count; ++i) User::PostMessage(windows[i], 0x218, event, 0); // WM_POWERBROADCAST
}
class Power
{
    GDBusConnection *bus = nullptr;
    guint signal = 0;
    GCancellable *stop = g_cancellable_new();
    bool able = false;
  public:
    Power()
    {
        bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
        if (!bus) return;
        g_dbus_connection_set_exit_on_close(bus, false);
        signal = g_dbus_connection_signal_subscribe(bus, Name, Manager, "PrepareForSleep", Path, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection *, const char *, const char *, const char *, const char *, GVariant *arguments, gpointer) {
                gboolean begins = false;
                if (!g_variant_is_of_type(arguments, G_VARIANT_TYPE("(b)"))) return;
                g_variant_get(arguments, "(b)", &begins);
                Broadcast(begins ? 4 : 7); // PBT_APMSUSPEND, PBT_APMRESUMESUSPEND
            }, nullptr, nullptr);
        g_dbus_connection_call(bus, Name, Path, Manager, "CanSuspend", nullptr, G_VARIANT_TYPE("(s)"), G_DBUS_CALL_FLAGS_NONE, 5000, stop,
            [](GObject *source, GAsyncResult *result, gpointer self) {
                GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr);
                if (!reply) return; // also when this object is gone
                const char *answer = nullptr;
                g_variant_get(reply, "(&s)", &answer);
                static_cast<Power *>(self)->able = !strcmp(answer, "yes");
                g_variant_unref(reply);
            }, this);
    }
    ~Power()
    {
        g_cancellable_cancel(stop); g_object_unref(stop);
        if (signal) g_dbus_connection_signal_unsubscribe(bus, signal);
        if (bus) g_object_unref(bus);
    }
    Power(const Power &) = delete;
    Power &operator=(const Power &) = delete;
    bool Able() const { return able; }
    bool Sleep()
    {
        if (able) g_dbus_connection_call(bus, Name, Path, Manager, "Suspend", g_variant_new("(b)", false), nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr, nullptr);
        return able;
    }
};
} // namespace LinuxSleep
