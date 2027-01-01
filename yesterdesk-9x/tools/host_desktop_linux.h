// SPDX-License-Identifier: GPL-2.0-or-later
// The Linux half of the desktop session (docs/DESKTOP-SESSION.md): the X11
// window manager that leaves everything to Windows, the tray icons and the
// Start menu of Linux programs. LINUX.EXE (tools/host_devices/desktop.c) is
// the other half.
#pragma once
#define Status int // an earlier header takes the name of Xlib away
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/XTest.h>
#undef Status
#include "host_logon_linux.h"
#include "host_automation_linux.h"
#include "host_counters_linux.h"
#include "host_sleep_linux.h"
#include "host_gtk_linux.h"
#include "host_cursors_linux.h"
#include "host_icons_linux.h"
#include "host_look_linux.h"
#include "../src/user_settings.h"
#include "host_volume.h"
#include "host_volume_linux.h"
#include "host_types_linux.h"
#include "host_update_linux.h"
#include "host_control_linux.h"
#include "host_dialog_linux.h"
#include "host_cast_linux.h"
#include "../src/files.h"
#include "../src/host_devices.h"
#include "../src/user.h"
#include "../src/x86_app.h"
#include <SDL.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include "host_media_keys_linux.h"
#include "host_windows_linux.h"
#include "host_xembed_linux.h"
#include "host_drag_picture_linux.h"
#include <algorithm>
#include <deque>
#include <gio/gdesktopappinfo.h>
#include <map>
#include <memory>
#include <poll.h>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <sys/stat.h>
#include <vector>

namespace LinuxDesktop
{
using Pixbuf = std::shared_ptr<GdkPixbuf>;
inline Pixbuf Own(GdkPixbuf *p) { return Pixbuf(p, [](GdkPixbuf *q) { if (q) g_object_unref(q); }); }
// UTF-8 as Windows-1252, "_" for what it does not have.
inline std::string Ansi(const std::string &text)
{
    // The font of the menus has no ellipsis.
    std::string plain = text;
    for (size_t at; (at = plain.find("\u2026")) != std::string::npos;) plain.replace(at, strlen("\u2026"), "...");
    char *made = g_convert_with_fallback(plain.c_str(), -1, "WINDOWS-1252", "UTF-8", "_", nullptr, nullptr, nullptr);
    std::string out = made ? made : "";
    g_free(made);
    return out;
}
inline void Text(AH_Desktop &to, const std::string &utf8) { snprintf(to.text, sizeof to.text, "%s", Ansi(utf8).c_str()); }
// The colour of a pixel on the grey of the taskbar and the menus, and whether
// Windows 98, which knows no half transparent icon, shows it at all.
inline bool Solid(const Pixbuf &image, int x, int y, unsigned &rgb)
{
    const guchar *p = gdk_pixbuf_read_pixels(image.get()) + y * gdk_pixbuf_get_rowstride(image.get()) +
                      x * gdk_pixbuf_get_n_channels(image.get());
    const unsigned alpha = gdk_pixbuf_get_has_alpha(image.get()) ? p[3] : 255;
    rgb = 0;
    for (int c = 0; c < 3; ++c) rgb = rgb << 8 | (p[c] * alpha + 0xc0 * (255 - alpha)) / 255;
    return alpha >= 96;
}
inline Pixbuf Scaled(const Pixbuf &image, int size)
{
    if (!image || (gdk_pixbuf_get_width(image.get()) == size && gdk_pixbuf_get_height(image.get()) == size)) return image;
    return Own(gdk_pixbuf_scale_simple(image.get(), size, size, GDK_INTERP_BILINEAR));
}
inline void Icon(AH_Desktop &to, Pixbuf image)
{
    image = Scaled(image, 16);
    if (!image) return;
    memset(to.mask, 0xff, sizeof to.mask);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x)
            if (unsigned rgb = 0; Solid(image, x, y, rgb))
            {
                to.pixels[y * 16 + x] = rgb;
                to.mask[y * 2 + x / 8] &= ~(0x80 >> (x % 8));
            }
    to.flags |= AH_DESK_ICON;
}
// The user's own icon theme, for what Windows has no icon for: the one of
// this program is the theme made of Windows.
inline GtkIconTheme *Logos()
{
    static GtkIconTheme *theme = [] {
        GtkIconTheme *made = gtk_icon_theme_new();
        gchar *name = nullptr;
        g_object_get(gtk_settings_get_default(), "gtk-icon-theme-name", &name, nullptr);
        gtk_icon_theme_set_custom_theme(made, name && strcmp(name, LinuxIcons::Theme) ? name : "Adwaita");
        g_free(name);
        return made;
    }();
    return theme;
}
inline Pixbuf Themed(const std::string &name, int size)
{
    if (name.empty()) return {};
    if (auto real = LinuxIcons::Real(name, size)) return real;
    // From a large one: a logo made for 16 pixels has lost its edges already.
    if (name[0] == '/') return LinuxIcons::Drawn(Own(gdk_pixbuf_new_from_file_at_size(name.c_str(), 64, 64, nullptr)), size);
    return LinuxIcons::Drawn(Own(gtk_icon_theme_load_icon(Logos(), name.c_str(), size < 48 ? 48 : 64, GTK_ICON_LOOKUP_FORCE_SIZE, nullptr)), size);
}
inline Pixbuf Fallback(int size) { return Themed("application-x-executable", size); }
// An .ico of 24-bit images, which every icon reader of Windows 98 takes.
inline std::string IconFile(const std::vector<Pixbuf> &images)
{
    std::string head, data;
    auto put = [](std::string &to, unsigned value, int bytes) { while (bytes--) { to += char(value); value >>= 8; } };
    put(head, 0, 2); put(head, 1, 2); put(head, images.size(), 2);
    for (const auto &image : images)
    {
        const int size = gdk_pixbuf_get_width(image.get()), stride = (size * 3 + 3) & ~3, mask_stride = (size + 31) / 32 * 4;
        std::string colours(size_t(stride) * size, 0), mask(size_t(mask_stride) * size, 0);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                unsigned rgb = 0;
                const int row = size - 1 - y;
                if (Solid(image, x, y, rgb))
                    for (int c = 0; c < 3; ++c) colours[row * stride + x * 3 + c] = char(rgb >> (8 * c));
                else mask[row * mask_stride + x / 8] |= char(0x80 >> (x % 8));
            }
        const unsigned bytes = 40 + colours.size() + mask.size();
        put(head, size, 1); put(head, size, 1); put(head, 0, 2); put(head, 1, 2); put(head, 24, 2);
        put(head, bytes, 4); put(head, 6 + 16 * images.size() + data.size(), 4);
        put(data, 40, 4); put(data, size, 4); put(data, size * 2, 4); put(data, 1, 2); put(data, 24, 2);
        put(data, 0, 4); put(data, bytes - 40, 4);
        for (int i = 0; i < 4; ++i) put(data, 0, 4);
        data += colours + mask;
    }
    return head + data;
}
// A shell link to a program on C:, with arguments and an icon. Explorer's
// Start menu opens the target by its item list: My Computer, C:, and an item
// for each part of the path. The sizes and dates in them may be zero.
// Without an icon it is a link to a folder.
inline std::string Shortcut(const std::string &target, const std::string &arguments, const std::string &icon, const std::string &comment)
{
    std::string out;
    auto put = [&](unsigned value, int bytes) { while (bytes--) { out += char(value); value >>= 8; } };
    auto text = [&](const std::string &value) { put(value.size(), 2); out += value; };
    static const unsigned char shell_link[16] = {1, 0x14, 2, 0, 0, 0, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46};
    put(0x4c, 4); out.append(reinterpret_cast<const char *>(shell_link), 16);
    const bool folder = icon.empty();
    put(0x01 | 0x02 | (folder ? 0 : 0x04 | 0x20 | 0x40), 4); // item list, link info, comment, arguments, icon
    put(folder ? 0x10 : 0x20, 4);
    for (int i = 0; i < 8; ++i) put(0, 4); // times, size, icon index
    put(1, 4); put(0, 4); put(0, 4); put(0, 4);
    std::string list("\x14\0\x1f\x50\xe0\x4f\xd0\x20\xea\x3a\x69\x10\xa2\xd8\x08\0\x2b\x30\x30\x9d", 20);
    list += std::string("\x19\0\x2f", 3) + target.substr(0, 3) + std::string(19, '\0');
    for (size_t at = 3; at < target.size();)
    {
        const size_t next = std::min(target.find('\\', at), target.size());
        const std::string part = target.substr(at, next - at);
        // Kind, size, date and time, attributes, the name and no other short name.
        const bool inner = folder || next < target.size();
        std::string item(1, inner ? '\x31' : '\x32');
        item += std::string(9, '\0') + (inner ? '\x10' : '\x20') + '\0' + part + std::string(2, '\0');
        if (item.size() & 1) item += '\0';
        list += char(item.size() + 2); list += '\0'; list += item;
        at = next + 1;
    }
    put(list.size() + 2, 2); out += list; put(0, 2);
    const unsigned path = 28 + 17, end = path + target.size() + 1;
    put(end + 1, 4); put(28, 4); put(1, 4); put(28, 4); put(path, 4); put(0, 4); put(end, 4);
    put(17, 4); put(3, 4); put(0, 4); put(16, 4); put(0, 1);
    out += target; put(0, 1); put(0, 1);
    if (!folder) { text(comment); text(arguments); text(icon); }
    put(0, 4);
    return out;
}

// The arguments of a shell link, which for one of ours is the id of the program.
inline std::string LinkArguments(const std::string &link)
{
    const auto word = [&](size_t at) { return at + 2 <= link.size() ? unsigned((unsigned char)link[at] | (unsigned char)link[at + 1] << 8) : 0u; };
    if (link.size() < 0x4c || word(0) != 0x4c) return {};
    const unsigned flags = word(20), wide = flags & 0x80 ? 2 : 1;
    size_t at = 0x4c;
    if (flags & 1) at += 2 + word(at); // item list
    if (flags & 2) at += word(at) | size_t(word(at + 2)) << 16; // link info
    for (const unsigned part : {4u, 8u, 0x10u, 0x20u}) // comment, relative path, folder, arguments
        if (flags & part)
        {
            const size_t length = word(at) * wide;
            if (at + 2 + length > link.size()) return {};
            if (part == 0x20) { std::string out; for (size_t i = 0; i < length; i += wide) out += link[at + 2 + i]; return out; }
            at += 2 + length;
        }
    return {};
}

class Desktop final : public HostDevices::Desktop
{
    std::deque<AH_Desktop> queue;
    unsigned agent = 0;
    LinuxVolume::Master &volume = LinuxVolume::Shared();
    // What Linux programs show of the user's scheme, as last seen and as written.
    std::string look, looked_like, chosen, pointed;
    LinuxLook::Settings settings;
    LinuxControl::Panel panel;
    LinuxSleep::Power power;
    LinuxCursors::Trails trails;
    unsigned dressed = 0;
    bool waiting = false;
    // Once a second, and when it stays: the Control Panel changes a scheme in steps.
    void Dress(X86::Application &app)
    {
        if (dressed && SDL_GetTicks() - dressed < 1000) return;
        const bool first = !dressed;
        dressed = std::max(1u, unsigned(SDL_GetTicks()));
        const std::string pointers = LinuxCursors::Chosen();
        if ((first || pointers == chosen) && (first || pointers != pointed))
        {
            pointed = pointers;
            if (LinuxCursors::Write(app, LinuxTypes::HostPath("C:\\WINDOWS\\SYSTEM\\OLE32.DLL"))) LinuxCursors::Root(display);
        }
        chosen = pointers;
        LinuxLook::Scheme scheme;
        std::copy_n(Win98Frame::SystemColorAnswers(), std::size(scheme.colors), scheme.colors);
        unsigned char log[50];
        if (User::SystemSettings().Font(0x506, log)) scheme.message = LinuxLook::Font::From(log);
        if (User::SystemSettings().Font(0x501, log)) scheme.menu = LinuxLook::Font::From(log);
        const std::string name = LinuxLook::Name(scheme);
        const char *sheet = getenv("YESTERDESK_LOOK"), *config = getenv("YESTERDESK_CONFIG");
        if (sheet && config && (first || name == look) && name != looked_like)
        {
            looked_like = name;
            gchar *text = nullptr;
            if (g_file_get_contents(sheet, &text, nullptr, nullptr) &&
                LinuxLook::Write(scheme, std::filesystem::path(g_get_home_dir()) / ".themes", text, config, panel.kde)) LinuxLook::Tell(settings, display, scheme, panel.strings, panel.numbers);
            else fprintf(stderr, "NEO98 desktop: the theme of Linux programs was not written\n");
            g_free(text);
        }
        look = name;
    }
    void Send(AH_Desktop record)
    {
        if (!agent) return;
        record.version = AH_VERSION;
        queue.push_back(record);
        User::PostMessage(agent, 0x401, 0, 0);
    }

