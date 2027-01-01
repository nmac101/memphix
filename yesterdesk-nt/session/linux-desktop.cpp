// SPDX-License-Identifier: GPL-2.0-or-later
/* linux-desktop WINE SHELL: what Linux programs have of a desktop in this session,
 * with the code of yesterdesk-shared (one program of its own, under the GPL):
 *
 *   portal/dialogs.h     their file dialogs and message boxes are the shell's own
 *   portal/casts.h       screen sharing, with a dialog that asks what to share
 *   session/players.h    the keys for players, and those for mail, the browser,
 *                        the calculator and My Computer (wm.c has volume and brightness)
 *   session/inhibit.h    films and calls keep the screen saver and standby away
 *   session/sounds.h     their sounds are those of the chosen sound scheme
 *   session/proxy.h      the proxy server of Internet Options
 *   session/autostart.h  the programs that start with a login
 *
 * It also tells Windows programs of sleep and of the battery, as the kernel has it.
 *
 * linux-desktop.exe beside it (session/linux-desktop.c) is the Windows half. The
 * supervisor starts it once the desktop is there. */
#include "../../yesterdesk-shared/portal/casts.h"
#include "../../yesterdesk-shared/portal/dialogs.h"
#include "../../yesterdesk-shared/session/autostart.h"
#include "../../yesterdesk-shared/session/inhibit.h"
#include "../../yesterdesk-shared/session/players.h"
#include "../../yesterdesk-shared/session/proxy.h"
#include "../../yesterdesk-shared/session/sounds.h"
#include <X11/XF86keysym.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <algorithm>
#include <fstream>
#include <gio/gdesktopappinfo.h>
#include <linux/netlink.h>
#include <set>
#include <sys/socket.h>
#include <unistd.h>

static const char *wine;
static std::string windows_half;
static Display *display;
static GDBusConnection *bus;
static LinuxCast::Casts casts;

// Runs linux-desktop.exe ARGUMENTS with TEXTS, and gives its answer.
static void windows(std::vector<const char *> arguments, const std::vector<std::string> &texts, std::function<void(std::vector<std::string>)> answered)
{
    std::string input;
    for (const auto &text : texts) input.append(text.c_str(), text.size() + 1);
    arguments.insert(arguments.begin(), {wine, windows_half.c_str()});
    arguments.push_back(nullptr);
    GError *error = nullptr;
    GSubprocess *process = g_subprocess_newv(arguments.data(), GSubprocessFlags(G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE), &error);
    if (!process)
    {
        fprintf(stderr, "linux-desktop: %s\n", error->message);
        g_error_free(error);
        return answered({});
    }
    GBytes *bytes = g_bytes_new(input.data(), input.size());
    g_subprocess_communicate_async(process, bytes, nullptr, [](GObject *source, GAsyncResult *result, gpointer data) {
        auto *done = static_cast<std::function<void(std::vector<std::string>)> *>(data);
        GBytes *output = nullptr;
        std::vector<std::string> answer;
        if (g_subprocess_communicate_finish(G_SUBPROCESS(source), result, &output, nullptr, nullptr) && output)
        {
            gsize size = 0;
            const char *at = static_cast<const char *>(g_bytes_get_data(output, &size)), *end = at + size;
            for (const char *next; at < end && (next = static_cast<const char *>(memchr(at, 0, size_t(end - at)))); at = next + 1) answer.emplace_back(at);
            g_bytes_unref(output);
        }
        g_object_unref(source);
        (*done)(answer);
        delete done;
    }, new std::function<void(std::vector<std::string>)>(std::move(answered)));
    g_bytes_unref(bytes);
}

class Shown : public LinuxDialog::Dialogs
{
  public:
    Shown()
    {
        ansi = [](const std::string &text) { return text; };
        start = [this](unsigned id) {
            using namespace LinuxDialog;
            const Asked &asked = open.at(id);
            const char *kind = asked.flags & Box ? "message" : asked.flags & Folder ? "folder" : asked.flags & Save ? "save" : asked.flags & Several ? "several" : "open";
            std::vector<std::string> texts{kind, std::to_string(asked.owner), std::to_string(asked.flags & Box ? asked.type : asked.filter), asked.title};
            if (asked.flags & Box) texts.push_back(asked.text);
            else
            {
                texts.insert(texts.end(), {asked.folder, asked.name, std::to_string(asked.controls.size())});
                for (const Control &control : asked.controls)
                {
                    texts.insert(texts.end(), {std::to_string(control.active), control.label, control.rows.empty() ? "check" : "list"});
                    for (const auto &[row, text] : control.rows) texts.push_back(text);
                    if (!control.rows.empty()) texts.push_back("");
                }
                for (GVariant *filter : asked.filters)
                {
                    const char *name = "";
                    g_variant_get_child(filter, 0, "&s", &name);
                    texts.insert(texts.end(), {name, Patterns(filter)});
                }
            }
            windows({"--dialog"}, texts, [this, id](std::vector<std::string> answer) {
                const auto at = open.find(id);
                if (at == open.end()) return;
                // The controls of Open and Save As come before the files.
                size_t files = 1;
                if (answer.size() > 1 && !(at->second.flags & (Folder | Box)))
                    for (Control &control : at->second.controls) if (files < answer.size()) control.active = atoi(answer[files++].c_str());
                if (!answer.empty()) at->second.chosen.assign(answer.begin() + files, answer.end());
                End(id, answer.empty() ? 1 : 0, answer.empty() ? 0 : unsigned(strtoul(answer[0].c_str(), nullptr, 10)));
            });
            return true;
        };
    }
};
static Shown dialogs;

