// SPDX-License-Identifier: GPL-2.0-or-later
// Screen sharing for Linux programs: the half behind org.freedesktop.portal.ScreenCast.
// A dialog of Windows asks what to share, and a yesterdesk-cast of its own
// (tools/yesterdesk/cast.c) makes that the source of PipeWire the program takes.
#pragma once
#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <gio/gio.h>
#include <glib-unix.h>
#include <map>
#include <string>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>
namespace LinuxCast
{
class Casts
{
    struct Session
    {
        unsigned registered = 0, types = 1, pointer = 1;
        GPid helper = 0;
        int input = -1;                       // the helper ends when this closes
        unsigned watch = 0, output = 0;
        int output_fd = -1;
        std::string line;
        GDBusMethodInvocation *starting = nullptr;
        bool whole = false;
    };
    std::map<std::string, Session> sessions;
    GDBusConnection *bus = nullptr;

    static void Answer(GDBusMethodInvocation *invocation, unsigned code, GVariant *streams = nullptr)
    {
        GVariantBuilder results;
        g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
        if (streams) g_variant_builder_add(&results, "{sv}", "streams", streams);
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(ua{sv})", code, &results));
    }
    // `told`: the program hears that it ended, as it did not ask for it.
    void End(const std::string &path, bool told)
    {
        const auto at = sessions.find(path);
        if (at == sessions.end()) return;
        const Session s = at->second;
        sessions.erase(at);
        if (s.output) g_source_remove(s.output);
        if (s.output_fd >= 0) close(s.output_fd);
        if (s.input >= 0) close(s.input);
        if (s.starting) Answer(s.starting, 2);
        if (told) g_dbus_connection_emit_signal(bus, nullptr, path.c_str(), "org.freedesktop.impl.portal.Session", "Closed", nullptr, nullptr);
        g_dbus_connection_unregister_object(bus, s.registered);
    }
    // What the helper said so far; its first line is "NODE WIDTH HEIGHT".
    gboolean Heard(const std::string &path)
    {
        Session &s = sessions.at(path);
        char part[64];
        const ssize_t n = read(s.output_fd, part, sizeof part);
        if (n > 0) s.line.append(part, size_t(n));
        unsigned node = 0; int w = 0, h = 0;
        if (n > 0 && s.line.find('\n') == std::string::npos) return G_SOURCE_CONTINUE;
        s.output = 0;
        if (sscanf(s.line.c_str(), "%u %d %d", &node, &w, &h) != 3) { End(path, true); return G_SOURCE_REMOVE; }
        GVariantBuilder streams, about;
        g_variant_builder_init(&streams, G_VARIANT_TYPE("a(ua{sv})"));
        g_variant_builder_init(&about, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&about, "{sv}", "size", g_variant_new("(ii)", w, h));
        g_variant_builder_add(&about, "{sv}", "source_type", g_variant_new_uint32(s.whole ? 1 : 2));
        if (s.whole) g_variant_builder_add(&about, "{sv}", "position", g_variant_new("(ii)", 0, 0));
        g_variant_builder_add(&streams, "(ua{sv})", node, &about);
        Answer(std::exchange(s.starting, nullptr), 0, g_variant_builder_end(&streams));
        return G_SOURCE_REMOVE;
    }
    void Begin(const std::string &path, unsigned long window)
    {
        Session &s = sessions.at(path);
        const char *program = getenv("YESTERDESK_CAST");
        const std::string id = std::to_string(window);
        const char *command[] = {program ? program : "yesterdesk-cast", id.c_str(), s.pointer == 2 ? "1" : "0", nullptr};
        GError *error = nullptr;
        gboolean started = FALSE;
        // On a thread of its own: a child of the one that Windows runs on crashes.
        std::thread([&] { started = g_spawn_async_with_pipes(nullptr, const_cast<char **>(command), nullptr, GSpawnFlags(G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD),
                                                             nullptr, nullptr, &s.helper, &s.input, &s.output_fd, nullptr, &error); }).join();
        if (!started)
        {
            fprintf(stderr, "NEO98 desktop: no screen sharing: %s\n", error->message);
            g_error_free(error);
            End(path, true);
            return;
        }
        s.whole = !window;
        using Bound = std::pair<Casts *, std::string>;
        const auto free = [](gpointer data) { delete static_cast<Bound *>(data); };
        s.output = g_unix_fd_add_full(G_PRIORITY_DEFAULT, s.output_fd, GIOCondition(G_IO_IN | G_IO_HUP), [](int, GIOCondition, gpointer data) {
            auto *b = static_cast<Bound *>(data); return b->first->Heard(b->second); }, new Bound(this, path), free);
        // Its window closed, or PipeWire went. The helper of an ended session is only reaped.
        g_child_watch_add_full(G_PRIORITY_DEFAULT_IDLE, s.helper, [](GPid pid, int, gpointer data) {
            auto *b = static_cast<Bound *>(data);
            if (const auto at = b->first->sessions.find(b->second); at != b->first->sessions.end() && at->second.helper == pid) b->first->End(b->second, true);
            g_spawn_close_pid(pid); }, new Bound(this, path), free);
    }
    void Call(const char *name, GVariant *arguments, GDBusMethodInvocation *invocation)
    {
        const char *path = ""; GVariant *options = nullptr;
        g_variant_get_child(arguments, 1, "&o", &path);
        g_variant_get_child(arguments, g_variant_n_children(arguments) - 1, "@a{sv}", &options);
        const std::string session = path;
        if (!strcmp(name, "CreateSession"))
        {
            static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='org.freedesktop.impl.portal.Session'><method name='Close'/>"
                "<signal name='Closed'/><property name='version' type='u' access='read'/></interface></node>", nullptr);
            static const GDBusInterfaceVTable table = {[](GDBusConnection *, const char *, const char *at, const char *, const char *, GVariant *,
                                                          GDBusMethodInvocation *call, gpointer to) {
                                                           const std::string ended = at;
                                                           g_dbus_method_invocation_return_value(call, nullptr);
                                                           static_cast<Casts *>(to)->End(ended, false); },
                                                       [](GDBusConnection *, const char *, const char *, const char *, const char *, GError **, gpointer) { return g_variant_new_uint32(1); },
                                                       nullptr, {}};
            const unsigned registered = g_dbus_connection_register_object(bus, path, node->interfaces[0], &table, this, nullptr, nullptr);
            if (registered) sessions[session].registered = registered;
            Answer(invocation, registered ? 0 : 2);
        }
        else if (const auto at = sessions.find(session); at == sessions.end() || (!strcmp(name, "Start") && at->second.starting)) Answer(invocation, 2);
        else if (!strcmp(name, "SelectSources"))
        {
            g_variant_lookup(options, "types", "u", &at->second.types);
            g_variant_lookup(options, "cursor_mode", "u", &at->second.pointer);
            Answer(invocation, 0);
        }
        else
        {
            at->second.starting = invocation;
            std::vector<std::pair<unsigned long, std::string>> choices;
            if (at->second.types & 1) choices.emplace_back(0, "Entire screen");
            if (at->second.types & 2) for (auto &one : windows()) choices.push_back(std::move(one));
            std::vector<std::string> names;
            for (const auto &one : choices) names.push_back(one.second);
            pick(names, [this, session, choices](int chosen) {
                const auto now = sessions.find(session);
                if (now == sessions.end() || !now->second.starting) return; // the program gave up
                if (chosen >= 0 && size_t(chosen) < choices.size()) Begin(session, choices[size_t(chosen)].first);
                else Answer(std::exchange(now->second.starting, nullptr), 1);
            });
        }
        g_variant_unref(options);
    }

