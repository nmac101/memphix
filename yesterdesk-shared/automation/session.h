// SPDX-License-Identifier: GPL-2.0-or-later
// Who may drive the session, and how: one language model at a time, with the
// user's permission, until Esc (AUTOMATION.md). Answers yesterdesk-mcp on the
// session bus and moves the robot. What is in the windows is asked of the
// desktop that includes this: yesterdesk-9x/tools/host_automation_linux.h or
// yesterdesk-nt/session/automation.cpp.
#pragma once
#include "robot.h"
#include <cstdlib>
#include <cstring>
#include <functional>
#include <gio/gio.h>
#include <string>
#include <utility>

namespace LinuxAutomation
{
constexpr char Name[] = "io.github.nmac101.Yesterdesk", Path[] = "/io/github/nmac101/Yesterdesk";
// A call of `Do`. `a` and `b` are its numbers: a place, a row.
struct Call { std::string what; unsigned h; int a, b; std::string text; };
using Then = std::function<void(const std::string &)>;
// Where the robot goes for a call, and whether it clicks there.
struct Place { int x, y; bool click; };
// The desktop sets these.
inline std::function<bool(const char *)> tell;     // the balloon at the start, or "" to take it away; false: Windows is still starting
inline std::function<void(const char *)> bye;      // the balloon and the sound at the end
inline std::function<void()> ding;                 // a key or a click that was refused
inline std::function<bool(bool)> question;         // shows or closes the question, which ends in Decided()
inline std::function<void()> counted;              // Countdown() is another now
inline std::function<void(bool)> busy;             // the robot moves or rests
inline std::function<void(const Call &, std::function<void(const Place *)>)> spot; // nullptr: nowhere
inline std::function<void(const Call &, Then)> act;
inline void Answer(GDBusMethodInvocation *invocation, const std::string &text) { g_dbus_method_invocation_return_value(invocation, g_variant_new("(s)", text.c_str())); }
constexpr char Title[] = "Permission Request";
constexpr const char *Asks[] = {"A large language model is requesting permission to use this computer. It can see the screen and work with your programs.",
    "Your mouse and keyboard will be locked. To stop it, press ESC.", "Do you want to allow this?"};
// Whoever sits at the computer is told. The robot and the dot rest half a minute after the last call.
constexpr char Notice[] = "A large language model is using this computer, and your mouse and keyboard are locked until it is finished. To stop it and use the computer yourself, press ESC.";
inline guint notice = 0;
constexpr char Taken[] = "The large language model was stopped. You can now use your mouse and keyboard.";
constexpr char Done[] = "The large language model has finished using this computer. You can now use your mouse and keyboard.";
inline void Unused()
{
    if (!notice) return;
    notice = 0; tell(""); busy(false); LinuxHold::Release(); LinuxRobot::Hide();
}
inline void Used()
{
    if (notice) g_source_remove(notice);
    busy(true); LinuxRobot::Show();
    if (LinuxRobot::display) LinuxHold::Hold(DisplayString(LinuxRobot::display), LinuxRobot::at_x, LinuxRobot::at_y);
    notice = g_timeout_add_seconds(30, [](gpointer) -> gboolean { Unused(); return G_SOURCE_REMOVE; }, nullptr);
}
// A caller opens a session before it uses the computer and closes it at the end.
// Each has one balloon at the start, and one with a sound at the end. It also ends
// when the caller leaves the bus, or makes no call for ten minutes.
inline unsigned Idle() // milliseconds without input
{
    static XScreenSaverInfo *info = XScreenSaverAllocInfo();
    return LinuxRobot::display && info && XScreenSaverQueryInfo(LinuxRobot::display, DefaultRootWindow(LinuxRobot::display), info) ? unsigned(info->idle) : 0u;
}
constexpr gint64 Away = 120 * G_USEC_PER_SEC, Refusal = 600 * G_USEC_PER_SEC;
constexpr unsigned Unanswered = 60, Forgotten = 600; // seconds
constexpr char Refused[] = "error: the user of this computer did not allow it. Do not try again now; tell whoever gave you the task.";
constexpr char Stopped[] = "error: the user pressed Esc to take the computer back, which ended the session. Stop now, and tell whoever gave you the task. Open a new session only if they ask for it.";
constexpr char Starting[] = "error: Windows is still starting";
inline GDBusMethodInvocation *asking = nullptr; // waits for the user's answer
inline gint64 refused_until = 0, stopped_until = 0, typed = 0, keys = 0;
inline std::string stopped; // whose session the user ended
inline std::string from; // the address that `owner` came from
// The addresses the user said yes to, each between spaces, until the log off: a restart of Windows hands them on.
constexpr char Kept[] = "YESTERDESK_ALLOWED";
inline std::string allowed = getenv(Kept) ? getenv(Kept) : " ";
inline std::string owner; // who has the session or asks for it, by its name on the bus
inline bool opened = false;
inline guint watch = 0, unanswered = 0, forgotten = 0;
inline std::string Sender(GDBusMethodInvocation *invocation) { return g_dbus_method_invocation_get_sender(invocation); }
inline unsigned left = 0; // seconds until it counts as a no
inline std::string Countdown() { return "This request will be denied in " + std::to_string(left) + (left == 1 ? " second." : " seconds."); }
inline void Close(const char *farewell = Done)
{
    for (guint *timer : {&unanswered, &forgotten}) if (*timer) g_source_remove(std::exchange(*timer, 0));
    if (watch) g_bus_unwatch_name(std::exchange(watch, 0));
    owner.clear();
    if (!std::exchange(opened, false)) return;
    if (notice) g_source_remove(notice);
    Unused();
    bye(farewell);
}
inline void Called()
{
    if (forgotten) g_source_remove(forgotten);
    forgotten = g_timeout_add_seconds(Forgotten, [](gpointer) -> gboolean { forgotten = 0; Close(); return G_SOURCE_REMOVE; }, nullptr);
    Used();
}
inline void Escape(bool program)
{
    // Its own Esc, from the server's `key` or for a menu it opened.
    if (!opened || (program && g_get_monotonic_time() - keys < 2 * G_USEC_PER_SEC)) return;
    stopped = owner; stopped_until = g_get_monotonic_time() + Refusal; allowed = " ";
    Close(Taken);
}
inline const char *Begin()
{
    LinuxHold::escape = Escape; LinuxHold::refused = [] { fprintf(stderr, "automation: a key or a button was refused\n"); ding(); }; stopped.clear();
    if (!tell(Notice)) { Close(); return Starting; }
    opened = true; Called();
    return "ok";
}
// The question is over, with this answer.
inline void Permitted(const char *answer)
{
    if (GDBusMethodInvocation *each = std::exchange(asking, nullptr)) { if (!opened) Close(); Answer(each, answer); }
}
inline void Decided(bool yes)
{
    if (!asking) return;
    if (unanswered) g_source_remove(std::exchange(unanswered, 0));
    if (yes) { stopped_until = 0; allowed += from + " "; } else refused_until = g_get_monotonic_time() + Refusal;
    Permitted(yes ? Begin() : Refused);
}
// Somebody uses it: input in the last two minutes that is not of the caller.
inline bool InUse(gint64 now)
{
    const gint64 last = now - gint64(Idle()) * 1000;
    // `last` is a little early: the X server was asked after `now`.
    return now - last < Away && (last + G_USEC_PER_SEC < typed || last > typed + 3 * G_USEC_PER_SEC);
}
// The address the caller came from over SSH, or none if it runs on this computer.
// This is manners, not a lock: programs of the user could change their environment.
inline std::string From(GDBusMethodInvocation *invocation)
{
    GVariant *answer = g_dbus_connection_call_sync(g_dbus_method_invocation_get_connection(invocation), "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "GetConnectionUnixProcessID", g_variant_new("(s)", g_dbus_method_invocation_get_sender(invocation)), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr);
    if (!answer) return "unknown";
    guint32 pid = 0; g_variant_get(answer, "(u)", &pid); g_variant_unref(answer);
    gchar *data = nullptr; gsize size = 0;
    if (!g_file_get_contents(("/proc/" + std::to_string(pid) + "/environ").c_str(), &data, &size, nullptr)) return "unknown";
    const std::string all = std::string(1, '\0') + std::string(data, size), name = std::string(1, '\0') + "SSH_CONNECTION=";
    g_free(data);
    const size_t at = all.find(name);
    if (at == std::string::npos) return "";
    const std::string address = all.substr(at + name.size(), all.find_first_of(std::string(" \0", 2), at + name.size()) - at - name.size());
    return address == "::1" || !address.compare(0, 4, "127.") ? "" : address;
}
inline void Open(GDBusMethodInvocation *invocation)
{
    if (!owner.empty() && owner != Sender(invocation))
        return Answer(invocation, "error: another large language model is using this computer, and only one can at a time. Try again when it is finished.");
    if (opened) { Called(); return Answer(invocation, "ok"); }
    if (asking) return Answer(invocation, "error: the user is being asked already");
    const gint64 now = g_get_monotonic_time();
    from = From(invocation);
    const bool trusted = from.empty() || (from != "unknown" && allowed.find(" " + from + " ") != std::string::npos);
    if (!trusted && now < refused_until) return Answer(invocation, Refused);
    owner = Sender(invocation);
    watch = g_bus_watch_name_on_connection(g_dbus_method_invocation_get_connection(invocation), owner.c_str(), G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr,
        [](GDBusConnection *, const char *, gpointer) { if (asking) { question(false); Permitted("error: gone"); } else Close(); }, nullptr, nullptr);
    if (now >= stopped_until && (trusted || !InUse(now))) return Answer(invocation, Begin());
    left = Unanswered;
    if (!question(true)) { Close(); return Answer(invocation, Starting); }
    asking = invocation;
    unanswered = g_timeout_add_seconds(1, [](gpointer) -> gboolean {
        if (--left) { counted(); return G_SOURCE_CONTINUE; }
        unanswered = 0; question(false); Permitted("error: the user of this computer was asked to allow it, and did not answer. Try again later.");
        return G_SOURCE_REMOVE; }, nullptr);
}
// Whether the caller may do something now; else it has its answer.
inline bool Allowed(GDBusMethodInvocation *invocation)
{
    if (opened && owner == Sender(invocation)) { Called(); return true; }
    if (!stopped.empty() && stopped == Sender(invocation)) { Answer(invocation, Stopped); return false; }
    Answer(invocation, "error: no session is open. Call open_session first, and close_session when the whole task is done.");
    return false;
}
inline void Serve()
{
    LinuxRobot::moved = [] { typed = g_get_monotonic_time(); }; // the user did not
    // A connection of its own: a sandboxed program that may talk to the tray
    // may talk to every name of the connection that has it.
    gchar *address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    GDBusConnection *bus = !address ? nullptr : g_dbus_connection_new_for_address_sync(address,
        GDBusConnectionFlags(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION), nullptr, nullptr, nullptr);
    g_free(address);
    if (!bus) return;
    static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='io.github.nmac101.Yesterdesk'><method name='Do'>"
        "<arg type='s' direction='in'/><arg type='u' direction='in'/><arg type='i' direction='in'/><arg type='i' direction='in'/><arg type='s' direction='in'/>"
        "<arg type='s' direction='out'/></method><method name='Permit'><arg type='b' direction='in'/><arg type='s' direction='out'/></method>"
        "<method name='Open'><arg type='s' direction='out'/></method><method name='Close'><arg type='s' direction='out'/></method></interface></node>", nullptr);
    static const GDBusInterfaceVTable table = {
        [](GDBusConnection *, const char *, const char *, const char *, const char *method, GVariant *arguments, GDBusMethodInvocation *invocation, gpointer) {
            if (!strcmp(method, "Open")) return Open(invocation);
            if (!Allowed(invocation)) return;
            if (!strcmp(method, "Close")) { Close(); return Answer(invocation, "ok"); }
            if (!strcmp(method, "Permit")) // asked before each tool; true: it presses a real key or button now, and asks again afterwards
            {
                gboolean types = FALSE; g_variant_get(arguments, "(b)", &types);
                if (types) typed = keys = g_get_monotonic_time();
                LinuxHold::Lock(!types);
                return Answer(invocation, "ok");
            }
            const char *what = "", *text = ""; unsigned h = 0; int a = 0, b = 0;
            g_variant_get(arguments, "(&suii&s)", &what, &h, &a, &b, &text);
            const Call call{what, h, a, b, text};
            const Then answer = [invocation](const std::string &said) { Answer(invocation, said); };
            if (call.what == "select" && a < 0) return answer("error: there is no such row");
            // For a control of a Linux program, by its place on the screen.
            if (call.what == "point") return LinuxRobot::Go(a, b, call.text == "click", [answer] { answer(opened ? "ok" : Stopped); });
            spot(call, [call, answer](const Place *place) {
                if (!place) return act(call, answer);
                LinuxRobot::Go(place->x, place->y, place->click, [call, answer] { if (opened) act(call, answer); else answer(Stopped); });
            });
        }, nullptr, nullptr, {}};
    g_dbus_connection_register_object(bus, Path, node->interfaces[0], &table, nullptr, nullptr, nullptr);
    g_bus_own_name_on_connection(bus, Name, G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);
}
} // namespace LinuxAutomation