    // --- The window manager --------------------------------------------------
    // Windows is the window manager of the session. Its windows are windows of
    // X11 too (host_windows_linux.h), and every Linux window has a window of
    // LINUX.EXE, its proxy, with the frame and the behaviour Windows gives it:
    // `frame` shows the proxy and holds the Linux window at its client area.
    // Size, place, order and focus are read from USER, never kept here.
    Display *display = nullptr, *sdl_display = nullptr;
    SDL_Window *canvas = nullptr;            // shows Windows, inside `shell`
    unsigned long root = 0, shell = 0, check = 0, canvas_id = 0;
    SDL_Rect area{};                         // the guest's screen on the X11 screen
    struct Client
    {
        unsigned long frame = 0, parent = 0;
        unsigned long shield = 0;            // over a program that waits for a dialog of Windows
        std::string title;
        AH_Desktop icon{};
        unsigned proxy = 0, flags = 0;
        int x = 0, y = 0, w = 1, h = 1, limits[4] = {}; // of the client itself, X11 screen
        int in_x = 0, in_y = 0;              // and where it is in the frame
        bool shown = false, full = false, sent = false, whole = false; // `whole`: it has the screen now
        std::vector<unsigned long> state, other; // _NET_WM_STATE, and what the program put there itself
    };
    std::map<unsigned, Client> clients;
    LinuxWindows::Screen windows;
    bool listed = false;                     // the lists of the root window are right
    unsigned told = 0, front = 0;            // when, and with which window in front
    std::set<unsigned> stale;                // clients whose properties changed
    unsigned focused = ~0u, loose = 0;
    bool super = false, alt = false, switching = false, dragging = false;
    unsigned looked = 0, rung = 0;
    int bells = 0;                           // the events of XKB, or none
    int pointer_x = -1, pointer_y = -1;
    char keys[32] = {};
    // The windows of others go away at any time: an error of this connection
    // means nothing. GDK and SDL have handlers of their own for theirs, so
    // every answer has to be in before the handler goes.
    static inline bool failed = false;
    struct Quiet
    {
        Display *display;
        XErrorHandler before = XSetErrorHandler([](Display *, XErrorEvent *) { failed = true; return 0; });
        unsigned long first = NextRequest(display);
        explicit Quiet(Display *d) : display(d) {}
        ~Quiet() { if (NextRequest(display) != first) XSync(display, False); XSetErrorHandler(before); }
    };
    Atom Name(const char *name) { return XInternAtom(display, name, False); }
    std::vector<unsigned long> Property(unsigned long window, const char *name, long most = 1024)
    {
        Atom type = 0; int format = 0; unsigned long count = 0, left = 0; unsigned char *data = nullptr;
        std::vector<unsigned long> out;
        if (!XGetWindowProperty(display, window, Name(name), 0, most, False, AnyPropertyType, &type, &format, &count, &left, &data) &&
            data && format == 32)
            out.assign(reinterpret_cast<unsigned long *>(data), reinterpret_cast<unsigned long *>(data) + count);
        if (data) XFree(data);
        return out;
    }
    void SetProperty(unsigned long window, const char *name, Atom type, const std::vector<unsigned long> &values)
    {
        XChangeProperty(display, window, Name(name), type, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char *>(values.data()), int(values.size()));
    }
    bool Holds(unsigned long window, const char *property, std::initializer_list<const char *> names)
    {
        for (const unsigned long atom : Property(window, property))
            for (const char *name : names) if (atom == Name(name)) return true;
        return false;
    }
    std::string Title(unsigned long window)
    {
        for (const char *name : {"_NET_WM_NAME", "WM_NAME"})
        {
            XTextProperty text{}; char **list = nullptr; int count = 0; std::string out;
            if (!XGetTextProperty(display, window, &text, Name(name))) continue;
            if (Xutf8TextPropertyToTextList(display, &text, &list, &count) >= 0 && count) out = list[0];
            if (list) XFreeStringList(list);
            if (text.value) XFree(text.value);
            if (!out.empty()) return out;
        }
        return "";
    }
    Pixbuf WindowIcon(unsigned long window)
    {
        const auto data = Property(window, "_NET_WM_ICON", 1 << 20);
        size_t best = 0; unsigned long best_size = 0;
        for (size_t i = 0; i + 2 < data.size();)
        {
            const unsigned long w = data[i], h = data[i + 1];
            if (!w || !h || w > 1024 || h > 1024 || w * h > data.size() - i - 2) break;
            // The smallest that is at least 16, else the largest.
            if (w == h && (!best_size || (w >= 16 && w < best_size) || (best_size < 16 && w > best_size))) best = i, best_size = w;
            i += 2 + w * h;
        }
        if (best_size)
        {
            auto image = Own(gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, best_size, best_size));
            guchar *to = gdk_pixbuf_get_pixels(image.get()); const int stride = gdk_pixbuf_get_rowstride(image.get());
            for (size_t i = 0; i < best_size * best_size; ++i)
            {
                const unsigned long argb = data[best + 2 + i];
                guchar *p = to + i / best_size * stride + i % best_size * 4;
                p[0] = argb >> 16; p[1] = argb >> 8; p[2] = argb; p[3] = argb >> 24;
            }
            return LinuxIcons::Drawn(image, 16);
        }
        XClassHint hint{}; Pixbuf image;
        if (XGetClassHint(display, window, &hint))
        {
            for (const char *name : {hint.res_class, hint.res_name})
                if (name && !image)
                { char *lower = g_utf8_strdown(name, -1); image = Themed(lower ? lower : "", 16); g_free(lower); }
            if (hint.res_name) XFree(hint.res_name);
            if (hint.res_class) XFree(hint.res_class);
        }
        return image ? image : Fallback(16);
    }
    void Tell(unsigned long window, const char *protocol)
    {
        XEvent event{};
        event.xclient.type = ClientMessage; event.xclient.window = window;
        event.xclient.message_type = Name("WM_PROTOCOLS"); event.xclient.format = 32;
        event.xclient.data.l[0] = long(Name(protocol)); event.xclient.data.l[1] = CurrentTime;
        XSendEvent(display, window, False, NoEventMask, &event);
    }
    void Close(unsigned long window)
    {
        if (Holds(window, "WM_PROTOCOLS", {"WM_DELETE_WINDOW"})) Tell(window, "WM_DELETE_WINDOW");
        else XKillClient(display, window);
    }
    // A program learns its place on the screen only from this message: its
    // window never moves inside the frame.
    void Placed(unsigned long window, int x, int y, int w, int h)
    {
        XEvent event{};
        event.xconfigure.type = ConfigureNotify;
        event.xconfigure.event = event.xconfigure.window = window;
        event.xconfigure.x = x; event.xconfigure.y = y; event.xconfigure.width = w; event.xconfigure.height = h;
        XSendEvent(display, window, False, StructureNotifyMask, &event);
    }
    static void Command(unsigned proxy, unsigned command) { if (proxy) User::PostMessage(proxy, 0x112, command, 0); } // WM_SYSCOMMAND
    // What the window is: read when it appears and when a property changes.
    void Read(unsigned id, Client &c)
    {
        c.title = Title(id);
        c.icon = {}; Icon(c.icon, WindowIcon(id));
        XSizeHints hints{}; long given = 0;
        if (!XGetWMNormalHints(display, id, &hints, &given)) hints.flags = 0;
        for (int &limit : c.limits) limit = 0;
        if (hints.flags & PMinSize) c.limits[0] = hints.min_width, c.limits[1] = hints.min_height;
        if (hints.flags & PMaxSize) c.limits[2] = hints.max_width, c.limits[3] = hints.max_height;
        c.flags = 0;
        if (c.limits[0] && c.limits[0] == c.limits[2] && c.limits[1] == c.limits[3]) c.flags |= AH_DESK_FIXED;
        if ((hints.flags & USPosition) || ((hints.flags & PPosition) && (c.x || c.y))) c.flags |= AH_DESK_PLACED;
        Window parent = 0;
        const bool transient = XGetTransientForHint(display, id, &parent);
        c.parent = transient && parent != root && parent != id ? parent : 0;
        if (transient || Holds(id, "_NET_WM_STATE", {"_NET_WM_STATE_SKIP_TASKBAR"}) ||
            Holds(id, "_NET_WM_WINDOW_TYPE", {"_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_WINDOW_TYPE_UTILITY"}))
            c.flags |= AH_DESK_DIALOG;
        if (Holds(id, "_NET_WM_WINDOW_TYPE", {"_NET_WM_WINDOW_TYPE_SPLASH", "_NET_WM_WINDOW_TYPE_NOTIFICATION"})) c.flags |= AH_DESK_BARE;
        // A program that draws its own title bar, or wants none (Firefox, GNOME's):
        // MWM_HINTS_DECORATIONS without the title; MWM_DECOR_ALL turns the list around.
        if (const auto wish = Property(id, "_MOTIF_WM_HINTS"); wish.size() > 2 && wish[0] & 2 && !(wish[2] & 1) == !(wish[2] & 8)) c.flags |= AH_DESK_PLAIN;
    }
    void SendWindow(unsigned id, Client &c, bool icon, unsigned flags = 0)
    {
        AH_Desktop record{};
        if (icon) record = c.icon;
        record.op = AH_DESK_WINDOW; record.id = id; record.parent = unsigned(c.parent);
        record.flags |= c.flags | flags;
        record.x = c.x - area.x; record.y = c.y - area.y; record.w = c.w; record.h = c.h;
        record.min_w = c.limits[0]; record.min_h = c.limits[1]; record.max_w = c.limits[2]; record.max_h = c.limits[3];
        Text(record, c.title);
        if (agent) c.sent = true;
        Send(record);
    }
    void List() { listed = false; }
    void Stack(unsigned long window)
    {
        XWindowChanges change{}; change.sibling = shell; change.stack_mode = 0; // Above, a name SDL's users undefine
        XConfigureWindow(display, window, CWSibling | CWStackMode, &change);
    }
    // `adopted`: the window was on the screen before this window manager.
    void Manage(unsigned long window, bool adopted)
    {
        const unsigned id = unsigned(window);
        if (window == shell) { XMapWindow(display, shell); return; }
        if (const auto at = clients.find(id); at != clients.end())
        {
            XMapWindow(display, window);
            Command(at->second.proxy, 0xf120); // SC_RESTORE
            return;
        }
        XWindowAttributes now{};
        if (!XGetWindowAttributes(display, window, &now) || now.override_redirect || now.c_class == InputOnly) return;
        // A tray icon that looks for its tray. Qt 4, 5 and early 6 give every window of theirs the property, and a type.
        if (!Property(window, "_XEMBED_INFO").empty() && (Property(window, "_NET_WM_WINDOW_TYPE").empty() || (now.width <= 48 && now.height <= 48))) return;
        if (Holds(window, "_NET_WM_WINDOW_TYPE", {"_NET_WM_WINDOW_TYPE_DOCK", "_NET_WM_WINDOW_TYPE_DESKTOP"}))
        { XMapWindow(display, window); return; }
        Client c;
        c.x = now.x; c.y = now.y; c.w = now.width; c.h = now.height;
        Read(id, c);
        if (adopted)
        {
            // The inside of the window stays where it is: the frame of the Windows before was around it.
            c.flags |= AH_DESK_PLACED;
            if (const auto frame = Property(window, "_NET_FRAME_EXTENTS"); frame.size() == 4) c.x -= int(frame[0]), c.y -= int(frame[2]);
        }
        c.state = c.other = Property(window, "_NET_WM_STATE"); // also what a Windows that crashed left there
        c.full = Holds(window, "_NET_WM_STATE", {"_NET_WM_STATE_FULLSCREEN"});
        for (const char *ours : {"_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_HIDDEN", "_NET_WM_STATE_FOCUSED",
                                 "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ"})
            c.other.erase(std::remove(c.other.begin(), c.other.end(), Name(ours)), c.other.end());
        if (!(c.flags & AH_DESK_PLACED)) c.x = area.x + (area.w - c.w) / 2, c.y = area.y + (area.h - c.h) / 2;
        XSetWindowAttributes attributes{};
        attributes.override_redirect = True;
        attributes.event_mask = SubstructureRedirectMask | SubstructureNotifyMask;
        c.frame = XCreateWindow(display, root, c.x, c.y, c.w, c.h, 0, CopyFromParent, InputOutput, CopyFromParent,
                                CWOverrideRedirect | CWEventMask, &attributes);
        Stack(c.frame);
        XSelectInput(display, window, PropertyChangeMask);
        // When this host ends, the server gives the window back to the root.
        XAddToSaveSet(display, window);
        XSetWindowBorderWidth(display, window, 0);
        XReparentWindow(display, window, c.frame, 0, 0);
        XMapWindow(display, window);
        // Nothing of Windows is around this one, so it need not wait for its proxy: a panel
        // that Qt takes off the screen and puts back when it is dropped would flash.
        // While Windows starts it waits all the same.
        if (agent && (c.flags & (AH_DESK_PLAIN | AH_DESK_PLACED)) == (AH_DESK_PLAIN | AH_DESK_PLACED) && !c.full) XMapWindow(display, c.frame);
        for (const unsigned locks : {0u, unsigned(LockMask), unsigned(Mod2Mask), unsigned(LockMask | Mod2Mask)})
        {
            // A press reaches Windows first, which activates the proxy and
            // closes its menus, and then the program.
            for (const unsigned button : {1u, 2u, 3u})
                for (const unsigned shift : {0u, unsigned(ShiftMask), unsigned(ControlMask), unsigned(Mod1Mask)})
                    XGrabButton(display, button, locks | shift, window, False, ButtonPressMask, GrabModeSync, GrabModeAsync, 0, 0);
            for (const KeySym key : {XK_F4, XK_space})
                for (const unsigned shift : {0u, unsigned(ShiftMask)})
                    XGrabKey(display, XKeysymToKeycode(display, key), locks | shift | Mod1Mask, c.frame, False, GrabModeAsync, GrabModeAsync);
        }
        SetProperty(window, "WM_STATE", Name("WM_STATE"), {NormalState, 0});
        loose = id;
        SendWindow(id, clients[id] = c, true);
        List();
    }
    void Forget(unsigned id, bool alive)
    {
        const auto at = clients.find(id);
        if (at == clients.end()) return;
        if (alive)
        {
            SetProperty(id, "WM_STATE", Name("WM_STATE"), {WithdrawnState, 0});
            XDeleteProperty(display, id, Name("_NET_WM_STATE"));
            XReparentWindow(display, id, root, at->second.x, at->second.y);
            XRemoveFromSaveSet(display, id);
        }
        windows.Forget(at->second.frame);
        XDestroyWindow(display, at->second.frame);
        AH_Desktop gone{}; gone.op = AH_DESK_WINDOW_GONE; gone.id = id; Send(gone);
        clients.erase(at); stale.erase(id);
        if (focused == id) focused = ~0u;
        if (loose == id) loose = 0;
        List();
    }
    // Windows' own picture of the screen is grey where a Linux window is. A screen
    // saver that plays with the picture of the desktop gets the windows too.
    void Photograph()
    {
        const Quiet quiet(display);
        const unsigned to = User::GetDC(0);
        for (const auto &[id, c] : clients)
        {
            const auto *pane = c.shown && c.proxy ? windows.Find(c.proxy) : nullptr;
            if (!pane) continue;
            const int x = c.x - area.x, y = c.y - area.y;
            const Gdi::RECT inside = LinuxWindows::Common({x, y, x + c.w, y + c.h}, {0, 0, area.w, area.h});
            if (LinuxWindows::Empty(inside)) continue;
            const int w = inside.right - inside.left, h = inside.bottom - inside.top;
            XImage *image = XGetImage(display, c.frame, c.in_x + inside.left - x, c.in_y + inside.top - y, unsigned(w), unsigned(h), AllPlanes, ZPixmap);
            if (!image) continue;
            if (image->bits_per_pixel == 32)
            {
                const unsigned from = Gdi::CreateSurfaceDC({reinterpret_cast<unsigned char *>(image->data), w, h, image->bytes_per_line, 32});
                for (const auto &each : pane->visible)
                    if (const auto r = LinuxWindows::Common(each, inside); !LinuxWindows::Empty(r))
                        Gdi::BitBlt(to, r.left, r.top, r.right - r.left, r.bottom - r.top, from, r.left - inside.left, r.top - inside.top, 0x00cc0020);
                Gdi::DeleteDC(from);
            }
            XDestroyImage(image);
        }
        User::ReleaseDC(0, to);
    }
    // SHELL32 dims the screen for "Shut Down Windows" with a window that has a
    // picture of it, grey where a Linux window is: that gets a picture too,
    // every other dot black as the rest.
    void Dim(unsigned long over)
    {
        const bool composited = XGetSelectionOwner(display, Name("_NET_WM_CM_S0"));
        const int screen = DefaultScreen(display);
        const char dots[] = {2, 1};
        const Pixmap tile = XCreateBitmapFromData(display, root, dots, 2, 2);
        for (const auto &[id, c] : clients)
        {
            static Gdi::RECT visible[4096];
            if (!c.shown || !c.proxy) continue;
            const int x = c.x - area.x, y = c.y - area.y;
            std::vector<XRectangle> cut;
            const unsigned count = std::min(User::WindowShapeRects(c.proxy, visible, 4096), 4096u);
            for (unsigned i = 0; i < count; ++i)
                if (const auto r = LinuxWindows::Common(visible[i], {x, y, x + c.w, y + c.h}); !LinuxWindows::Empty(r))
                    cut.push_back({short(r.left - x), short(r.top - y), static_cast<unsigned short>(r.right - r.left), static_cast<unsigned short>(r.bottom - r.top)});
            const Pixmap picture = XCreatePixmap(display, root, unsigned(c.w), unsigned(c.h), unsigned(DefaultDepth(display, screen)));
            XGCValues values{};
            values.foreground = BlackPixel(display, screen); values.subwindow_mode = IncludeInferiors; values.stipple = tile;
            values.ts_x_origin = x & 1; values.ts_y_origin = y & 1;
            GC gc = XCreateGC(display, root, GCForeground | GCSubwindowMode | GCStipple | GCTileStipXOrigin | GCTileStipYOrigin, &values);
            // Under a compositor the root window has no picture of the others.
            if (composited) XCopyArea(display, c.frame, picture, gc, c.in_x, c.in_y, unsigned(c.w), unsigned(c.h), 0, 0);
            else XCopyArea(display, root, picture, gc, c.x, c.y, unsigned(c.w), unsigned(c.h), 0, 0);
            XSetFillStyle(display, gc, FillStippled);
            XFillRectangle(display, picture, gc, 0, 0, unsigned(c.w), unsigned(c.h));
            const unsigned long still = XCreateSimpleWindow(display, over, x, y, unsigned(c.w), unsigned(c.h), 0, 0, 0);
            XSetWindowBackgroundPixmap(display, still, picture);
            XShapeCombineRectangles(display, still, ShapeBounding, 0, 0, cut.data(), int(cut.size()), ShapeSet, Unsorted);
            XLowerWindow(display, still);
            XMapWindow(display, still);
            XFreeGC(display, gc); XFreePixmap(display, picture);
        }
        XFreePixmap(display, tile);
    }
    // Shows the client where USER has its proxy.
    void Follow(unsigned id, Client &c, bool same_mode)
    {
        if (c.proxy && !User::IsWindow(c.proxy)) { c.proxy = 0; c.sent = c.shown = false; }
        if (agent && !c.sent) SendWindow(id, c, true);
        const unsigned style = c.proxy ? User::Style(c.proxy) : 0;
        const bool minimized = style & 0x20000000u;
        const bool full = c.full && c.proxy && front == c.proxy && !switching && same_mode && !minimized;
        bool show = agent ? c.proxy && same_mode && !minimized && User::IsVisible(c.proxy) : true;
        int x = c.x, y = c.y, w = c.w, h = c.h, in_x = 0, in_y = 0;
        std::vector<unsigned long> extents(4);
        if (full) x = area.x, y = area.y, w = area.w, h = area.h;
        else if (show && c.proxy)
        {
            Gdi::RECT client{}, outer{};
            show = User::ClientScreenRect(c.proxy, &client) && User::GetWindowRect(c.proxy, &outer) &&
                   client.right > client.left && client.bottom > client.top;
            if (show)
            {
                x = area.x + client.left; y = area.y + client.top;
                w = client.right - client.left; h = client.bottom - client.top;
                in_x = client.left - outer.left; in_y = client.top - outer.top;
                extents = {static_cast<unsigned long>(in_x), static_cast<unsigned long>(outer.right - client.right),
                           static_cast<unsigned long>(in_y), static_cast<unsigned long>(outer.bottom - client.bottom)};
            }
        }
        if (show)
        {
            const bool first = !c.shown;
            if (first || w != c.w || h != c.h || x != c.x || y != c.y || in_x != c.in_x || in_y != c.in_y)
            {
                if (first || w != c.w || h != c.h || in_x != c.in_x || in_y != c.in_y) XMoveResizeWindow(display, id, in_x, in_y, unsigned(w), unsigned(h));
                c.x = x; c.y = y; c.w = w; c.h = h; c.in_x = in_x; c.in_y = in_y;
                // With a proxy the frame is where that is (LinuxWindows::Screen).
                if (!c.proxy || (full && c.whole)) XMoveResizeWindow(display, c.frame, x, y, unsigned(w), unsigned(h));
                SetProperty(id, "_NET_FRAME_EXTENTS", XA_CARDINAL, extents);
                Placed(id, x, y, w, h);
            }
            if (first && !c.proxy) XMapWindow(display, c.frame);
        }
        else if (c.shown)
        {
            if (!c.proxy) XUnmapWindow(display, c.frame);
            if (focused == id) focused = ~0u; // X takes the keyboard away from it
        }
        if (full != c.whole)
        {
            c.whole = full;
            if (full)
            {
                XShapeCombineMask(display, c.frame, ShapeBounding, 0, 0, 0, ShapeSet);
                XMoveResizeWindow(display, c.frame, x, y, unsigned(w), unsigned(h));
                XMapRaised(display, c.frame);
            }
            windows.Again();
        }
        c.shown = show;
        std::vector<unsigned long> state = c.other;
        if (c.full) state.push_back(Name("_NET_WM_STATE_FULLSCREEN"));
        if (minimized) state.push_back(Name("_NET_WM_STATE_HIDDEN"));
        if (style & 0x01000000u) for (const char *name : {"_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ"}) state.push_back(Name(name));
        if (c.proxy && User::ExtendedStyle(c.proxy) & 8u) state.push_back(Name("_NET_WM_STATE_ABOVE"));
        if (c.proxy && front == c.proxy) state.push_back(Name("_NET_WM_STATE_FOCUSED"));
        if (state != c.state)
        {
            SetProperty(id, "_NET_WM_STATE", XA_ATOM, state);
            SetProperty(id, "WM_STATE", Name("WM_STATE"), {static_cast<unsigned long>(minimized ? IconicState : NormalState), 0});
            c.state = std::move(state);
        }
    }
    unsigned long told_active = ~0ul;
    void Layout()
    {
        int width = 0, height = 0, depth = 0;
        User::ScreenMode(width, height, depth);
        const bool other = std::exchange(front, User::GetForegroundWindow()) != front;
        // A game that changed the resolution has the screen for itself, and the
        // machine menu makes the picture smaller.
        int shown_w = 0, shown_h = 0;
        SDL_GetWindowSize(canvas, &shown_w, &shown_h);
        const bool same = width == area.w && height == area.h && shown_w == area.w && shown_h == area.h;
        // A Linux program that chose the mode of the monitor keeps the screen (OwnMode).
        for (auto &[id, c] : clients) Follow(id, c, same || (c.proxy && c.proxy == front));
        const bool look = SDL_GetTicks() - told >= 250;
        if (look || other || !listed || windows.changed)
        {
            if (look) told = SDL_GetTicks();
            listed = true; windows.changed = false;
            std::vector<std::pair<unsigned long, unsigned>> linux_clients;
            for (const auto &[id, c] : clients) linux_clients.push_back({id, c.proxy});
            windows.Describe(front, look, linux_clients);
        }
        // The keyboard is the client's while its proxy is in front, but the
        // menus, moves and sizes of Windows read it themselves.
        const auto alone = clients.find(loose);
        unsigned want = !agent && alone != clients.end() && alone->second.shown ? loose : 0;
        if (front && !User::PopupActive() && !User::BarModeActive() && !User::ThreadCapture(User::ForegroundQueue()))
            for (const auto &[id, c] : clients) if (c.proxy == front && c.shown) want = id;
        // A window of Windows has it itself; its keys go on to the canvas.
        const auto *pane = windows.Active() ? windows.Find(front) : nullptr;
        unsigned long active = pane && pane->managed ? pane->window : want;
        for (const auto &[id, c] : clients) if (front && c.proxy == front) active = id;
        if (active != told_active) SetProperty(root, "_NET_ACTIVE_WINDOW", XA_WINDOW, {told_active = active});
        if (!want && pane && pane->managed && pane->shown) want = unsigned(pane->window);
        if (want == focused) return;
        // Not while a button is held: the window that has the press would lose
        // the rest of the drag.
        Window at = 0, over = 0; int x = 0, y = 0; unsigned mask = 0;
        if (XQueryPointer(display, root, &at, &over, &x, &y, &x, &y, &mask) && (mask & (Button1Mask | Button2Mask | Button3Mask))) return;
        // X gives the keyboard to no window that is not on the screen yet.
        if (XWindowAttributes on{}; want && (!XGetWindowAttributes(display, want, &on) || on.map_state != IsViewable)) return;
        // SDL lets the keys go that are down when the canvas loses the keyboard;
        // here a window of Windows loses it, perhaps by closing.
        if (clients.count(want) && !clients.count(focused)) SDL_ResetKeyboard();
        focused = want;
        XWMHints *hints = want ? XGetWMHints(display, want) : nullptr;
        if (!want) XSetInputFocus(display, canvas_id, RevertToParent, CurrentTime);
        else if (!hints || !(hints->flags & InputHint) || hints->input) XSetInputFocus(display, want, RevertToParent, CurrentTime);
        if (hints) XFree(hints);
        if (want && Holds(want, "WM_PROTOCOLS", {"WM_TAKE_FOCUS"})) Tell(want, "WM_TAKE_FOCUS");
    }
    static constexpr Uint32 FromWindow = 98; // a click that Mouse() made
    unsigned held = 0, missed = 0;           // buttons pressed on the canvas; looks without them
    // What the mouse does over a window of Windows: the canvas does not see it.
    void Over(const XEvent &event)
    {
        const int x = event.xbutton.x_root, y = event.xbutton.y_root; // of a movement too
        if (event.type == MotionNotify) { Mouse(SDL_MOUSEMOTION, pointer_x = x, pointer_y = y); return; }
        const bool down = event.type == ButtonPress;
        const unsigned button = event.xbutton.button;
        if (button >= 4 && button <= 7)
        {
            if (!down) return;
            SDL_Event wheel{};
            wheel.type = SDL_MOUSEWHEEL; wheel.wheel.windowID = SDL_GetWindowID(canvas);
            (button < 6 ? wheel.wheel.y : wheel.wheel.x) = button == 4 || button == 7 ? 1 : -1;
            wheel.wheel.preciseX = float(wheel.wheel.x); wheel.wheel.preciseY = float(wheel.wheel.y);
            SDL_PushEvent(&wheel);
            return;
        }
        Mouse(down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP, x, y, button > 7 ? button - 4 : button);
        if (button > 3) return;
        // Look() makes up for a release that went elsewhere: the window went with the press.
        held = down ? held | SDL_BUTTON(button) : held & ~SDL_BUTTON(button);
        missed = 0;
        if (!held) { XUngrabPointer(sdl_display, CurrentTime); XFlush(sdl_display); }
    }
    void Typed(XKeyEvent event)
    {
        const int locks = (event.state & Mod2Mask ? KMOD_NUM : 0) | (event.state & LockMask ? KMOD_CAPS : 0);
        SDL_SetModState(SDL_Keymod((SDL_GetModState() & ~(KMOD_NUM | KMOD_CAPS)) | locks));
        event.window = canvas_id;
        XSendEvent(display, canvas_id, False, KeyPressMask, reinterpret_cast<XEvent *>(&event));
        XFlush(display);
    }
    void Mouse(unsigned type, int x, int y, unsigned button = 0)
    {
        SDL_Event event{};
        event.type = type;
        if (type == SDL_MOUSEMOTION)
        {
            event.motion.which = FromWindow;
            event.motion.windowID = SDL_GetWindowID(canvas);
            event.motion.x = x - area.x; event.motion.y = y - area.y;
            if (at_x >= 0) event.motion.xrel = event.motion.x - at_x, event.motion.yrel = event.motion.y - at_y;
            at_x = event.motion.x; at_y = event.motion.y;
        }
        else
        {
            event.button.which = FromWindow;
            event.button.windowID = SDL_GetWindowID(canvas); event.button.button = Uint8(button);
            event.button.state = type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED;
            event.button.x = x - area.x; event.button.y = y - area.y;
        }
        SDL_PushEvent(&event);
    }