// A property of a window, as text or as numbers.
static std::string text_of(Window window, const char *name)
{
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char *data = nullptr;
    std::string text;
    if (!XGetWindowProperty(display, window, XInternAtom(display, name, False), 0, 1024, False, AnyPropertyType, &type, &format, &count, &left, &data) && data)
    {
        if (format == 8) text.assign(reinterpret_cast<char *>(data), count);
        if (format == 8 && type == XA_STRING)
            if (gchar *utf8 = g_convert(text.data(), gssize(text.size()), "UTF-8", "ISO-8859-1", nullptr, nullptr, nullptr)) { text = utf8; g_free(utf8); }
        XFree(data);
    }
    return text;
}
static std::vector<unsigned long> numbers_of(Window window, const char *name)
{
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, left = 0;
    unsigned char *data = nullptr;
    std::vector<unsigned long> all;
    if (!XGetWindowProperty(display, window, XInternAtom(display, name, False), 0, 1024, False, AnyPropertyType, &type, &format, &count, &left, &data) && data)
    {
        if (format == 32) all.assign(reinterpret_cast<unsigned long *>(data), reinterpret_cast<unsigned long *>(data) + count);
        XFree(data);
    }
    return all;
}
// The windows with a button on the taskbar.
static std::vector<std::pair<unsigned long, std::string>> shared_windows()
{
    std::vector<std::pair<unsigned long, std::string>> out;
    const auto has = [](Window window, const char *property, const char *value) {
        const auto all = numbers_of(window, property);
        return std::find(all.begin(), all.end(), XInternAtom(display, value, False)) != all.end();
    };
    for (const Window window : numbers_of(DefaultRootWindow(display), "_NET_CLIENT_LIST"))
    {
        std::string title = text_of(window, "_NET_WM_NAME");
        if (title.empty()) title = text_of(window, "WM_NAME");
        if (title.empty() || has(window, "_NET_WM_STATE", "_NET_WM_STATE_SKIP_TASKBAR") || has(window, "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN") ||
            has(window, "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DESKTOP") || has(window, "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK")) continue;
        out.emplace_back(window, title);
    }
    return out;
}

static void launch(GDesktopAppInfo *app)
{
    GError *error = nullptr;
    if (!g_app_info_launch(G_APP_INFO(app), nullptr, nullptr, &error))
    {
        fprintf(stderr, "linux-desktop: %s: %s\n", g_app_info_get_name(G_APP_INFO(app)), error->message);
        g_error_free(error);
    }
    g_object_unref(app);
}

struct Key { KeySym symbol; const char *name, *scheme; };
static const Key KEYS[] = {
    {XF86XK_AudioPlay, "PlayPause", nullptr}, {XF86XK_AudioPause, "PlayPause", nullptr}, {XF86XK_AudioStop, "Stop", nullptr},
    {XF86XK_AudioPrev, "Previous", nullptr}, {XF86XK_AudioNext, "Next", nullptr},
    {XF86XK_WWW, "web", "x-scheme-handler/http"}, {XF86XK_HomePage, "web", "x-scheme-handler/http"}, {XF86XK_Mail, "mail", "x-scheme-handler/mailto"},
    {XF86XK_Calculator, "calculator", nullptr}, {XF86XK_Explorer, "computer", nullptr}, {XF86XK_MyComputer, "computer", nullptr},
    {XF86XK_Documents, "documents", nullptr}, {XF86XK_Launch7, "pictures", nullptr}, {XF86XK_Launch8, "music", nullptr}, {XF86XK_AudioMedia, "media", nullptr}, {XF86XK_Tools, "media", nullptr}};