  public:
    std::function<std::vector<std::pair<unsigned long, std::string>>()> windows; // those that can be shared
    std::function<void(const std::vector<std::string> &, std::function<void(int)>)> pick; // asks the user; -1 is none
    void Serve(GDBusConnection *connection)
    {
        bus = connection;
        static const std::string head = "<arg type='o' direction='in'/><arg type='o' direction='in'/><arg type='s' direction='in'/>",
                                 tail = "<arg type='a{sv}' direction='in'/><arg type='u' direction='out'/><arg type='a{sv}' direction='out'/></method>";
        static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(("<node><interface name='org.freedesktop.impl.portal.ScreenCast'><method name='CreateSession'>" + head + tail +
            "<method name='SelectSources'>" + head + tail + "<method name='Start'>" + head + "<arg type='s' direction='in'/>" + tail +
            "<property name='AvailableSourceTypes' type='u' access='read'/><property name='AvailableCursorModes' type='u' access='read'/>"
            "<property name='version' type='u' access='read'/></interface></node>").c_str(), nullptr);
        static const GDBusInterfaceVTable table = {[](GDBusConnection *, const char *, const char *, const char *, const char *name, GVariant *arguments,
                                                      GDBusMethodInvocation *invocation, gpointer to) { static_cast<Casts *>(to)->Call(name, arguments, invocation); },
                                                   [](GDBusConnection *, const char *, const char *, const char *, const char *name, GError **, gpointer) {
                                                       return g_variant_new_uint32(!strcmp(name, "version") ? 3 : 1 | 2); }, // the screen and windows; without and with the pointer
                                                   nullptr, {}};
        g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop", node->interfaces[0], &table, this, nullptr, nullptr);
    }
    // The portal reads what this offers once, when it starts, and a program of the
    // session starts it before this is there (1.20 waits for a change under a wrong
    // name). One that knows of nothing to share starts again, now at the log-in.
    static void Renew(GDBusConnection *bus)
    {
        g_dbus_connection_call(bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.DBus.Properties", "Get",
            g_variant_new("(ss)", "org.freedesktop.portal.ScreenCast", "AvailableSourceTypes"), G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, nullptr,
            [](GObject *source, GAsyncResult *result, gpointer) {
                GError *error = nullptr;
                auto *bus = G_DBUS_CONNECTION(source);
                unsigned types = 0;
                if (GVariant *reply = g_dbus_connection_call_finish(bus, result, &error))
                {
                    GVariant *value = nullptr;
                    g_variant_get(reply, "(v)", &value);
                    types = g_variant_get_uint32(value);
                    g_variant_unref(value); g_variant_unref(reply);
                }
                else
                {
                    const bool old = g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS) || g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_INTERFACE);
                    g_error_free(error);
                    if (!old) return; // it does not run
                }
                if (types) return;
                g_dbus_connection_call(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetConnectionUnixProcessID",
                    g_variant_new("(s)", "org.freedesktop.portal.Desktop"), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, nullptr,
                    [](GObject *from, GAsyncResult *answer, gpointer) {
                        GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(from), answer, nullptr);
                        if (!reply) return;
                        unsigned pid = 0;
                        g_variant_get(reply, "(u)", &pid);
                        g_variant_unref(reply);
                        if (pid > 1) kill(pid_t(pid), SIGTERM); // D-Bus starts it for the next who asks
                    }, nullptr);
            }, nullptr);
    }
};
}