public:
    // Where the mouse was last, on the canvas: SetCursorPos moves it too.
    static inline int at_x = -1, at_y = -1;
    // SDL ungrabs the pointer when it enters the canvas or gets the keyboard,
    // also when a button is down by then: the rest of the drag would go to the
    // window the pointer is over. So the canvas holds it until the release,
    // and Look() makes up for one that was lost before that.
    void Hold(const SDL_MouseButtonEvent &button)
    {
        if (button.which == FromWindow || button.button > SDL_BUTTON_RIGHT) return;
        const unsigned bit = SDL_BUTTON(button.button);
        held = button.state == SDL_PRESSED ? held | bit : held & ~bit;
        missed = 0;
        if (held) Grasp();
        else { XUngrabPointer(sdl_display, CurrentTime); XFlush(sdl_display); }
    }
private:
    void Grasp()
    {
        XGrabPointer(sdl_display, canvas_id, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync, 0, 0, CurrentTime);
        XFlush(sdl_display);
    }
    // Windows knows nothing of what happens over a Linux window. It has to know
    // that the pointer left its own, and that somebody is at the computer.
    void Look(X86::Application &app)
    {
        if (SDL_GetTicks() - looked < 50) return;
        looked = SDL_GetTicks();
        // Windows disables the owner of a dialog; the program itself would still hear the mouse.
        for (auto &[id, c] : clients)
        {
            const bool waits = c.proxy && User::IsWindow(c.proxy) && !User::IsEnabled(c.proxy);
            if (waits == bool(c.shield)) continue;
            if (!waits) { XDestroyWindow(display, c.shield); c.shield = 0; continue; }
            XSetWindowAttributes attributes{}; attributes.event_mask = ButtonPressMask;
            c.shield = XCreateWindow(display, c.frame, 0, 0, 32767, 32767, 0, 0, InputOnly, CopyFromParent, CWEventMask, &attributes);
            XMapRaised(display, c.shield);
        }
        Window at = 0, over = 0; int x = 0, y = 0, wx = 0, wy = 0; unsigned mask = 0;
        XQueryPointer(display, root, &at, &over, &x, &y, &wx, &wy, &mask);
        if (over && over != shell && !dragging && !(mask & (Button1Mask | Button2Mask | Button3Mask)) && (x != pointer_x || y != pointer_y))
            Mouse(SDL_MOUSEMOTION, pointer_x = x, pointer_y = y);
        if (held)
        {
            unsigned lost = 0;
            for (const auto &[button, bit] : {std::pair{1u, Button1Mask}, {2u, Button2Mask}, {3u, Button3Mask}})
                if (held & SDL_BUTTON(button) && !(mask & bit)) lost |= SDL_BUTTON(button);
            if (!lost) { missed = 0; Grasp(); }
            else if (++missed > 2) // the release is not just on its way
            {
                Mouse(SDL_MOUSEMOTION, x, y);
                for (unsigned button = 1; button <= 3; ++button) if (lost & SDL_BUTTON(button)) Mouse(SDL_MOUSEBUTTONUP, x, y, button);
                held &= ~lost; missed = 0;
                if (!held) { XUngrabPointer(sdl_display, CurrentTime); XFlush(sdl_display); }
            }
        }
        // GTK takes the keyboard for the window of Windows when that appears,
        // and X gives it to nobody when its owner goes. What a program does
        // with it among its own windows is its affair.
        Window holder = 0; int revert = 0;
        XGetInputFocus(display, &holder, &revert);
        const auto same = [&](unsigned long window) { return holder >> 20 == window >> 20; }; // of one connection
        const bool linux_has = clients.count(unsigned(holder));
        if (holder <= PointerRoot || (focused ? same(shell) || same(canvas_id) || (linux_has ? bool(windows.Of(focused)) : windows.Of(unsigned(holder)) && clients.count(focused)) : linux_has)) focused = ~0u;
        char down[32];
        XQueryKeymap(display, down);
        if (memcmp(down, keys, sizeof keys)) { memcpy(keys, down, sizeof keys); app.NoteHardwareInput(); }
    }
    // Somebody asks for a place or a size, with the CW flags of Xlib.
    void Wanted(unsigned long window, unsigned mask, int x, int y, int w, int h)
    {
        const auto at = clients.find(unsigned(window));
        if (at == clients.end())
        {
            const auto *pane = windows.Of(window);
            if (!pane || !pane->managed || User::Style(pane->hwnd) & 0x21000000u || !(mask & 15)) return;
            const auto &r = pane->place;
            X86::Application::RequestWindowPlace(pane->hwnd, 0, mask & CWX ? x - area.x : r.left, mask & CWY ? y - area.y : r.top,
                mask & CWWidth ? w : r.right - r.left, mask & CWHeight ? h : r.bottom - r.top, 4 | (mask & (CWX | CWY) ? 0 : 2) | (mask & (CWWidth | CWHeight) ? 0 : 1));
            return;
        }
        Client c = at->second;
        if (mask & CWWidth) c.w = w;
        if (mask & CWHeight) c.h = h;
        unsigned flags = 0;
        if ((c.w != at->second.w || c.h != at->second.h) && c.w > 0 && c.h > 0) flags |= AH_DESK_SIZED;
        if (mask & (CWX | CWY))
        {
            if (mask & CWX) c.x = x;
            if (mask & CWY) c.y = y;
            flags |= AH_DESK_MOVED;
        }
        // The answer comes with the size Windows gives the proxy, or at
        // once when nothing changes. A maximized window keeps its size.
        if (c.proxy && flags && !(User::Style(c.proxy) & 0x21000000u) && !c.full) SendWindow(at->first, c, false, flags);
        else if (!c.proxy) { at->second.w = c.w; at->second.h = c.h; if (!agent) at->second.shown = false; else SendWindow(at->first, c, false, flags); }
        Placed(window, at->second.x, at->second.y, at->second.w, at->second.h);
    }
    // --- Files dragged onto a window of Windows: XDND ---------------------------
    unsigned long drag_source = 0, drag_over = 0;
    bool drag_files = false;
    void Answer(const char *type, long yes)
    {
        XEvent event{};
        event.xclient.type = ClientMessage; event.xclient.window = drag_source; event.xclient.message_type = Name(type); event.xclient.format = 32;
        event.xclient.data.l[0] = long(drag_over); event.xclient.data.l[1] = yes;
        event.xclient.data.l[!strcmp(type, "XdndFinished") ? 2 : 4] = yes ? long(Name("XdndActionCopy")) : 0;
        XSendEvent(display, drag_source, False, NoEventMask, &event);
        XFlush(display);
    }
    void Dragged(const XClientMessageEvent &event)
    {
        const long *data = event.data.l;
        drag_source = static_cast<unsigned long>(data[0]); drag_over = event.window;
        if (event.message_type == Name("XdndEnter"))
        {
            std::vector<unsigned long> types{static_cast<unsigned long>(data[2]), static_cast<unsigned long>(data[3]), static_cast<unsigned long>(data[4])};
            if (data[1] & 1) types = Property(drag_source, "XdndTypeList");
            drag_files = std::find(types.begin(), types.end(), Name("text/uri-list")) != types.end();
        }
        else if (event.message_type == Name("XdndPosition")) Answer("XdndStatus", drag_files ? 3 : 0);
        else if (drag_files) XConvertSelection(display, Name("XdndSelection"), Name("text/uri-list"), Name("YESTERDESK_DROP"), drag_over, Time(data[2]));
        else Answer("XdndFinished", 0);
    }
    void Fell()
    {
        // shortcut: a list over 4 MB comes in parts (INCR), which nobody reads here; do when somebody drags 40000 files.
        Atom type = 0; int format = 0; unsigned long count = 0, left = 0; unsigned char *data = nullptr;
        std::vector<std::string> files;
        XGetWindowProperty(display, drag_over, Name("YESTERDESK_DROP"), 0, 1 << 20, True, AnyPropertyType, &type, &format, &count, &left, &data);
        if (data && format == 8)
        {
            gchar **uris = g_uri_list_extract_uris(reinterpret_cast<const char *>(data));
            for (gchar **uri = uris; *uri; ++uri)
                if (gchar *file = g_filename_from_uri(*uri, nullptr, nullptr)) { files.push_back(file); g_free(file); }
            g_strfreev(uris);
        }
        if (data) XFree(data);
        Answer("XdndFinished", !files.empty());
        if (!files.empty() && dropped) dropped(files);
    }
    void Asked(const XClientMessageEvent &event)
    {
        const auto at = clients.find(unsigned(event.window));
        const auto *pane = windows.Of(event.window);
        const Atom type = event.message_type; const long *data = event.data.l;
        const unsigned proxy = at != clients.end() ? at->second.proxy : pane && !pane->foreign ? pane->hwnd : 0;
        if (type == Name("_NET_WM_STATE"))
        {
            const auto about = [&](const char *name) { const Atom atom = Name(name); return Atom(data[1]) == atom || Atom(data[2]) == atom; };
            const auto wanted = [&](bool now) { return data[0] == 2 ? !now : data[0] == 1; };
            const Atom full = Name("_NET_WM_STATE_FULLSCREEN");
            if (Atom(data[1]) == full || Atom(data[2]) == full)
            {
                if (event.window == shell) SetProperty(shell, "_NET_WM_STATE", XA_ATOM, data[0] ? std::vector<unsigned long>{full} : std::vector<unsigned long>{});
                else if (at != clients.end())
                {
                    at->second.full = data[0] == 2 ? !at->second.full : data[0] == 1;
                    if (!at->second.full) Stack(at->second.frame);
                }
            }
            if (!proxy) return;
            if (const bool now = User::Style(proxy) & 0x01000000u; about("_NET_WM_STATE_MAXIMIZED_VERT") && wanted(now) != now)
                Command(proxy, now ? 0xf120 : 0xf030);
            if (const bool now = User::ExtendedStyle(proxy) & 8u; about("_NET_WM_STATE_ABOVE") && wanted(now) != now)
                X86::Application::RequestWindowPlace(proxy, now ? ~1u : ~0u, 0, 0, 0, 0, 3); // HWND_NOTOPMOST, HWND_TOPMOST
            return;
        }
        if (type == Name("XdndEnter") || type == Name("XdndPosition") || type == Name("XdndDrop")) { if (pane) Dragged(event); return; }
        if (type == Name("_NET_MOVERESIZE_WINDOW"))
        {
            Wanted(event.window, unsigned(data[0] >> 8 & 15), int(data[1]), int(data[2]), int(data[3]), int(data[4]));
            return;
        }
        if (at == clients.end() && !proxy) return;
        if (type == Name("_NET_ACTIVE_WINDOW"))
        {
            if (User::Style(proxy) & 0x20000000u) Command(proxy, 0xf120);
            if (proxy) X86::Application::RequestForeground(proxy);
        }
        else if (type == Name("_NET_CLOSE_WINDOW") && pane) Command(proxy, 0xf060); // SC_CLOSE
        else if (type == Name("_NET_CLOSE_WINDOW")) Close(event.window);
        else if (type == Name("WM_CHANGE_STATE") && data[0] == IconicState) Command(proxy, 0xf020);
        else if (type == Name("_NET_WM_MOVERESIZE") && proxy && data[2] >= 0 && data[2] <= 8)
        {
            // The program's own title bar or edge: Windows moves or sizes the
            // window, with the button that is held handed over to it.
            static constexpr unsigned commands[] = {0xf004, 0xf003, 0xf005, 0xf002, 0xf008, 0xf006, 0xf007, 0xf001, 0xf012};
            XUngrabPointer(display, CurrentTime);
            if (XGrabPointer(display, root, False, ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync, 0, 0, CurrentTime)) return;
            dragging = true;
            User::PostMessage(proxy, 0x403, commands[data[2]], 0);
            Mouse(SDL_MOUSEBUTTONDOWN, int(data[0]), int(data[1]), 1);
        }
    }
    void Event(XEvent &event)
    {
        if (event.type == PropertyNotify && event.xproperty.atom == Name("_XKB_RULES_NAMES")) panel.relayout = true;
        if (raw && event.type == GenericEvent && event.xcookie.extension == raw) return Heard(event);
        dragged.Event(event); // both hear of damage
        if (older.Event(event)) return;
        const auto *pane = windows.Of(event.xany.window);
        switch (event.type)
        {
        case Expose: windows.Exposed(event.xexpose); break;
        case SelectionNotify: if (event.xselection.property) Fell(); else Answer("XdndFinished", 0); break;
        case VisibilityNotify: // what opened over the robot goes under it
            if (event.xvisibility.window == LinuxRobot::window && event.xvisibility.state != VisibilityUnobscured) XRaiseWindow(display, LinuxRobot::window);
            break;
        case MapRequest: Manage(event.xmaprequest.window, false); break;
        default:
            if (bells && event.type == bells && reinterpret_cast<XkbEvent &>(event).any.xkb_type == XkbStateNotify) panel.relayout = true;
            if (panel.screens && (event.type == panel.screens + RRScreenChangeNotify || event.type == panel.screens + RRNotify)) panel.relook = true;
            // The beep of a terminal or of Qt is the default sound of Windows;
            // a program that beeps all the time gets ten a second.
            if (bells && event.type == bells && reinterpret_cast<XkbEvent &>(event).any.xkb_type == XkbBellNotify && SDL_GetTicks() - rung >= 100)
            { rung = SDL_GetTicks(); AH_Desktop beep{}; beep.op = AH_DESK_BEEP; Send(beep); }
            break;
        case UnmapNotify:
            // Reparenting reports to the root, the program's own wish to the frame.
            if (const auto at = clients.find(unsigned(event.xunmap.window)); at != clients.end() && event.xunmap.event == at->second.frame)
                Forget(at->first, true);
            break;
        case DestroyNotify:
            // Somebody destroyed a window of Windows: it closes there too.
            if (const auto *lost = windows.Of(event.xdestroywindow.window); lost && !lost->foreign)
            { Command(lost->hwnd, 0xf060); windows.Forget(event.xdestroywindow.window); break; }
            Forget(unsigned(event.xdestroywindow.window), false);
            break;
        case PropertyNotify: if (clients.count(unsigned(event.xproperty.window)) && event.xproperty.atom != Name("_NET_WM_STATE") &&
                                 event.xproperty.atom != Name("WM_STATE") && event.xproperty.atom != Name("_NET_FRAME_EXTENTS"))
                                 stale.insert(unsigned(event.xproperty.window));
                             break;
        case ConfigureRequest:
        {
            const auto &wish = event.xconfigurerequest;
            if (wish.window == shell) { Placed(shell, area.x, area.y, area.w, area.h); break; }
            const auto at = clients.find(unsigned(wish.window));
            if (const auto *pane = at == clients.end() ? windows.Of(wish.window) : nullptr)
            {
                if (!pane->managed) break;
                Wanted(wish.window, unsigned(wish.value_mask), wish.x, wish.y, wish.width, wish.height);
                if (wish.value_mask & CWStackMode && wish.detail == 0) X86::Application::RequestForeground(pane->hwnd); // Above
                else if (wish.value_mask & CWStackMode && wish.detail == 1) X86::Application::RequestWindowPlace(pane->hwnd, 1, 0, 0, 0, 0, 3); // Below
                break;
            }
            if (at == clients.end())
            {
                XWindowChanges change{wish.x, wish.y, wish.width, wish.height, wish.border_width, wish.above, wish.detail};
                XConfigureWindow(display, wish.window, unsigned(wish.value_mask), &change);
                break;
            }
            Wanted(wish.window, unsigned(wish.value_mask), wish.x, wish.y, wish.width, wish.height);
            break;
        }
        case ButtonPress:
            if (pane) { Over(event); break; }
            if (event.xbutton.button > 3) break; // the wheel, over a program that waits
            if (agent)
            {
                Mouse(SDL_MOUSEBUTTONDOWN, event.xbutton.x_root, event.xbutton.y_root, event.xbutton.button);
                Mouse(SDL_MOUSEBUTTONUP, event.xbutton.x_root, event.xbutton.y_root, event.xbutton.button);
            }
            else
                for (const auto &[id, c] : clients) if (id == event.xbutton.window) { loose = id; XRaiseWindow(display, c.frame); }
            // As in Windows, the middle button pastes nothing: the program gets the
            // press after the selected text is gone, and xterm's older buffer too.
            if (event.xbutton.button == 2) { XSetSelectionOwner(display, XA_PRIMARY, 0, CurrentTime); XDeleteProperty(display, root, XA_CUT_BUFFER0); }
            XAllowEvents(display, ReplayPointer, event.xbutton.time);
            break;
        case MotionNotify: if (pane) Over(event); else if (dragging) Mouse(SDL_MOUSEMOTION, event.xmotion.x_root, event.xmotion.y_root); break;
        case ButtonRelease:
            if (pane) { Over(event); break; }
            if (!dragging) break;
            dragging = false;
            Mouse(SDL_MOUSEBUTTONUP, event.xbutton.x_root, event.xbutton.y_root, 1);
            XUngrabPointer(display, CurrentTime);
            break;
        case ClientMessage: Asked(event.xclient); break;
        case KeyPress: case KeyRelease: if (pane && !pane->foreign) Typed(event.xkey); else Key(event.xkey); break;
        case MappingNotify: XRefreshKeyboardMapping(&event.xmapping); break;
        }
    }
    bool TakeRoot()
    {
        // The host before this one, after a restart, may not be gone from the
        // server yet.
        for (int i = 0; ; ++i)
        {
            failed = false;
            XSelectInput(display, root, SubstructureRedirectMask | SubstructureNotifyMask | PropertyChangeMask);
            XSync(display, False);
            if (!failed) break;
            if (i == 40) return false;
            g_usleep(50000);
        }
        check = XCreateSimpleWindow(display, root, -1, -1, 1, 1, 0, 0, 0);
        XSetSelectionOwner(display, Name("WM_S0"), check, CurrentTime);
        for (const unsigned long window : {root, check}) SetProperty(window, "_NET_SUPPORTING_WM_CHECK", XA_WINDOW, {check});
        XChangeProperty(display, check, Name("_NET_WM_NAME"), Name("UTF8_STRING"), 8, PropModeReplace,
                        reinterpret_cast<const unsigned char *>("YesterDesk"), 10);
        std::vector<unsigned long> supported;
        for (const char *name : {"_NET_SUPPORTING_WM_CHECK", "_NET_CLIENT_LIST", "_NET_CLIENT_LIST_STACKING", "_NET_ACTIVE_WINDOW",
                                 "_NET_CLOSE_WINDOW", "_NET_WM_NAME", "_NET_WM_ICON", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DIALOG",
                                 "_NET_WM_WINDOW_TYPE_NORMAL", "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_HIDDEN",
                                 "_NET_WM_STATE_FOCUSED", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ",
                                 "_NET_WM_STATE_ABOVE", "_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_PID", "_NET_WM_DESKTOP", "_NET_MOVERESIZE_WINDOW",
                                 "_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_WINDOW_TYPE_DOCK", "_NET_WM_WINDOW_TYPE_UTILITY", "_NET_DESKTOP_GEOMETRY", "_NET_DESKTOP_VIEWPORT",
                                 "_NET_WM_MOVERESIZE", "_NET_FRAME_EXTENTS", "_NET_WORKAREA", "_NET_NUMBER_OF_DESKTOPS", "_NET_CURRENT_DESKTOP"})
            supported.push_back(Name(name));
        SetProperty(root, "_NET_SUPPORTED", XA_ATOM, supported);
        SetProperty(root, "_NET_NUMBER_OF_DESKTOPS", XA_CARDINAL, {1});
        SetProperty(root, "_NET_CURRENT_DESKTOP", XA_CARDINAL, {0});
        return true;
    }
    void Adopt()
    {
        // Those that the Windows before took off the screen (Away).
        std::istringstream before(getenv("YESTERDESK_AWAY") ? getenv("YESTERDESK_AWAY") : "");
        const std::set<unsigned long> away{std::istream_iterator<unsigned long>(before), {}};
        unsetenv("YESTERDESK_AWAY");
        Window at = 0, parent = 0, *children = nullptr; unsigned count = 0;
        if (!XQueryTree(display, root, &at, &parent, &children, &count)) return;
        for (unsigned i = 0; i < count; ++i)
        {
            XWindowAttributes now{};
            if (children[i] != shell && XGetWindowAttributes(display, children[i], &now) && (now.map_state != IsUnmapped || away.count(children[i]))) Manage(children[i], true);
        }
        if (children) XFree(children);
        List();
    }