static void pressed(const Key &key)
{
    const std::string name = key.name;
    if (key.scheme)
        if (GAppInfo *app = g_app_info_get_default_for_type(key.scheme, FALSE)) return launch(G_DESKTOP_APP_INFO(app));
    if (g_ascii_islower(name[0])) return windows({"--key", key.name}, {}, [](std::vector<std::string>) {});
    // What plays gets the key; then an open player of Windows, then one of Linux.
    if (const std::string player = Players::Find(bus, true); !player.empty()) return Players::Tell(bus, player, key.name);
    windows({"--key", key.name}, {}, [name](std::vector<std::string> answer) {
        if (!answer.empty() && answer[0] == "1") return;
        if (const std::string player = Players::Find(bus, false); !player.empty()) Players::Tell(bus, player, name.c_str());
    });
}
static void grab_keys()
{
    XUngrabKey(display, AnyKey, AnyModifier, DefaultRootWindow(display));
    for (const Key &key : KEYS)
        if (const KeyCode code = XKeysymToKeycode(display, key.symbol))
            for (unsigned locks : {0u, unsigned(LockMask), unsigned(Mod2Mask), unsigned(LockMask | Mod2Mask)})
                XGrabKey(display, code, locks, DefaultRootWindow(display), False, GrabModeAsync, GrabModeAsync);
    XFlush(display);
}
static gboolean x_events(gint, GIOCondition condition, gpointer)
{
    static KeyCode held;
    if (condition & (G_IO_HUP | G_IO_ERR)) exit(0);
    while (XPending(display))
    {
        XEvent event;
        XNextEvent(display, &event);
        if (event.type == MappingNotify)
        {
            XRefreshKeyboardMapping(&event.xmapping);
            if (event.xmapping.request == MappingKeyboard) grab_keys();
        }
        else if (event.type == KeyRelease) held = 0;
        else if (event.type == KeyPress && event.xkey.keycode != held)
        {
            held = KeyCode(event.xkey.keycode);
            for (const Key &key : KEYS)
                if (key.symbol == XkbKeycodeToKeysym(display, held, 0, 0)) { pressed(key); break; }
        }
    }
    return G_SOURCE_CONTINUE;
}

// Windows programs hear of these as WM_POWERBROADCAST.
static void power(const char *event) { windows({"--power", event}, {}, [](std::vector<std::string>) {}); }
// On mains or not, and how full, of all supplies. Empty without a battery.
static std::string supplies()
{
    std::string state;
    bool battery = false;
    std::error_code error;
    std::set<std::filesystem::path> all;
    for (const auto &entry : std::filesystem::directory_iterator("/sys/class/power_supply", error)) all.insert(entry.path());
    for (const auto &path : all)
        for (const char *name : {"online", "status", "capacity"})
        {
            std::string word;
            if (!(std::ifstream(path / name) >> word)) continue;
            battery = battery || !strcmp(name, "capacity");
            state += word + ' ';
        }
    return battery ? state : "";
}
static void watch_power()
{
    if (GDBusConnection *system = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr))
        g_dbus_connection_signal_subscribe(system, "org.freedesktop.login1", "org.freedesktop.login1.Manager", "PrepareForSleep", "/org/freedesktop/login1", nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE, [](GDBusConnection *, const char *, const char *, const char *, const char *, GVariant *parameters, gpointer) {
                gboolean going = FALSE;
                if (!g_variant_is_of_type(parameters, G_VARIANT_TYPE("(b)"))) return;
                g_variant_get(parameters, "(b)", &going);
                power(going ? "suspend" : "resume");
            }, nullptr, nullptr);
    static std::string before = supplies();
    if (before.empty()) return;
    // The kernel says when a supply changes, so nothing has to look.
    sockaddr_nl from{};
    from.nl_family = AF_NETLINK;
    from.nl_groups = 1;
    const int events = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
    if (events < 0) return;
    if (bind(events, reinterpret_cast<sockaddr *>(&from), sizeof from)) { close(events); return; }
    g_unix_fd_add(events, G_IO_IN, [](gint fd, GIOCondition, gpointer) -> gboolean {
        char text[8192];
        bool ours = false;
        for (ssize_t size; (size = recv(fd, text, sizeof text, 0)) > 0;) ours = ours || memmem(text, size_t(size), "SUBSYSTEM=power_supply", 22);
        if (ours) if (std::string now = supplies(); now != before) { before = now; power("status"); }
        return G_SOURCE_CONTINUE;
    }, nullptr);
}

static void sounds()
{
    std::vector<std::string> keys{"sounds", "0", "0", ""};
    for (const auto &event : SoundTheme::Events) keys.push_back(SoundTheme::Key(event));
    windows({"--dialog"}, keys, [](std::vector<std::string> files) { SoundTheme::Write("YesterDesk-NT", files); });
}