public:
    // The first screen. SDL keeps the size it had at the start.
    static SDL_Rect Screen()
    {
        SDL_Rect screen{};
        GdkDisplay *shown = gdk_display_get_default();
        GdkMonitor *monitor = shown ? gdk_display_get_primary_monitor(shown) : nullptr;
        if (shown && !monitor) monitor = gdk_display_get_monitor(shown, 0);
        if (!monitor) { SDL_GetDisplayBounds(0, &screen); return screen; }
        GdkRectangle at{}; gdk_monitor_get_geometry(monitor, &at);
        const int scale = gdk_monitor_get_scale_factor(monitor);
        return {at.x * scale, at.y * scale + LinuxGtk::bar_height, at.width * scale, at.height * scale - LinuxGtk::bar_height};
    }
private:
    std::vector<unsigned long> work;
    void Area(const SDL_Rect &now)
    {
        if (memcmp(&now, &area, sizeof area))
        {
            area = now;
            XMoveResizeWindow(display, shell, area.x, area.y, area.w, area.h);
            XLowerWindow(display, shell);
            if (LinuxGtk::bar_window) gtk_widget_set_size_request(LinuxGtk::menu_bar, area.w, LinuxGtk::bar_height);
            Placed(shell, area.x, area.y, area.w, area.h);
            SetProperty(root, "_NET_DESKTOP_GEOMETRY", XA_CARDINAL, {static_cast<unsigned long>(area.w), static_cast<unsigned long>(area.h)});
            SetProperty(root, "_NET_DESKTOP_VIEWPORT", XA_CARDINAL, {0, 0});
            windows.Reset();
        }
        Gdi::RECT free{};
        if (!User::WorkArea(&free)) return;
        const std::vector<unsigned long> place{static_cast<unsigned long>(area.x + free.left), static_cast<unsigned long>(area.y + free.top),
                                               static_cast<unsigned long>(free.right - free.left), static_cast<unsigned long>(free.bottom - free.top)};
        if (place != work) SetProperty(root, "_NET_WORKAREA", XA_CARDINAL, work = place);
    }
public:
    static void Press(SDL_Scancode code, unsigned mod, bool down)
    {
        SDL_Event event{};
        event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
        event.key.keysym.scancode = code; event.key.keysym.sym = SDL_GetKeyFromScancode(code); event.key.keysym.mod = Uint16(mod);
        SDL_PushEvent(&event);
    }
private:
    // A key that outlasts the Windows key or Alt goes up with it: its own release
    // comes after the grab, when SDL does not know the key as pressed.
    std::set<SDL_Scancode> chord;
    void Chord(SDL_Scancode code, unsigned mod, bool down)
    {
        if (down) chord.insert(code); else chord.erase(code);
        Press(code, mod, down);
    }
    void Unchord()
    {
        for (const SDL_Scancode code : std::exchange(chord, {})) Press(code, 0, false);
    }
    // Whether another program has the key as a global shortcut: then it cannot be had.
    bool Theirs(unsigned code, unsigned held)
    {
        XSync(display, False);
        Quiet quiet(display); failed = false;
        XGrabKey(display, int(code), held, root, False, GrabModeAsync, GrabModeAsync);
        XSync(display, False);
        if (failed) return true;
        XUngrabKey(display, int(code), held, root);
        return false;
    }
    // A chord with the Windows key that Windows has no use for goes to the program that wants it.
    SDL_Scancode super_key = SDL_SCANCODE_LGUI;
    bool Passed(const XKeyEvent &event, KeySym symbol)
    {
        const unsigned held = event.state & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
        const unsigned vk = symbol >= XK_F1 && symbol <= XK_F12 ? unsigned(0x70 + (symbol - XK_F1)) : symbol == XK_Tab ? 9u : symbol == XK_Pause || symbol == XK_Break ? 0x13u
                          : symbol < 128 ? unsigned(g_ascii_toupper(gchar(symbol))) : 0u;
        if (User::HotKeyTaken(8 | (held & ShiftMask ? 4 : 0) | (held & ControlMask ? 2 : 0) | (held & Mod1Mask ? 1 : 0), vk) || !Theirs(event.keycode, held)) return false;
        // A key in between, or Start opens when the Windows key goes up.
        Press(SDL_SCANCODE_LCTRL, KMOD_LGUI | KMOD_LCTRL, true); Press(SDL_SCANCODE_LCTRL, KMOD_LGUI, false);
        super = false; Unchord(); Press(super_key, 0, false);
        // The server gives a key to nobody else while this one has the keyboard, so it comes once more without.
        // shortcut: it is down for a moment only, not as long as it is held; XInput 2 devices if a program needs that.
        XUngrabKeyboard(display, CurrentTime);
        for (const int down : {False, True, False}) XTestFakeKeyEvent(display, event.keycode, down, CurrentTime);
        XFlush(display);
        return true;
    }
    // Print Screen: the screen, or with Alt the window in use, as a picture on
    // the clipboard. The key is heard, not taken, and left to a program that has it.
    int raw = 0;
    Uint32 printed = 0;
    void Listen()
    {
        int first = 0, error = 0, major = 2, minor = 2;
        if (!XQueryExtension(display, "XInputExtension", &raw, &first, &error) || XIQueryVersion(display, &major, &minor)) { raw = 0; return; }
        unsigned char bits[XIMaskLen(XI_RawKeyPress)] = {};
        XISetMask(bits, XI_RawKeyPress);
        XIEventMask mask{XIAllMasterDevices, sizeof bits, bits};
        XISelectEvents(display, root, &mask, 1);
    }
    void Heard(XEvent &event)
    {
        if (!XGetEventData(display, &event.xcookie)) return;
        const unsigned code = unsigned(static_cast<XIRawEvent *>(event.xcookie.data)->detail);
        XFreeEventData(display, &event.xcookie);
        if (code != XKeysymToKeycode(display, XK_Print) || (printed && SDL_GetTicks() - printed < 300)) return;
        XkbStateRec state{}; XkbGetState(display, XkbUseCoreKbd, &state);
        const unsigned held = state.mods & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
        if (Theirs(code, held)) return;
        printed = SDL_GetTicks();
        SDL_Rect part = area;
        Gdi::RECT r{};
        if (const unsigned window = held & Mod1Mask ? User::ForegroundActiveWindow() : 0; window && User::GetWindowRect(window, &r))
        {
            const SDL_Rect frame{area.x + r.left, area.y + r.top, r.right - r.left, r.bottom - r.top};
            if (!SDL_IntersectRect(&area, &frame, &part)) part = area;
        }
        GdkPixbuf *picture = gdk_pixbuf_get_from_window(gdk_get_default_root_window(), part.x, part.y, part.w, part.h);
        if (!picture) return;
        gtk_clipboard_set_image(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), picture);
        g_object_unref(picture);
    }
    // The Windows key belongs to Explorer whatever program is in front. The
    // grab lasts until it is released, so Win+E, Win+R and the rest come too.
    void Key(XKeyEvent &event)
    {
        const bool down = event.type == KeyPress;
        const KeySym symbol = XLookupKeysym(&event, 0);
        if (Media(event, symbol)) return;
        // Close Program, whatever is in front. The login screen has nothing to close.
        if ((symbol == XK_Delete || symbol == XK_KP_Delete) && (event.state & (ControlMask | Mod1Mask)) == (ControlMask | Mod1Mask))
        {
            XUngrabKeyboard(display, CurrentTime); // Ctrl and Alt go up in the window that saw them go down
            if (down && !LinuxLogon::On()) X86::Application::RequestCtrlAltDelete();
            return;
        }
        if (symbol == XK_Super_L || symbol == XK_Super_R)
        {
            super = down; super_key = symbol == XK_Super_L ? SDL_SCANCODE_LGUI : SDL_SCANCODE_RGUI;
            if (!down) Unchord();
            Press(super_key, down ? KMOD_LGUI : 0, down);
        }
        else if (super)
        {
            if (down && Passed(event, symbol)) return;
            // shortcut: letters, digits and F-keys only, extend for Win+Pause.
            SDL_Scancode code = symbol >= XK_F1 && symbol <= XK_F12 ? SDL_Scancode(SDL_SCANCODE_F1 + (symbol - XK_F1))
                                                                    : SDL_GetScancodeFromKey(SDL_Keycode(symbol & 0xff));
            if (code != SDL_SCANCODE_UNKNOWN) Chord(code, KMOD_LGUI, down);
        }
        else if (symbol == XK_Alt_L || symbol == XK_Alt_R)
        {
            if (!alt || down) return;
            alt = false;
            Unchord();
            Press(SDL_SCANCODE_LALT, 0, false);
            // SDL saw Alt go down when its window had the keyboard, but not up.
            SDL_SetModState(SDL_Keymod(SDL_GetModState() & ~KMOD_ALT));
            Switch(0, true);
            XUngrabKeyboard(display, CurrentTime);
        }
        else if (alt || (event.state & Mod1Mask))
        {
            // Alt+Tab, Alt+Space and the like over a Linux window: all keys
            // are Windows' until Alt goes up.
            if (!alt)
            {
                if (!down) return;
                alt = true;
                XGrabKeyboard(display, root, False, GrabModeAsync, GrabModeAsync, CurrentTime);
                Press(SDL_SCANCODE_LALT, KMOD_LALT, true);
            }
            const SDL_Scancode code = symbol >= XK_F1 && symbol <= XK_F12 ? SDL_Scancode(SDL_SCANCODE_F1 + (symbol - XK_F1))
                                                                          : SDL_GetScancodeFromKey(SDL_Keycode(symbol & 0xff));
            if (down && (symbol == XK_Tab || symbol == XK_ISO_Left_Tab)) Switch(event.state & ShiftMask ? -1 : 1);
            else if (down && symbol == XK_Escape) Switch(0, false);
            if (code != SDL_SCANCODE_UNKNOWN) Chord(code, KMOD_LALT | (event.state & ShiftMask ? KMOD_LSHIFT : 0), down);
        }
        else if (symbol == XK_Escape && down)
        {
            Press(SDL_SCANCODE_LCTRL, KMOD_LCTRL, true); Press(SDL_SCANCODE_ESCAPE, KMOD_LCTRL, true);
            Press(SDL_SCANCODE_ESCAPE, KMOD_LCTRL, false); Press(SDL_SCANCODE_LCTRL, 0, false);
        }
    }
    PointerBarrier walls[4]{};
    SDL_Rect confined{};
    unsigned media_key = 0; // the one that is down
    bool Media(const XKeyEvent &event, KeySym symbol)
    {
        // First, since Ctrl or Alt may have gone up before it.
        if (event.type == KeyRelease && media_key == event.keycode) { media_key = 0; return true; }
        static constexpr MediaKeys::Action prompt{XK_t, MediaKeys::Terminal};
        constexpr unsigned chord_keys = ControlMask | Mod1Mask;
        const auto *action = symbol == XK_t && (event.state & (chord_keys | ShiftMask)) == chord_keys ? &prompt : MediaKeys::Find(symbol);
        if (!action) return false;
        if (event.type == KeyRelease) return true;
        if (std::exchange(media_key, event.keycode) == event.keycode && !MediaKeys::Repeats(action->kind)) return true;
        switch (action->kind)
        {
        case MediaKeys::Louder: volume.Key(5); break;
        case MediaKeys::Quieter: volume.Key(-5); break;
        case MediaKeys::Mute: volume.Key(0); break;
        case MediaKeys::Microphone: g_spawn_command_line_async("amixer -q sset Capture toggle", nullptr); break;
        case MediaKeys::Brighter: MediaKeys::Brightness(5); break;
        case MediaKeys::Darker: MediaKeys::Brightness(-5); break;
        case MediaKeys::Web: Default("http", "C:\\Program Files\\Internet Explorer\\IEXPLORE.EXE"); break;
        case MediaKeys::Mail: Default("mailto", "C:\\Program Files\\Outlook Express\\MSIMN.EXE"); break;
        case MediaKeys::Program: X86::Application::RequestOpen(action->program); break;
        case MediaKeys::Folder:
            if (std::string guest; dialogs.guest(getenv(action->program) ? getenv(action->program) : g_get_home_dir(), guest)) X86::Application::RequestOpen(guest.c_str());
            break;
        case MediaKeys::Messenger: Messenger(); break;
        // What "Log Off" of the Start menu sends.
        case MediaKeys::LogOff: User::PostMessage(User::FindWindow("Shell_TrayWnd", nullptr), 0x111, 402, 0); break;
        case MediaKeys::Terminal:
            if (const char *terminal = getenv("YESTERDESK_TERMINAL"))
                Run(G_DESKTOP_APP_INFO(g_app_info_create_from_commandline(terminal, "Linux Prompt", G_APP_INFO_CREATE_NONE, nullptr)));
            break;
        default: MediaKeys::Player(bus, action->kind);
        }
        return true;
    }
    // The messenger of Windows if it is there, else the first of Linux.
    static void Messenger()
    {
        unsigned node = 0;
        for (const char *program : {"C:\\Program Files\\MSN Messenger\\MSNMSGR.EXE", "C:\\Program Files\\MSN Messenger\\MSMSGS.EXE", "C:\\Program Files\\Messenger\\MSMSGS.EXE"})
            if (!Files::System().Lookup(program, node)) { X86::Application::RequestOpen(program); return; }
        GList *all = g_app_info_get_all(); GDesktopAppInfo *found = nullptr;
        for (GList *at = all; at && !found; at = at->next)
        {
            const char *categories = g_desktop_app_info_get_categories(G_DESKTOP_APP_INFO(at->data));
            if (categories && strstr(categories, "InstantMessaging;") && g_app_info_should_show(G_APP_INFO(at->data))) found = G_DESKTOP_APP_INFO(g_object_ref(at->data));
        }
        g_list_free_full(all, g_object_unref);
        if (found) Run(found);
        else fprintf(stderr, "NEO98 desktop: no messenger for the Messenger key\n");
    }
    // The program of Linux for it, or that of Windows without one.
    static void Default(const char *scheme, const char *program)
    {
        GAppInfo *app = g_app_info_get_default_for_uri_scheme(scheme);
        if (app) Run(G_DESKTOP_APP_INFO(app)); else X86::Application::RequestOpen(program);
    }
    // Neo98 has no Alt+Tab of its own; LINUX.EXE shows it.
    void Switch(int step, bool go = false)
    {
        if (!step && !switching) return;
        switching = step != 0;
        AH_Desktop record{}; record.op = step ? AH_DESK_SWITCH : AH_DESK_SWITCH_END; record.x = step; record.id = go; Send(record);
    }
    void Grab()
    {
        // By key: several of a keyboard may have the same symbol.
        int first = 0, last = 0;
        XDisplayKeycodes(display, &first, &last);
        for (int code = first; code <= last; ++code)
            if (MediaKeys::Find(XkbKeycodeToKeysym(display, KeyCode(code), 0, 0))) XGrabKey(display, code, AnyModifier, root, False, GrabModeAsync, GrabModeAsync);
        for (const unsigned locks : {0u, unsigned(LockMask), unsigned(Mod2Mask), unsigned(LockMask | Mod2Mask)})
        {
            XGrabKey(display, XKeysymToKeycode(display, XK_Super_L), locks, root, False, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, XKeysymToKeycode(display, XK_Super_R), locks, root, False, GrabModeAsync, GrabModeAsync);
            for (const unsigned shift : {0u, unsigned(ShiftMask)})
                XGrabKey(display, XKeysymToKeycode(display, XK_Tab), locks | shift | Mod1Mask, root, False, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, XKeysymToKeycode(display, XK_t), locks | ControlMask | Mod1Mask, root, False, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, XKeysymToKeycode(display, XK_Escape), locks | ControlMask, root, False, GrabModeAsync, GrabModeAsync);
            for (const KeySym del : {XK_Delete, XK_KP_Delete})
                XGrabKey(display, XKeysymToKeycode(display, del), locks | ControlMask | Mod1Mask, root, False, GrabModeAsync, GrabModeAsync);
        }
    }

    // --- Tray icons: org.kde.StatusNotifierItem --------------------------------
    struct Item { Desktop *owner; unsigned id; std::string bus, path, menu; bool only_menu = false; guint watch = 0, signals = 0; };
    std::map<unsigned, std::unique_ptr<Item>> items;
    unsigned next_item = 1;
    GDBusConnection *bus = nullptr;
    guint name = 0;
    static constexpr const char *ItemInterface = "org.kde.StatusNotifierItem", *MenuInterface = "com.canonical.dbusmenu",
                                *WatcherPath = "/StatusNotifierWatcher", *WatcherInterface = "org.kde.StatusNotifierWatcher";
    // An answer may come after its item is gone: it finds the item by number.
    struct Call { Desktop *owner; unsigned item; int x = 0, y = 0; };
    void Invoke(const Item &item, const std::string &path, const char *interface, const char *method, GVariant *arguments,
                GAsyncReadyCallback done = nullptr, Call *call = nullptr)
    {
        g_dbus_connection_call(bus, item.bus.c_str(), path.c_str(), interface, method, arguments, nullptr, G_DBUS_CALL_FLAGS_NONE,
                               5000, nullptr, done, call);
    }
    static GVariant *Answer(GObject *source, GAsyncResult *result)
    { return g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, nullptr); }
    static std::string String(GVariant *dictionary, const char *key)
    {
        const char *text = nullptr;
        if (!g_variant_lookup(dictionary, key, "&s", &text)) g_variant_lookup(dictionary, key, "&o", &text);
        return text ? text : "";
    }
    static Pixbuf Picture(GVariant *properties, const char *key)
    {
        GVariant *list = g_variant_lookup_value(properties, key, G_VARIANT_TYPE("a(iiay)"));
        if (!list) return {};
        GVariantIter iter; g_variant_iter_init(&iter, list);
        int w = 0, h = 0, best = 0; GVariant *bytes = nullptr; Pixbuf image;
        while (g_variant_iter_next(&iter, "(ii@ay)", &w, &h, &bytes))
        {
            gsize size = 0; const auto *data = static_cast<const guchar *>(g_variant_get_fixed_array(bytes, &size, 1));
            if (w > 0 && h > 0 && w <= 1024 && h <= 1024 && size >= gsize(w) * h * 4 &&
                (!best || (w >= 16 && w < best) || (best < 16 && w > best)))
            {
                best = w;
                image = Own(gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, w, h));
                for (int i = 0; i < w * h; ++i)
                {
                    guchar *p = gdk_pixbuf_get_pixels(image.get()) + i / w * gdk_pixbuf_get_rowstride(image.get()) + i % w * 4;
                    p[0] = data[i * 4 + 1]; p[1] = data[i * 4 + 2]; p[2] = data[i * 4 + 3]; p[3] = data[i * 4];
                }
            }
            g_variant_unref(bytes);
        }
        g_variant_unref(list);
        return image;
    }
    std::map<unsigned, AH_Desktop> tray; // what the agent shows, for its next start
    void DropTray(unsigned id)
    {
        if (!tray.erase(id)) return;
        AH_Desktop gone{}; gone.op = AH_DESK_TRAY_GONE; gone.id = id; Send(gone);
    }
    LinuxXEmbed::Tray older; // the icons that are windows
    LinuxDragPicture::Pictures dragged;
    void ShowOlder(unsigned id, unsigned long window, GdkPixbuf *picture)
    {
        AH_Desktop record{}; record.op = AH_DESK_TRAY; record.id = id;
        Icon(record, LinuxIcons::Drawn(Own(picture), 16));
        Text(record, Title(window));
        AH_Desktop &shown = tray[id];
        if (!memcmp(&shown, &record, sizeof record)) return;
        shown = record; Send(record);
    }
    void Load(Item &item)
    {
        Invoke(item, item.path, "org.freedesktop.DBus.Properties", "GetAll", g_variant_new("(s)", ItemInterface),
               [](GObject *source, GAsyncResult *result, gpointer data) {
                   std::unique_ptr<Call> call(static_cast<Call *>(data));
                   GVariant *answer = Answer(source, result);
                   if (!answer) return;
                   GVariant *properties = g_variant_get_child_value(answer, 0);
                   call->owner->Loaded(call->item, properties);
                   g_variant_unref(properties); g_variant_unref(answer);
               }, new Call{this, item.id});
    }
    void Loaded(unsigned id, GVariant *properties)
    {
        const auto at = items.find(id);
        if (at == items.end()) return;
        Item &item = *at->second;
        item.menu = String(properties, "Menu");
        gboolean only_menu = FALSE; g_variant_lookup(properties, "ItemIsMenu", "b", &only_menu); item.only_menu = only_menu;
        const std::string status = String(properties, "Status");
        if (status == "Passive") { DropTray(id); return; }
        if (const auto theme = String(properties, "IconThemePath"); !theme.empty())
            gtk_icon_theme_append_search_path(Logos(), theme.c_str());
        Pixbuf image;
        for (const std::string kind : {"Attention", ""})
        {
            if (image || (!kind.empty() && status != "NeedsAttention")) continue;
            image = Themed(String(properties, (kind + "IconName").c_str()), 16);
            if (!image) image = LinuxIcons::Drawn(Picture(properties, (kind + "IconPixmap").c_str()), 16);
        }
        AH_Desktop record{}; record.op = AH_DESK_TRAY; record.id = id;
        Icon(record, image ? image : Fallback(16));
        std::string tip;
        if (GVariant *tool = g_variant_lookup_value(properties, "ToolTip", G_VARIANT_TYPE("(sa(iiay)ss)")))
        { const char *title = ""; g_variant_get_child(tool, 2, "&s", &title); tip = title; g_variant_unref(tool); }
        if (tip.empty()) tip = String(properties, "Title");
        if (tip.empty()) tip = String(properties, "Id");
        Text(record, tip);
        tray[id] = record;
        Send(record);
    }
    void Announce(const char *signal, const std::string &item)
    {
        g_dbus_connection_emit_signal(bus, nullptr, WatcherPath, WatcherInterface, signal,
                                      item.empty() ? nullptr : g_variant_new("(s)", item.c_str()), nullptr);
    }
    void Remove(unsigned id)
    {
        const auto at = items.find(id);
        if (at == items.end()) return;
        g_bus_unwatch_name(at->second->watch); g_dbus_connection_signal_unsubscribe(bus, at->second->signals);
        const std::string registered = at->second->bus + at->second->path;
        items.erase(at); DropTray(id);
        Announce("StatusNotifierItemUnregistered", registered);
    }
    void Register(const char *sender, const std::string &service)
    {
        // A bus name, or the path of the item on the connection that calls.
        const bool path = !service.empty() && service[0] == '/';
        auto item = std::make_unique<Item>(Item{this, next_item++, path ? sender : service, path ? service : "/StatusNotifierItem", ""});
        if (!g_dbus_is_name(item->bus.c_str())) return;
        for (const auto &[id, other] : items) if (other->bus == item->bus && other->path == item->path) { Load(*other); return; }
        Item *raw = item.get();
        raw->signals = g_dbus_connection_signal_subscribe(bus, raw->bus.c_str(), ItemInterface, nullptr, raw->path.c_str(), nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE, [](GDBusConnection *, const char *, const char *, const char *, const char *, GVariant *, gpointer data) {
                auto *item = static_cast<Item *>(data); item->owner->Load(*item); }, raw, nullptr);
        raw->watch = g_bus_watch_name_on_connection(bus, raw->bus.c_str(), G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr,
            [](GDBusConnection *, const char *, gpointer data) { auto *item = static_cast<Item *>(data); item->owner->Remove(item->id); }, raw, nullptr);
        items.emplace(raw->id, std::move(item));
        Load(*raw);
        Announce("StatusNotifierItemRegistered", raw->bus + raw->path);
    }
    void Serve(GDBusConnection *connection)
    {
        static const char xml[] = "<node><interface name='org.kde.StatusNotifierWatcher'>"
            "<method name='RegisterStatusNotifierItem'><arg type='s' direction='in'/></method>"
            "<method name='RegisterStatusNotifierHost'><arg type='s' direction='in'/></method>"
            "<property name='RegisteredStatusNotifierItems' type='as' access='read'/>"
            "<property name='IsStatusNotifierHostRegistered' type='b' access='read'/>"
            "<property name='ProtocolVersion' type='i' access='read'/>"
            "<signal name='StatusNotifierItemRegistered'><arg type='s'/></signal>"
            "<signal name='StatusNotifierItemUnregistered'><arg type='s'/></signal>"
            "<signal name='StatusNotifierHostRegistered'/></interface></node>";
        static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(xml, nullptr);
        static const GDBusInterfaceVTable table = {
            [](GDBusConnection *, const char *sender, const char *, const char *, const char *method, GVariant *arguments,
               GDBusMethodInvocation *invocation, gpointer data) {
                const char *service = ""; g_variant_get(arguments, "(&s)", &service);
                const std::string wanted = service;
                g_dbus_method_invocation_return_value(invocation, nullptr);
                if (!strcmp(method, "RegisterStatusNotifierItem")) static_cast<Desktop *>(data)->Register(sender, wanted);
            },
            [](GDBusConnection *, const char *, const char *, const char *, const char *property, GError **, gpointer data) -> GVariant * {
                if (!strcmp(property, "ProtocolVersion")) return g_variant_new_int32(0);
                if (!strcmp(property, "IsStatusNotifierHostRegistered")) return g_variant_new_boolean(TRUE);
                GVariantBuilder list; g_variant_builder_init(&list, G_VARIANT_TYPE("as"));
                for (const auto &[id, item] : static_cast<Desktop *>(data)->items) g_variant_builder_add(&list, "s", (item->bus + item->path).c_str());
                return g_variant_builder_end(&list);
            }, nullptr, {}};
        bus = connection;
        g_dbus_connection_register_object(bus, WatcherPath, node->interfaces[0], &table, this, nullptr, nullptr);
    }
    void AddMenu(GVariant *layout, unsigned parent, unsigned &left)
    {
        // (ia{sv}av): number, properties, children.
        GVariant *children = g_variant_get_child_value(layout, 2);
        GVariantIter iter; g_variant_iter_init(&iter, children);
        GVariant *boxed = nullptr;
        while (left && g_variant_iter_next(&iter, "v", &boxed))
        {
            int id = 0; g_variant_get_child(boxed, 0, "i", &id);
            GVariant *properties = g_variant_get_child_value(boxed, 1), *below = g_variant_get_child_value(boxed, 2);
            gboolean visible = TRUE, enabled = TRUE; int state = 0;
            g_variant_lookup(properties, "visible", "b", &visible);
            g_variant_lookup(properties, "enabled", "b", &enabled);
            g_variant_lookup(properties, "toggle-state", "i", &state);
            if (visible)
            {
                --left;
                AH_Desktop record{}; record.op = AH_DESK_MENU_ITEM; record.id = unsigned(id); record.parent = parent;
                const bool submenu = String(properties, "children-display") == "submenu" || g_variant_n_children(below);
                if (String(properties, "type") == "separator") record.flags |= AH_DESK_SEPARATOR;
                if (!enabled) record.flags |= AH_DESK_DISABLED;
                if (state == 1 && !String(properties, "toggle-type").empty()) record.flags |= AH_DESK_CHECKED;
                if (submenu) record.flags |= AH_DESK_SUBMENU;
                // "_" marks the mnemonic there and "&" here; doubled it is itself.
                std::string label;
                const std::string text = String(properties, "label");
                for (size_t i = 0; i < text.size(); ++i)
                    if (text[i] == '&') label += "&&";
                    else if (text[i] != '_') label += text[i];
                    else if (i + 1 < text.size() && text[i + 1] == '_') label += text[i++];
                    else label += '&';
                Text(record, label);
                Send(record);
                if (submenu) AddMenu(boxed, unsigned(id), left);
            }
            g_variant_unref(below); g_variant_unref(properties); g_variant_unref(boxed);
        }
        g_variant_unref(children);
    }
    void OpenMenu(Item &item, int x, int y)
    {
        // The program fills its menu when it hears that it is about to show.
        Invoke(item, item.menu, MenuInterface, "AboutToShow", g_variant_new("(i)", 0),
            [](GObject *source, GAsyncResult *result, gpointer data) {
                auto *call = static_cast<Call *>(data);
                if (GVariant *answer = Answer(source, result)) g_variant_unref(answer);
                const auto at = call->owner->items.find(call->item);
                if (at == call->owner->items.end()) { delete call; return; }
                GVariantBuilder names; g_variant_builder_init(&names, G_VARIANT_TYPE("as"));
                call->owner->Invoke(*at->second, at->second->menu, MenuInterface, "GetLayout", g_variant_new("(iias)", 0, -1, &names),
                    [](GObject *source, GAsyncResult *result, gpointer data) {
                        std::unique_ptr<Call> call(static_cast<Call *>(data));
                        GVariant *answer = Answer(source, result);
                        if (!answer) return;
                        if (g_variant_is_of_type(answer, G_VARIANT_TYPE("(u(ia{sv}av))")))
                        {
                            GVariant *layout = g_variant_get_child_value(answer, 1);
                            unsigned left = 250;
                            call->owner->AddMenu(layout, 0, left);
                            g_variant_unref(layout);
                            AH_Desktop show{}; show.op = AH_DESK_MENU_SHOW; show.id = call->item; show.x = call->x; show.y = call->y;
                            call->owner->Send(show);
                        }
                        g_variant_unref(answer);
                    }, call);
            }, new Call{this, item.id, x, y});
    }
    void Click(unsigned id, unsigned button, int x, int y)
    {
        { Quiet quiet(display); if (older.Click(id, button == 1 ? 1 : button == 2 ? 3 : 2)) return; }
        const auto at = items.find(id);
        if (at == items.end()) return;
        Item &item = *at->second;
        const bool menu = !item.menu.empty() && item.menu != "/";
        if (menu && (button == 2 || (button == 1 && item.only_menu))) { OpenMenu(item, x, y); return; }
        const char *method = button == 1 ? "Activate" : button == 2 ? "ContextMenu" : "SecondaryActivate";
        // libappindicator has no Activate; its icon opens the menu on either button.
        Invoke(item, item.path, ItemInterface, method, g_variant_new("(ii)", x + area.x, y + area.y),
            [](GObject *source, GAsyncResult *result, gpointer data) {
                std::unique_ptr<Call> call(static_cast<Call *>(data));
                if (GVariant *answer = Answer(source, result)) { g_variant_unref(answer); return; }
                const auto at = call->owner->items.find(call->item);
                if (at != call->owner->items.end() && at->second->menu.size() > 1) call->owner->OpenMenu(*at->second, call->x, call->y);
            }, new Call{this, button == 1 ? id : 0, x, y});
    }

    // --- The Start menu ----------------------------------------------------------
    std::string programs; // C:\WINDOWS\Start Menu\Programs in the language of this Windows
    std::deque<GAppInfo *> pending;
    std::set<std::string> links; // written or kept in this pass, in capitals
    // Where the user has the shortcuts now, by program. A program that had one
    // and has none was taken out of the menu by the user, and stays out.
    std::multimap<std::string, std::string> placed;
    std::set<std::string> in_menu;
    static constexpr const char *Listed = "Software\\YesterDesk\\Start Menu";
    GAppInfoMonitor *monitor = nullptr;
    unsigned types_due = 0;
    std::string opening;
    static constexpr const char *Agent = "C:\\WINDOWS\\LINUX.EXE", *Icons = "C:\\WINDOWS\\YDESK98", *Opener = "C:\\WINDOWS\\YDESK98\\Default Linux program.exe";
    LinuxTypes::Types types;
    bool typing = false;
    static std::string Upper(std::string text) { for (char &c : text) if (c >= 'a' && c <= 'z') c -= 32; return text; }
    // The user's folders in the Favorites menu of Explorer and of Start.
    void Places()
    {
        auto &registry = Registry::System();
        unsigned key = 0; bool created = false; const Registry::Value *value = nullptr;
        std::string favorites = "C:\\WINDOWS\\Favorites";
        if (!registry.Open(registry.roots[1], "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Shell Folders", false, key, created) &&
            !registry.Query(key, "Favorites", value) && value->data && value->size > 3)
            favorites.assign(reinterpret_cast<const char *>(value->data), strnlen(reinterpret_cast<const char *>(value->data), value->size));
        auto &files = Files::System();
        for (const char *variable : {"YESTERDESK_DOCUMENTS", "YESTERDESK_PICTURES", "YESTERDESK_MUSIC", "YESTERDESK_VIDEOS", "YESTERDESK_DOWNLOAD"})
        {
            const std::string folder = HostVolume::GuestFolder(variable);
            if (folder.size() < 4 || folder.size() > 200) continue;
            files.MakeDirectory(favorites.c_str());
            const std::string data = Shortcut(folder, "", "", "");
            files.Seed((favorites + folder.substr(folder.rfind('\\')) + ".lnk").c_str(), data.data(), data.size());
        }
    }
    // The name of a program in Windows, which is that of its shortcut and .exe.
    static std::string Title(GAppInfo *app)
    {
        std::string title = Ansi(g_app_info_get_display_name(app));
        for (char &c : title) if (strchr("\\/:*?\"<>|", c) || static_cast<unsigned char>(c) < 32) c = '-';
        if (title.size() > 80) title.resize(80);
        while (!title.empty() && (title.back() == '.' || title.back() == ' ')) title.pop_back();
        return title;
    }
    // For "Open with" a program is an .exe: a copy of the agent, which knows by
    // its own name what to start.
    // shortcut: they all have the plain icon; when they should show their own.
    void AddOpener(const std::string &path)
    {
        auto &files = Files::System();
        unsigned agent_node = 0, node = 0;
        if (files.Lookup(Agent, agent_node) || files.Materialize(agent_node)) return;
        const std::string data(reinterpret_cast<const char *>(files.Bytes(agent_node)), files.Get(agent_node)->size);
        links.insert(Upper(path));
        if (!files.Lookup(path.c_str(), node) && !files.Materialize(node) && files.Get(node)->size == data.size() && !memcmp(files.Bytes(node), data.data(), data.size())) return;
        files.Seed(path.c_str(), data.data(), data.size());
    }
    static GAppInfo *Named(const char *title)
    {
        GAppInfo *found = nullptr;
        GList *all = g_app_info_get_all();
        for (GList *at = all; at; at = at->next)
        {
            GAppInfo *app = G_APP_INFO(at->data);
            if (!found && g_app_info_should_show(app) && !strcasecmp(Title(app).c_str(), title)) found = G_APP_INFO(g_object_ref(app));
        }
        g_list_free_full(all, g_object_unref);
        return found;
    }
    static unsigned Open(const char *title, const char *guest)
    {
        if (LinuxUpdate::Site(guest)) { X86::Application::RequestOpen(guest, LinuxUpdate::Browser); return 0; }
        const std::string path = LinuxTypes::Link(guest) ? guest : *guest ? LinuxTypes::HostPath(guest) : "";
        if (*guest && path.empty()) return 2;
        GAppInfo *app = Named(title);
        if (!app && !path.empty())
        {
            // By its contents too: many names of Linux have no extension.
            GFile *file = g_file_new_for_commandline_arg(path.c_str());
            app = g_file_query_default_handler(file, nullptr, nullptr);
            // Linux would hand it back to Windows, and that here again.
            if (const char *id = app ? g_app_info_get_id(app) : nullptr; id && (!strcmp(id, LinuxTypes::Guest) || !strcmp(id, LinuxTypes::Own))) g_clear_object(&app);
            g_object_unref(file);
        }
        if (app && !G_IS_DESKTOP_APP_INFO(app)) { g_object_unref(app); app = nullptr; }
        if (const char *id = app ? g_app_info_get_id(app) : nullptr; id && !strcmp(id, LinuxTypes::Disc) && !path.empty())
        { g_object_unref(app); HostMenu::Perform("open", path.c_str()); return 0; }
        return Run(app ? G_DESKTOP_APP_INFO(app) : nullptr, path);
    }
    void Rescan()
    {
        if (programs.empty()) return;
        types.Forget(); types.Begin(); typing = true;
        while (!pending.empty()) { g_object_unref(pending.front()); pending.pop_front(); }
        links.clear();
        Files::System().MakeDirectory(Icons);
        placed.clear(); in_menu.clear();
        Find(programs.substr(0, programs.rfind('\\')));
        GList *all = g_app_info_get_all();
        for (GList *at = all; at; at = at->next)
        {
            const char *id = g_app_info_get_id(G_APP_INFO(at->data));
            if (id && g_app_info_should_show(G_APP_INFO(at->data)) && strcmp(id, "neo98.desktop")) pending.push_back(G_APP_INFO(at->data));
            else g_object_unref(at->data);
        }
        g_list_free(all);
        if (pending.empty()) Swept();
    }
    // Add/Remove Programs lists the Linux programs too.
    static constexpr const char *Removable = "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    std::set<std::string> removable;
    void AddRemovable(const std::string &id, const std::string &title)
    {
        auto &store = Registry::System();
        char name[32]; snprintf(name, sizeof name, "YesterDesk.%08X", g_str_hash(id.c_str()));
        removable.insert(name);
        unsigned key = 0; bool created = false;
        if (store.Open(store.roots[2], (std::string(Removable) + "\\" + name).c_str(), true, key, created)) return;
        const std::string shown = title + " (Linux)", command = std::string("\"") + Agent + "\" -" + Ansi(id);
        const auto has = [&](const char *value) { return LinuxControl::Text(LinuxControl::Machine, std::string(Removable) + "\\" + name, value); };
        if (has("DisplayName") == shown && has("UninstallString") == command) return;
        store.Set(key, "DisplayName", 1, shown.c_str(), unsigned(shown.size()) + 1);
        store.Set(key, "UninstallString", 1, command.c_str(), unsigned(command.size()) + 1);
    }
    void SweepRemovable()
    {
        auto &store = Registry::System();
        unsigned key = 0, child = 0; bool created = false;
        if (store.Open(store.roots[2], Removable, false, key, created)) return;
        std::vector<std::string> gone;
        for (unsigned i = 0; !store.EnumKey(key, i, child); ++i)
        {
            char path[1024];
            const char *slash = store.Path(child, path, sizeof path) ? strrchr(path, '\\') : nullptr;
            if (slash && !std::string_view(slash + 1).rfind("YesterDesk.", 0) && !removable.count(slash + 1)) gone.push_back(slash + 1);
        }
        for (const auto &name : gone) store.DeleteKey(key, name.c_str());
        removable.clear();
    }
    // The folder in Programs where Windows 98 has its own programs of that kind;
    // large programs are in Programs itself, like Internet Explorer and Word.
    // shortcut: the English names, also in another Windows; when somebody has one.
    static const char *Folder(GAppInfo *app)
    {
        static const std::pair<const char *, const char *> kinds[] = {
            {"Game", "\\Games"}, {"WebBrowser", ""}, {"Email", ""}, {"FileManager", ""}, {"Office", ""}, {"Development", ""}, {"Education", ""}, {"Science", ""},
            {"InstantMessaging", "\\Accessories\\Communications"}, {"Chat", "\\Accessories\\Communications"}, {"IRCClient", "\\Accessories\\Communications"},
            {"Telephony", "\\Accessories\\Communications"}, {"VideoConference", "\\Accessories\\Communications"}, {"Dialup", "\\Accessories\\Communications"},
            {"AudioVideo", "\\Accessories\\Entertainment"}, {"Audio", "\\Accessories\\Entertainment"}, {"Video", "\\Accessories\\Entertainment"},
            {"Network", "\\Accessories\\Internet Tools"}, {"System", "\\Accessories\\System Tools"}, {"Settings", "\\Accessories\\System Tools"},
            {"Graphics", "\\Accessories"}, {"Utility", "\\Accessories"}};
        const char *listed = g_desktop_app_info_get_categories(G_DESKTOP_APP_INFO(app));
        // Beside the MS-DOS Prompt.
        if (!listed || !strcmp(g_app_info_get_id(app), "yesterdesk-terminal.desktop")) return "";
        const std::string all = std::string(";") + listed + ";";
        for (const auto &[kind, folder] : kinds) if (all.find(std::string(";") + kind + ";") != std::string::npos) return folder;
        return "";
    }
    // A shortcut of that name in the folder of its kind, one that is free.
    std::string Placed(GAppInfo *app, const std::string &name)
    {
        auto &files = Files::System(); unsigned node = 0;
        std::string folder = programs + Folder(app);
        for (size_t at = programs.size(); at != std::string::npos;) { at = folder.find('\\', at + 1); files.MakeDirectory(folder.substr(0, at).c_str()); }
        std::string link = folder + "\\" + name + ".lnk";
        for (int n = 2; links.count(Upper(link)) || !files.Lookup(link.c_str(), node); ++n) link = folder + "\\" + name + " (" + std::to_string(n) + ").lnk";
        return link;
    }
    void AddProgram(GAppInfo *app)
    {
        auto &files = Files::System();
        const std::string id = g_app_info_get_id(app);
        const std::string title = Title(app);
        if (title.empty() || Ansi(id).size() > 200) return;
        // Among those of Windows, until the user moves it.
        unsigned node = 0;
        const std::string listed = LinuxControl::Text(LinuxControl::Machine, Listed, id.c_str());
        const bool known = !listed.empty();
        const std::string before = Upper(programs + "\\Linux\\"); // where they were once
        std::vector<std::string> wanted;
        for (auto [at, end] = placed.equal_range(Ansi(id)); at != end; ++at) if (known || Upper(at->second).compare(0, before.size(), before)) wanted.push_back(at->second);
        if (!known && wanted.empty())
        {
            const std::string link = Placed(app, title);
            if (link.size() >= 259) return;
            wanted.push_back(link);
        }
        // All were in Programs itself once: each goes to its folder one time.
        if (listed == "1" && *Folder(app))
            for (auto &link : wanted)
                if (const size_t slash = link.rfind('\\'); Upper(link.substr(0, slash)) == Upper(programs))
                    if (const std::string moved = Placed(app, link.substr(slash + 1, link.size() - slash - 5)); moved.size() < 259) link = moved;
        in_menu.insert(id);
        for (const auto &link : wanted) links.insert(Upper(link));
        if (const std::string opener = Icons + ("\\" + title) + ".exe";
            (g_app_info_supports_files(app) || g_app_info_supports_uris(app)) && !links.count(Upper(opener)))
        { AddOpener(opener); types.Program(opener, id.c_str()); }
        AddRemovable(id, title);
        const std::string icon = Icons + LinuxTypes::Types::Icon(app);
        const std::string comment = Ansi(g_app_info_get_description(app) ? g_app_info_get_description(app) : "").substr(0, 200);
        const std::string data = Shortcut(Agent, Ansi(id), icon, comment) + LinuxTypes::Types::Stamp(app);
        // shortcut: a new icon theme alone changes no icon, delete C:\WINDOWS\YDESK98 for that.
        wanted.erase(std::remove_if(wanted.begin(), wanted.end(), [&](const std::string &link) { return Content(link) == data; }), wanted.end());
        if (wanted.empty() && !files.Lookup(icon.c_str(), node)) return;
        for (auto [at, end] = placed.equal_range(Ansi(id)); at != end; ++at)
        {
            const std::string before = Content(at->second);
            if (const size_t at = before.find(Icons + std::string("\\")); at != std::string::npos)
                if (const std::string old = before.substr(at, icon.size()); old != icon && g_str_has_suffix(old.c_str(), ".ICO")) files.Remove(old.c_str(), false);
        }
        std::vector<Pixbuf> images;
        for (const int size : {16, 32, 48})
        {
            Pixbuf image;
            GIcon *named = g_app_info_get_icon(app);
            const char *const *names = named && G_IS_THEMED_ICON(named) ? g_themed_icon_get_names(G_THEMED_ICON(named)) : nullptr;
            for (; names && *names && !image; ++names) image = LinuxIcons::Real(*names, size);
            if (named && !image)
                if (GtkIconInfo *info = gtk_icon_theme_lookup_by_gicon(Logos(), named, size < 48 ? 48 : 64, GTK_ICON_LOOKUP_FORCE_SIZE))
                {
                    image = LinuxIcons::Drawn(Own(gtk_icon_info_load_icon(info, nullptr)), size); g_object_unref(info);
                    // Linux programs show the others so too, in "Open with" for one.
                    if (const char *name = G_IS_THEMED_ICON(named) ? g_themed_icon_get_names(G_THEMED_ICON(named))[0] : nullptr; image && name && !strchr(name, '/'))
                        LinuxIcons::Save(LinuxIcons::Picture::From(image.get()), name, true);
                }
            if (!image) image = Fallback(size);
            if (image) images.push_back(Scaled(image, size));
        }
        if (!images.empty()) { const auto bytes = IconFile(images); files.Seed(icon.c_str(), bytes.data(), bytes.size()); }
        for (const auto &link : wanted)
            if (const unsigned error = files.Seed(link.c_str(), data.data(), data.size()))
                fprintf(stderr, "NEO98 desktop: %s not written, error %u\n", link.c_str(), error);
    }
    static std::string Content(const std::string &path)
    {
        auto &files = Files::System(); unsigned node = 0;
        if (files.Lookup(path.c_str(), node) || files.Get(node)->attributes & 16 || files.Materialize(node)) return {};
        return {reinterpret_cast<const char *>(files.Bytes(node)), files.Get(node)->size};
    }
    void Find(const std::string &folder)
    {
        auto &files = Files::System();
        unsigned directory = 0, node = 0, cursor = 0;
        if (files.Lookup(folder.c_str(), directory)) return;
        std::vector<std::string> inside;
        char path[260];
        while (!files.EnumerateNext(directory, cursor, node)) if (files.Path(node, path)) inside.push_back(path);
        for (const auto &name : inside)
            if (!files.Lookup(name.c_str(), node) && files.Get(node)->attributes & 16) Find(name);
            else if (name.size() > 4 && Upper(name.substr(name.size() - 4)) == ".LNK")
                if (const std::string link = Content(name); link.find(Agent) != std::string::npos) placed.emplace(LinkArguments(link), name);
    }
    // After every program had its turn.
    void Swept()
    {
        const std::string menu = programs.substr(0, programs.rfind('\\')), before = programs + "\\Linux";
        auto &store = Registry::System();
        unsigned key = 0; bool created = false;
        // The folder they were in once goes, unless the user has something in it.
        if (store.Open(store.roots[2], Listed, false, key, created)) { Sweep(before, true); Files::System().Remove(before.c_str(), true); }
        Sweep(menu, false);
        if (!store.Open(store.roots[2], "Software\\YesterDesk", true, key, created)) store.DeleteKey(key, "Start Menu");
        if (!store.Open(store.roots[2], Listed, true, key, created)) for (const auto &id : in_menu) store.Set(key, id.c_str(), 1, "2", 2);
    }
    // Shortcuts of programs that are gone. Only links to the agent go: what
    // the user put into the folder stays. `empty`: folders without anything go too.
    void Sweep(const std::string &folder, bool empty)
    {
        auto &files = Files::System();
        unsigned directory = 0, node = 0, cursor = 0;
        if (files.Lookup(folder.c_str(), directory)) return;
        std::vector<std::string> folders, gone;
        while (!files.EnumerateNext(directory, cursor, node))
        {
            char path[260];
            if (!files.Path(node, path)) continue;
            const std::string name = path;
            if (files.Get(node)->attributes & 16) { folders.push_back(name); continue; }
            if (links.count(Upper(name)) || files.Materialize(node)) continue;
            const std::string data(reinterpret_cast<const char *>(files.Bytes(node)), files.Get(node)->size);
            if (data.find(Agent) != std::string::npos || data.find("C:\\WINDOWS\\MEMPHIX.EXE") != std::string::npos /* its name before */ || data.find("MemphixDesktop") != std::string::npos) gone.push_back(name);
        }
        for (const auto &name : gone) files.Remove(name.c_str(), false);
        for (const auto &name : folders) { Sweep(name, empty); if (empty) files.Remove(name.c_str(), true); } // stays unless empty
    }
    void Programs()
    {
        // A few at a time: icons are drawn from SVG, and Windows runs on.
        const unsigned begin = SDL_GetTicks();
        while (!pending.empty() && SDL_GetTicks() - begin < 8)
        {
            GAppInfo *app = pending.front(); pending.pop_front();
            AddProgram(app); g_object_unref(app);
            if (pending.empty())
            {
                Swept();
                AddOpener(Opener);
                SweepRemovable();
                Sweep(Icons, true);
                printf("NEO98 HOST desktop programs=%zu\n", links.size()); fflush(stdout);
            }
        }
        // A program was chosen or installed in Windows; a moment, for all of its changes.
        if (LinuxTypes::Types::News()) types_due = SDL_GetTicks() + 1000;
        if (types_due && pending.empty() && !typing && int(SDL_GetTicks() - types_due) >= 0) { types_due = 0; types.Begin(); typing = true; }
        // After the programs, whose icons the types show.
        while (pending.empty() && typing && SDL_GetTicks() - begin < 8)
            if (!types.Step(Icons, Opener)) { types.End(); typing = false; }
    }
    static unsigned Run(GDesktopAppInfo *app, const std::string &path = "")
    {
        if (!app) return 2;
        if (LinuxLogon::On()) { g_object_unref(app); return 5; } // nobody has logged in
        GAppLaunchContext *context = g_app_launch_context_new();
        // The program gets the environment of the session, not the one of the
        // Windows host and its tools.
        char **variables = g_get_environ();
        for (char **at = variables; *at; ++at)
            if (g_str_has_prefix(*at, "NEO98_")) g_app_launch_context_unsetenv(context, std::string(*at, strcspn(*at, "=")).c_str());
        g_strfreev(variables);
        if (const char *path = getenv("YESTERDESK_PATH")) g_app_launch_context_setenv(context, "PATH", path);
        LinuxControl::Panel::Launch(context);
        GError *error = nullptr;
        // A thread of its own: this one runs the guest and traps on RDTSC, which a
        // program started from it would inherit, and crash (tools/host_native_cpu.cpp).
        bool okay = false;
        GList *files = path.empty() ? nullptr : g_list_append(nullptr, g_file_new_for_commandline_arg(path.c_str()));
        std::thread([&] { okay = g_app_info_launch(G_APP_INFO(app), files, context, &error); }).join();
        g_list_free_full(files, g_object_unref);
        if (error) { fprintf(stderr, "NEO98 desktop: %s: %s\n", g_app_info_get_name(G_APP_INFO(app)), error->message); g_error_free(error); }
        g_object_unref(context); g_object_unref(app);
        return okay ? 0 : 31;
    }
    // The programs that start with a login, the user's entries before the system's.
    // shortcut: an adapter plugged in later needs a new login; when that is
    // missed, watch org.bluez.
    static bool Bluetooth()
    {
        std::error_code error;
        const std::filesystem::directory_iterator adapters("/sys/class/bluetooth", error);
        return !error && adapters != std::filesystem::directory_iterator();
    }
    static void Autostart()
    {
        std::vector<std::string> folders{g_get_user_config_dir()};
        for (const char *const *at = g_get_system_config_dirs(); *at; ++at) folders.push_back(*at);
        std::set<std::string> seen;
        for (const auto &folder : folders)
        {
            GDir *directory = g_dir_open((folder + "/autostart").c_str(), 0, nullptr);
            if (!directory) continue;
            while (const char *file = g_dir_read_name(directory))
            {
                if (!g_str_has_suffix(file, ".desktop") || !seen.insert(file).second) continue;
                GDesktopAppInfo *app = g_desktop_app_info_new_from_filename((folder + "/autostart/" + file).c_str());
                if (!app) continue;
                if (g_desktop_app_info_get_is_hidden(app) || !g_desktop_app_info_get_show_in(app, nullptr) ||
                    (g_desktop_app_info_has_key(app, "X-GNOME-Autostart-enabled") && !g_desktop_app_info_get_boolean(app, "X-GNOME-Autostart-enabled")))
                    g_object_unref(app);
                // Wi-Fi: with a menu the tray of Windows can show, which it does
                // not have by itself.
                else if (!strcmp(file, "nm-applet.desktop"))
                {
                    g_object_unref(app);
                    Run(G_DESKTOP_APP_INFO(g_app_info_create_from_commandline("nm-applet --indicator", "Network", G_APP_INFO_CREATE_NONE, nullptr)));
                }
                else if (!strcmp(file, "blueman.desktop") && !Bluetooth()) g_object_unref(app);
                else Run(app);
            }
            g_dir_close(directory);
        }
    }

  public:
    // The X server swaps the buttons for all windows, Windows for its own again.
    unsigned Button(unsigned button) const { return panel.Swapped() && (button == 1 || button == 3) ? 4 - button : button; }
    ~Desktop() override
    {
        if (HostDevices::desktop == this) HostDevices::desktop = nullptr;
        if (display) XCloseDisplay(display);
    }
    // The rest ends with the process: this object lives as long as it does.
    bool Start(SDL_Window *shows, GtkWidget *window)
    {
        SDL_SysWMinfo info; SDL_VERSION(&info.version);
        display = XOpenDisplay(nullptr);
        if (!display || !SDL_GetWindowWMInfo(shows, &info) || info.subsystem != SDL_SYSWM_X11) return false;
        panel.Start(display);
        int code = 0, error = 0, major = XkbMajorVersion, minor = XkbMinorVersion;
        if (XkbQueryExtension(display, &code, &bells, &error, &major, &minor))
        {
            XkbSelectEvents(display, XkbUseCoreKbd, XkbBellNotifyMask, XkbBellNotifyMask);
            XkbSelectEventDetails(display, XkbUseCoreKbd, XkbStateNotify, XkbGroupStateMask, XkbGroupStateMask);
            XkbChangeEnabledControls(display, XkbUseCoreKbd, XkbAudibleBellMask, 0);
        }
        else bells = 0;
        canvas = shows; canvas_id = info.info.x11.window; sdl_display = info.info.x11.display;
        root = DefaultRootWindow(display); shell = gdk_x11_window_get_xid(gtk_widget_get_window(window));
        Quiet quiet(display);
        if (!TakeRoot()) return false;
        // A held key repeats without going up, as the keys of a window of
        // Windows go on to SDL one at a time.
        XkbSetDetectableAutoRepeat(display, True, nullptr);
        windows.Frame = [this](unsigned proxy) { for (const auto &[id, c] : clients) if (c.proxy == proxy) return c.frame; return 0ul; };
        windows.Whole = [this](unsigned proxy) { for (const auto &[id, c] : clients) if (c.proxy == proxy) return c.whole; return false; };
        windows.Utf8 = [](const std::string &text) {
            gchar *made = g_convert_with_fallback(text.c_str(), -1, "UTF-8", "WINDOWS-1252", "_", nullptr, nullptr, nullptr);
            const std::string out = made ? made : text; g_free(made); return out;
        };
        windows.Before = [this](const std::string &name, unsigned long window) { if (name == "FakeDesktopWClass") Dim(window); };
        static Desktop *self; self = this;
        User::SetHostScreenCovered([] { self->Photograph(); });
        windows.Start(display, shell, canvas_id);
        if (LinuxGtk::bar_window) windows.above = gdk_x11_window_get_xid(gtk_widget_get_window(LinuxGtk::bar_window));
        Area(Screen());
        Adopt();
        older.next = [this] { return next_item++; };
        older.show = [this](unsigned id, Window window, GdkPixbuf *picture) { ShowOlder(id, window, picture); };
        older.hide = [this](unsigned id) { DropTray(id); };
        older.Start(display);
        dragged.Start(display);
        Grab(); Listen();
        HostDevices::desktop = this;
        LinuxCounters::Publish(Registry::System());
        // The id of a .desktop file with or without the ending, or a command.
        LinuxAutomation::run = [](const std::string &command) {
            GDesktopAppInfo *app = g_desktop_app_info_new(command.c_str());
            if (!app) app = g_desktop_app_info_new((command + ".desktop").c_str());
            if (!app) app = G_DESKTOP_APP_INFO(g_app_info_create_from_commandline(command.c_str(), nullptr, G_APP_INFO_CREATE_NONE, nullptr));
            return !Run(app);
        };
        LinuxAutomation::ask = [this](const AH_Desktop &record) { Send(record); return agent != 0; };
        LinuxAutomation::idle = [this] {
            static XScreenSaverInfo *info = XScreenSaverAllocInfo();
            return info && XScreenSaverQueryInfo(display, DefaultRootWindow(display), info) ? unsigned(info->idle) : 0u;
        };
        LinuxAutomation::on_screen = [this](int &x, int &y) { x += area.x; y += area.y; };
        LinuxRobot::display = display;
        LinuxRobot::moved = [] { LinuxAutomation::typed = g_get_monotonic_time(); }; // the user did not
        LinuxRobot::sound = [this] { AH_Desktop beep{}; beep.op = AH_DESK_BEEP; beep.id = 1; Send(beep); };
        LinuxAutomation::Serve();
        name = g_bus_own_name(G_BUS_TYPE_SESSION, WatcherInterface, G_BUS_NAME_OWNER_FLAGS_NONE,
            [](GDBusConnection *connection, const char *, gpointer data) { static_cast<Desktop *>(data)->Serve(connection); },
            [](GDBusConnection *, const char *, gpointer data) {
                static_cast<Desktop *>(data)->Announce("StatusNotifierHostRegistered", ""); },
            [](GDBusConnection *, const char *, gpointer) { fprintf(stderr, "NEO98 desktop: another tray has the icons of Linux programs\n"); },
            this, nullptr);
        dialogs.start = [this](unsigned id) {
            if (!agent) return false;
            AH_Desktop record{}; record.op = AH_DESK_FILE_DIALOG; record.id = id; Send(record);
            return true;
        };
        LinuxWindow::windows.start = [this](unsigned id) {
            if (!agent) return false;
            AH_Desktop record{}; record.op = AH_DESK_GUI_START; record.id = id; Send(record);
            return true;
        };
        LinuxWindow::windows.owner = dialogs.owner = [this](unsigned id) { const auto at = clients.find(id); return at == clients.end() ? 0 : at->second.proxy; };
        dialogs.ansi = Ansi;
        casts.windows = [this] { return windows.Open(); };
        casts.pick = [](const std::vector<std::string> &names, std::function<void(int)> picked) {
            std::string what = "window 'Share Screen' width=330\ntext '&Choose what to share:'\nlist name=what value=0 lines=10\n", error;
            for (const auto &name : names) what += "item " + LinuxWindow::Quoted(LinuxWindow::FromWindows(name.c_str(), name.size())) + "\n";
            auto chosen = std::make_shared<int>(0);
            if (!LinuxWindow::windows.Open(what + "row\nbutton &Share name=share default\nbutton Cancel name=no cancel\nend\n",
                [chosen, picked](const std::string &name, const std::string &value, bool closed) {
                    if (closed) picked(name == "share" ? *chosen : -1);
                    else if (name == "what") *chosen = atoi(value.c_str());
                }, error)) picked(-1);
        };
        dialogs.served = [this](GDBusConnection *bus) { casts.Serve(bus); LinuxWindow::windows.Serve(bus); };
        dialogs.named = LinuxCast::Casts::Renew;
        dialogs.Serve();
        LinuxTypes::Types::Watch();
        LinuxUpdate::Register();
        monitor = g_app_info_monitor_get();
        g_signal_connect_swapped(monitor, "changed", G_CALLBACK(+[](Desktop *self) { self->Rescan(); }), this);
        return true;
    }
    LinuxDialog::Dialogs &dialogs = LinuxDialog::dialogs;
    LinuxCast::Casts casts;
    std::function<void(const std::vector<std::string> &)> dropped; // files onto a window of Windows
    // The picture of Windows, in its windows; false when the canvas has to show it.
    bool Show(const void *pixels, const Gdi::RECT &touched)
    {
        Quiet quiet(display);
        return windows.Show(static_cast<const uint32_t *>(pixels), area, touched);
    }
    // Whether a Linux program in front has the whole screen, in a mode of its
    // own if it wants: Windows then keeps its resolution behind it, as behind a game.
    bool OwnMode() const
    {
        for (const auto &[id, c] : clients) if (c.full && c.proxy && c.proxy == front && !switching) return true;
        return false;
    }
    void OnCanvas() { Quiet quiet(display); windows.Leave(); XFlush(display); }
    bool Moved() { return windows.Due(); }
    void Point(bool shown, int w, int h, int hot_x, int hot_y, const unsigned *argb) { Quiet quiet(display); windows.Point(shown, w, h, hot_x, hot_y, argb); }
    // Whether a window of Windows has the keyboard.
    bool HasFocus() { return windows.Of(focused); }
    // SDL's first movement on the canvas, to where a window had the pointer already.
    bool Rested(const SDL_MouseMotionEvent &motion)
    {
        if (motion.which == FromWindow) return false;
        int x = 0, y = 0;
        SDL_GetMouseState(&x, &y); // in the window: the event is in the picture, whose size may have changed under it
        return std::exchange(at_x, -1) == x && at_y == y;
    }
    // The monitor is in the mode of a program, which is no setting of anybody.
    void Borrowed(bool now) { panel.borrowed = now; }
    // The child of the root window that holds `window`.
    Window Top(Window window)
    {
        Window above = 0, parent = window, *children = nullptr; unsigned count = 0;
        while (parent && parent != root)
        {
            window = parent;
            if (!XQueryTree(display, window, &above, &parent, &children, &count)) return 0;
            if (children) XFree(children);
        }
        return window;
    }
    // Sleeps until X has something to say, `most` milliseconds at the longest.
    void Rest(int most)
    {
        pollfd ears[3]; unsigned count = 0;
        for (Display *each : {display, sdl_display, gdk_x11_display_get_xdisplay(gdk_display_get_default())})
        {
            // What somebody left in a queue does not make the loop spin.
            if (XPending(each)) { SDL_Delay(1); return; }
            ears[count++] = {ConnectionNumber(each), POLLIN, 0};
        }
        poll(ears, count, most);
    }
    Uint32 paced = 0;
    // ClipCursor for the pointer of X: a window that is dragged stops it at the
    // taskbar. The server holds it, so it neither shakes nor waits for Windows.
    // shortcut: only a real mouse; add a warp if a tablet or Xephyr needs it.
    void Confine(const SDL_Rect &area)
    {
        if (SDL_RectEquals(&area, &confined)) return;
        confined = area;
        for (auto &wall : walls) if (wall) XFixesDestroyPointerBarrier(display, std::exchange(wall, 0));
        if (area.w > 0 && area.h > 0)
        {
            const int right = area.x + area.w, bottom = area.y + area.h;
            Window at = 0, over = 0; int x = 0, y = 0; unsigned mask = 0;
            if (XQueryPointer(display, root, &at, &over, &x, &y, &x, &y, &mask))
            {
                const int cx = std::clamp(x, area.x, right - 1), cy = std::clamp(y, area.y, bottom - 1);
                if (cx != x || cy != y) XWarpPointer(display, 0, root, 0, 0, 0, 0, cx, cy);
            }
            walls[0] = XFixesCreatePointerBarrier(display, root, area.x, area.y, area.x, bottom, 0, 0, nullptr);
            walls[1] = XFixesCreatePointerBarrier(display, root, right, area.y, right, bottom, 0, 0, nullptr);
            walls[2] = XFixesCreatePointerBarrier(display, root, area.x, area.y, right, area.y, 0, 0, nullptr);
            walls[3] = XFixesCreatePointerBarrier(display, root, area.x, bottom, right, bottom, 0, 0, nullptr);
        }
        XFlush(display);
    }
    void Pump(X86::Application &app)
    {
        if (agent && !User::IsWindow(agent))
        {
            agent = 0; queue.clear(); volume.Forget(); dialogs.EndAll(); LinuxWindow::windows.EndAll(); LinuxAutomation::RowsEnd(false); LinuxAutomation::Permitted("error: Windows is starting again");
            for (auto &[id, c] : clients) c.proxy = 0, c.sent = c.shown = false;
        }
        Quiet quiet(display);
        bool news = false;
        while (XPending(display))
        {
            XEvent event; XNextEvent(display, &event);
            Event(event); news = true;
        }
        // The loop of the host turns far more often than the screen shows.
        if (!news && SDL_GetTicks() - paced < 4) return;
        paced = SDL_GetTicks();
        for (const unsigned id : std::exchange(stale, {}))
        {
            Client &c = clients[id]; const Client before = c;
            Read(id, c);
            c.flags = (c.flags & ~unsigned(AH_DESK_PLACED)) | (before.flags & AH_DESK_PLACED);
            const bool icon = memcmp(&c.icon, &before.icon, sizeof c.icon);
            if (icon || (c.flags ^ before.flags) & AH_DESK_PLAIN || c.title != before.title || memcmp(c.limits, before.limits, sizeof c.limits)) SendWindow(id, c, icon);
        }
        older.Pump();
        Area(Screen());
        Layout();
        Look(app);
        trails.Pump(display, User::PointerTrails());
        if (X86::Application::logon_screen)
        {
            panel.Keyboard(); // it has no agent, and passwords have more than letters
            // The hourglass stays on the screen from the logon until the desktop has its own pointers.
            if (!waiting && SDL_GetTicks() - dressed >= 100)
            {
                dressed = unsigned(SDL_GetTicks());
                if ((waiting = LinuxCursors::Write(app, LinuxTypes::HostPath("C:\\WINDOWS\\SYSTEM\\OLE32.DLL")))) XDefineCursor(display, DefaultRootWindow(display), XCreateFontCursor(display, XC_watch));
            }
        }
        if (!agent) return;
        volume.Pump();
        const SDL_Rect screen = Screen();
        if (panel.Pump(app, screen.w, screen.h, focused)) looked_like.clear();
        Dress(app);
        Programs();
        if (getenv("YESTERDESK_AUTOSTART")) { unsetenv("YESTERDESK_AUTOSTART"); Autostart(); }
    }
    // Files that a Linux program let go over Windows; LINUX.EXE drops them there.
    void Drop(X86::Application &app, const std::vector<std::string> &files)
    {
        Window at = 0, child = 0; int x = 0, y = 0, ignored = 0; unsigned buttons = 0;
        XQueryPointer(display, root, &at, &child, &x, &y, &ignored, &ignored, &buttons);
        // The program had the mouse until now, so Windows does not know where it went.
        app.MouseButtons(x - area.x, y - area.y, 0);
        AH_Desktop end{}; end.op = AH_DESK_DROP;
        for (size_t i = 0; i < files.size(); ++i)
        {
            AH_Desktop record{}; record.op = AH_DESK_DROP_FILE;
            if (files[i].size() < sizeof record.text) { strcpy(record.text, files[i].c_str()); Send(record); }
            if (i % 256 == 255 || i + 1 == files.size()) Send(end);
        }
    }
    // Windows starts again without the computer: the programs of Linux go on, off the
    // screen like those of Windows, and the next one shows them with its desktop.
    void Away()
    {
        Quiet quiet(display);
        std::string all;
        for (const auto &[id, c] : clients)
        {
            XUnmapWindow(display, c.frame);
            XRemoveFromSaveSet(display, id); // the server keeps the first entry of a window
            XFixesChangeSaveSet(display, id, SetModeInsert, SaveSetNearest, SaveSetUnmap);
            all += std::to_string(id) + " ";
        }
        XSync(display, False);
        setenv("YESTERDESK_AWAY", all.c_str(), 1);
    }
    // Windows ended, for MS-DOS mode too. It asked about unsaved work
    // before, so what is still there after five seconds is ended.
    void CloseAll()
    {
        Quiet quiet(display);
        fprintf(stderr, "NEO98 desktop: %zu Linux windows close\n", clients.size());
        for (const auto &[id, c] : clients) Close(id);
        XFlush(display);
        for (const Uint32 end = SDL_GetTicks() + 5000; !clients.empty() && !SDL_TICKS_PASSED(SDL_GetTicks(), end); SDL_Delay(20))
            while (XPending(display)) { XEvent event; XNextEvent(display, &event); Event(event); }
        for (const auto &[id, c] : clients) XKillClient(display, id);
        XSync(display, False);
    }
    bool CanSleep() override { return power.Able(); }
    bool Sleep() override { return power.Sleep(); }
    unsigned Exchange(AH_Desktop &record) override
    {
        const AH_Desktop asked = record;
        record = {}; record.version = AH_VERSION;
        if (asked.op == AH_DESK_NEXT)
        {
            if (!queue.empty()) { record = queue.front(); queue.pop_front(); }
            return 0;
        }
        if (asked.op >= AH_DESK_GUI_PART && asked.op <= AH_DESK_GUI_END) return LinuxWindow::windows.Exchange(asked, record);
        if (asked.op >= AH_DESK_DIALOG_ASK && asked.op <= AH_DESK_DIALOG_END) return dialogs.Exchange(asked, record);
        if (asked.op == AH_DESK_ROW) { LinuxAutomation::Row(asked); return 0; }
        if (asked.op == AH_DESK_ROWS_END) { LinuxAutomation::RowsEnd(asked.flags); return 0; }
        if (asked.op == AH_DESK_LOGON) return LinuxLogon::Ask(asked, record);
        if (asked.op == AH_DESK_LEAVING) return X86::Application::SessionRestartsWindows() ? 2 : 0;
        if (asked.op == AH_DESK_OPEN)
        {
            char title[sizeof asked.pixels + 1] = {};
            memcpy(title, asked.pixels, sizeof asked.pixels);
            // An address can be longer than one record.
            opening.append(asked.text, strnlen(asked.text, sizeof asked.text));
            if (asked.flags) return 0;
            return Open(title, std::exchange(opening, "").c_str());
        }
        if (asked.op == AH_DESK_RUN && asked.text[0] == '-')
        {
            GDesktopAppInfo *app = g_desktop_app_info_new(asked.text + 1);
            if (!app) return 2;
            panel.Uninstall(g_desktop_app_info_get_filename(app), g_app_info_get_display_name(G_APP_INFO(app)));
            g_object_unref(app);
            return 0;
        }
        if (asked.op == AH_DESK_RUN)
        {
            // "linux firefox" in the Run box is enough.
            GDesktopAppInfo *app = g_desktop_app_info_new(asked.text);
            return Run(app ? app : g_desktop_app_info_new((std::string(asked.text) + ".desktop").c_str()));
        }
        Quiet quiet(display);
        if (asked.op == AH_DESK_READY)
        {
            agent = asked.hwnd; queue.clear();
            // An owner before the dialogs it owns.
            for (const bool owned : {false, true})
                for (auto &[id, c] : clients) if (!c.parent == !owned) { c.proxy = 0; SendWindow(id, c, true); }
            for (const auto &[id, shown] : tray) Send(shown);
            if (!strncmp(asked.text, "C:\\", 3)) { programs = asked.text; Rescan(); Places(); }
            return 0;
        }
        if (asked.op == AH_DESK_TRAY_CLICK) { Click(asked.id, asked.flags, asked.x, asked.y); return 0; }
        if (asked.op == AH_DESK_MENU_PICK)
        {
            if (const auto at = items.find(asked.parent); at != items.end())
                Invoke(*at->second, at->second->menu, MenuInterface, "Event",
                       g_variant_new("(isvu)", int(asked.id), "clicked", g_variant_new_int32(0), 0u));
            return 0;
        }
        const auto at = clients.find(asked.id);
        if (at == clients.end()) return 0; // it closed meanwhile
        if (asked.op == AH_DESK_PROXY) { at->second.proxy = asked.hwnd; X86::Application::RequestForeground(asked.hwnd); }
        else if (asked.op == AH_DESK_CLOSE) Close(asked.id);
        else return 87;
        return 0;
    }
};
} // namespace LinuxDesktop