// look.exe wrote these: on or off, the servers, where to go without one, the script.
static void proxy(const std::string &file)
{
    static std::string before;
    std::string on, server, without, script;
    std::ifstream in(file);
    if (!std::getline(in, on) || !std::getline(in, server) || !std::getline(in, without) || !std::getline(in, script)) return;
    const auto now = LinuxControl::Proxy::Parse(on == "1", server, without, script);
    const std::string all = on + server + "\n" + without + "\n" + script;
    // None at the start: what Linux has stays.
    if (all != before && !(before.empty() && now.Empty())) now.Tell();
    before = all;
}

int main(int count, char **arguments)
{
    if (count != 3 || !(display = XOpenDisplay(nullptr)))
    {
        fprintf(stderr, "usage: linux-desktop WINE xp|win7|win2k|reactos, on an X11 display\n");
        return 2;
    }
    wine = arguments[1];
    const std::string shell = arguments[2], beside = std::filesystem::read_symlink("/proc/self/exe").parent_path();
    windows_half = beside + "/linux-desktop.exe";
    setenv("YESTERDESK_CAST", (beside + "/yesterdesk-cast").c_str(), 0);
    if (const char *documents = g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS)) setenv("YESTERDESK_DOCUMENTS", documents, 0);
    bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);

    // A key that another program has, or a window that is gone.
    XSetErrorHandler([](Display *, XErrorEvent *) { return 0; });
    XkbSetDetectableAutoRepeat(display, True, nullptr);
    grab_keys();
    g_unix_fd_add(ConnectionNumber(display), GIOCondition(G_IO_IN | G_IO_HUP | G_IO_ERR), x_events, nullptr);

    casts.windows = [] { auto all = shared_windows(); x_events(0, G_IO_IN, nullptr); return all; };
    casts.pick = [](const std::vector<std::string> &names, std::function<void(int)> picked) {
        std::vector<std::string> texts{"pick", "0", "0", "Share Screen"};
        texts.insert(texts.end(), names.begin(), names.end());
        windows({"--dialog"}, texts, [picked](std::vector<std::string> answer) { picked(answer.empty() ? -1 : atoi(answer[0].c_str())); });
    };
    dialogs.served = [](GDBusConnection *on) { casts.Serve(on); };
    dialogs.named = LinuxCast::Casts::Renew;
    dialogs.Serve();
    sounds();
    watch_power();
    // Input is what the screen saver, standby and the monitor wait for (session/idle-watch.c).
    static LinuxSession::Inhibitors inhibitors;
    inhibitors.asked = [] {
        static guint timer;
        XResetScreenSaver(display); XFlush(display);
        if (!timer) timer = g_timeout_add_seconds(30, [](gpointer) -> gboolean {
            if (!inhibitors.Any()) { timer = 0; return G_SOURCE_REMOVE; }
            XResetScreenSaver(display); XFlush(display);
            return G_SOURCE_CONTINUE;
        }, nullptr);
    };
    inhibitors.Own();
    if (const char *look = g_getenv("YESTERDESK_NT_LOOK")) // session/look.c writes there when they change
    {
        static const std::string folder = look;
        proxy(folder + "/proxy");
        for (const char *name : {"sounds", "proxy"})
        {
            GFile *file = g_file_new_build_filename(look, name, nullptr);
            if (GFileMonitor *changes = g_file_monitor_file(file, G_FILE_MONITOR_NONE, nullptr, nullptr))
                g_signal_connect(changes, "changed", G_CALLBACK(+[](GFileMonitor *, GFile *, GFile *, GFileMonitorEvent event, gpointer which) {
                    if (event != G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT) return;
                    if (!strcmp(static_cast<const char *>(which), "proxy")) proxy(folder + "/proxy");
                    else sounds();
                }), const_cast<char *>(name));
            g_object_unref(file);
        }
    }
    LinuxSession::Autostart([&shell](const std::string &file, GDesktopAppInfo *app) {
        // XP and Windows 7 have a network icon of their own, and the supervisor starts fcitx5.
        if ((file == "nm-applet.desktop" && (shell == "xp" || shell == "win7")) || file.find("fcitx") != std::string::npos) return g_object_unref(app);
        // With a menu that the tray can show.
        if (file == "nm-applet.desktop")
        {
            g_object_unref(app);
            app = G_DESKTOP_APP_INFO(g_app_info_create_from_commandline("nm-applet --indicator", "Network", G_APP_INFO_CREATE_NONE, nullptr));
        }
        launch(app);
    });
    g_main_loop_run(g_main_loop_new(nullptr, FALSE));
}
