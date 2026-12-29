// SPDX-License-Identifier: GPL-2.0-or-later
// The Linux half of the desktop session (docs/DESKTOP-SESSION.md). Windows and
// tray icons of Linux programs go to MEMPHIX.EXE (tools/host_devices/desktop.c),
// which shows them in Explorer's taskbar; installed Linux programs become
// shortcuts in the Start menu.
#pragma once
#include "host_gtk_linux.h"
#include "host_volume.h"
#include "../src/files.h"
#include "../src/host_devices.h"
#include "../src/user.h"
#include "../src/x86_app.h"
#include <SDL.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <deque>
#include <gio/gdesktopappinfo.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <sys/stat.h>
#include <vector>

namespace LinuxDesktop
{
using Pixbuf = std::shared_ptr<GdkPixbuf>;
inline Pixbuf Own(GdkPixbuf *p) { return Pixbuf(p, [](GdkPixbuf *q) { if (q) g_object_unref(q); }); }
// UTF-8 as Windows-1252, "_" for what it does not have.
inline std::string Ansi(const std::string &text)
{
    char *made = g_convert_with_fallback(text.c_str(), -1, "WINDOWS-1252", "UTF-8", "_", nullptr, nullptr, nullptr);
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
inline Pixbuf Themed(const std::string &name, int size)
{
    if (name.empty()) return {};
    if (name[0] == '/') return Own(gdk_pixbuf_new_from_file_at_size(name.c_str(), size, size, nullptr));
    return Own(gtk_icon_theme_load_icon(gtk_icon_theme_get_default(), name.c_str(), size, GTK_ICON_LOOKUP_FORCE_SIZE, nullptr));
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
inline std::string Shortcut(const std::string &target, const std::string &arguments, const std::string &icon, const std::string &comment)
{
    std::string out;
    auto put = [&](unsigned value, int bytes) { while (bytes--) { out += char(value); value >>= 8; } };
    auto text = [&](const std::string &value) { put(value.size(), 2); out += value; };
    static const unsigned char shell_link[16] = {1, 0x14, 2, 0, 0, 0, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46};
    put(0x4c, 4); out.append(reinterpret_cast<const char *>(shell_link), 16);
    put(0x01 | 0x02 | 0x04 | 0x20 | 0x40, 4); // item list, link info, comment, arguments, icon
    put(0x20, 4);
    for (int i = 0; i < 8; ++i) put(0, 4); // times, size, icon index
    put(1, 4); put(0, 4); put(0, 4); put(0, 4);
    std::string list("\x14\0\x1f\x50\xe0\x4f\xd0\x20\xea\x3a\x69\x10\xa2\xd8\x08\0\x2b\x30\x30\x9d", 20);
    list += std::string("\x19\0\x2f", 3) + target.substr(0, 3) + std::string(19, '\0');
    for (size_t at = 3; at < target.size();)
    {
        const size_t next = std::min(target.find('\\', at), target.size());
        const std::string part = target.substr(at, next - at);
        // Kind, size, date and time, attributes, the name and no other short name.
        std::string item(1, next < target.size() ? '\x31' : '\x32');
        item += std::string(9, '\0') + (next < target.size() ? '\x10' : '\x20') + '\0' + part + std::string(2, '\0');
        if (item.size() & 1) item += '\0';
        list += char(item.size() + 2); list += '\0'; list += item;
        at = next + 1;
    }
    put(list.size() + 2, 2); out += list; put(0, 2);
    const unsigned path = 28 + 17, end = path + target.size() + 1;
    put(end + 1, 4); put(28, 4); put(1, 4); put(28, 4); put(path, 4); put(0, 4); put(end, 4);
    put(17, 4); put(3, 4); put(0, 4); put(16, 4); put(0, 1);
    out += target; put(0, 1); put(0, 1);
    text(comment); text(arguments); text(icon);
    put(0, 4);
    return out;
}

// SDL looks once, when it starts, whether a window manager runs, and without
// one it gives the keyboard to every window it shows. memphix-session starts
// both at the same time.
inline void AwaitWindowManager()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display) return;
    const Atom check = XInternAtom(display, "_NET_SUPPORTING_WM_CHECK", False);
    for (int i = 0; i < 100; ++i)
    {
        Atom type = 0; int format = 0; unsigned long count = 0, left = 0; unsigned char *data = nullptr;
        XGetWindowProperty(display, DefaultRootWindow(display), check, 0, 1, False, XA_WINDOW, &type, &format, &count, &left, &data);
        if (data) XFree(data);
        if (count) break;
        g_usleep(50000);
    }
    XCloseDisplay(display);
}

class Desktop final : public HostDevices::Desktop
{
    std::deque<AH_Desktop> queue;
    unsigned agent = 0;
    void Send(AH_Desktop record)
    {
        if (!agent) return;
        record.version = AH_VERSION;
        queue.push_back(record);
        User::PostMessage(agent, 0x401, 0, 0);
    }

    // --- Windows of Linux programs -------------------------------------------
    Display *display = nullptr;
    struct Shown { std::string title; bool minimized = false; AH_Desktop icon{}; unsigned proxy = 0; };
    std::map<unsigned, Shown> windows;
    std::set<unsigned long> watched;
    unsigned active = 0, activating = 0, activating_since = 0;
    bool stale = true, super = false;
    // The windows of others go away at any time: an error of this connection
    // means nothing. GDK and SDL have handlers of their own for theirs.
    struct Quiet
    {
        XErrorHandler before = XSetErrorHandler([](Display *, XErrorEvent *) { return 0; });
        ~Quiet() { XSetErrorHandler(before); }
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
            return image;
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
    unsigned long Parent(unsigned long window)
    {
        Window parent = 0;
        return XGetTransientForHint(display, window, &parent) && parent != DefaultRootWindow(display) ? parent : 0;
    }
    void SendWindow(unsigned id, const Shown &shown, bool icon)
    {
        AH_Desktop record{};
        if (icon) record = shown.icon;
        record.op = AH_DESK_WINDOW; record.id = id;
        if (shown.minimized) record.flags |= AH_DESK_MINIMIZED;
        Text(record, shown.title);
        Send(record);
    }
    void Refresh()
    {
        const auto root = DefaultRootWindow(display);
        std::set<unsigned> here;
        for (const unsigned long window : Property(root, "_NET_CLIENT_LIST"))
        {
            if (watched.insert(window).second) XSelectInput(display, window, PropertyChangeMask);
            const auto pid = Property(window, "_NET_WM_PID");
            if (!pid.empty() && pid[0] == static_cast<unsigned long>(getpid())) continue; // Windows' own, Explorer has them
            // As in Windows, a dialog has no button of its own.
            if (Parent(window) || Holds(window, "_NET_WM_STATE", {"_NET_WM_STATE_SKIP_TASKBAR"}) ||
                Holds(window, "_NET_WM_WINDOW_TYPE", {"_NET_WM_WINDOW_TYPE_DOCK", "_NET_WM_WINDOW_TYPE_DESKTOP",
                                                      "_NET_WM_WINDOW_TYPE_SPLASH", "_NET_WM_WINDOW_TYPE_NOTIFICATION"}))
                continue;
            const unsigned id = unsigned(window);
            here.insert(id);
            Shown now; now.title = Title(window);
            now.minimized = Holds(window, "_NET_WM_STATE", {"_NET_WM_STATE_HIDDEN"});
            Icon(now.icon, WindowIcon(window));
            auto [at, fresh] = windows.try_emplace(id);
            const bool icon = fresh || memcmp(&now.icon, &at->second.icon, sizeof now.icon);
            if (!icon && now.title == at->second.title && now.minimized == at->second.minimized) continue;
            now.proxy = at->second.proxy;
            at->second = now;
            SendWindow(id, now, icon);
        }
        for (auto at = windows.begin(); at != windows.end();)
        {
            if (here.count(at->first)) { ++at; continue; }
            AH_Desktop gone{}; gone.op = AH_DESK_WINDOW_GONE; gone.id = at->first; Send(gone);
            watched.erase(at->first);
            at = windows.erase(at);
        }
        const auto front = Property(root, "_NET_ACTIVE_WINDOW");
        unsigned long window = front.empty() ? 0 : front[0];
        for (int depth = 0; depth < 8 && window && !windows.count(unsigned(window)); ++depth) window = Parent(window);
        if (unsigned(window) != active) { active = unsigned(window); Follow(); }
    }
    // The button of the Linux window in front is the pressed one.
    void Follow()
    {
        const auto at = windows.find(active);
        if (at == windows.end() || !at->second.proxy || User::GetForegroundWindow() == at->second.proxy) return;
        activating = active; activating_since = SDL_GetTicks();
        X86::Application::RequestForeground(at->second.proxy);
    }
    void Ask(unsigned long window, const char *message, long a = 0, long b = 0, long c = 0, long d = 0)
    {
        XEvent event{};
        event.xclient.type = ClientMessage; event.xclient.window = window;
        event.xclient.message_type = Name(message); event.xclient.format = 32;
        const long data[5] = {a, b, c, d, 0};
        memcpy(event.xclient.data.l, data, sizeof data);
        XSendEvent(display, DefaultRootWindow(display), False, SubstructureRedirectMask | SubstructureNotifyMask, &event);
        XFlush(display);
    }
    static void Press(SDL_Scancode code, unsigned mod, bool down)
    {
        SDL_Event event{};
        event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
        event.key.keysym.scancode = code; event.key.keysym.sym = SDL_GetKeyFromScancode(code); event.key.keysym.mod = Uint16(mod);
        SDL_PushEvent(&event);
    }
    // The Windows key belongs to Explorer whatever program is in front. The
    // grab lasts until it is released, so Win+E, Win+R and the rest come too.
    void Key(XKeyEvent &event)
    {
        const bool down = event.type == KeyPress;
        const KeySym symbol = XLookupKeysym(&event, 0);
        if (symbol == XK_Super_L || symbol == XK_Super_R)
        {
            super = down;
            Press(symbol == XK_Super_L ? SDL_SCANCODE_LGUI : SDL_SCANCODE_RGUI, down ? KMOD_LGUI : 0, down);
        }
        else if (super)
        {
            // shortcut: letters, digits and F-keys only, extend for Win+Pause.
            SDL_Scancode code = symbol >= XK_F1 && symbol <= XK_F12 ? SDL_Scancode(SDL_SCANCODE_F1 + (symbol - XK_F1))
                                                                    : SDL_GetScancodeFromKey(SDL_Keycode(symbol & 0xff));
            if (code != SDL_SCANCODE_UNKNOWN) Press(code, KMOD_LGUI, down);
        }
        else if (symbol == XK_Escape && down)
        {
            Press(SDL_SCANCODE_LCTRL, KMOD_LCTRL, true); Press(SDL_SCANCODE_ESCAPE, KMOD_LCTRL, true);
            Press(SDL_SCANCODE_ESCAPE, KMOD_LCTRL, false); Press(SDL_SCANCODE_LCTRL, 0, false);
        }
    }
    void Grab()
    {
        const auto root = DefaultRootWindow(display);
        for (const unsigned locks : {0u, unsigned(LockMask), unsigned(Mod2Mask), unsigned(LockMask | Mod2Mask)})
        {
            XGrabKey(display, XKeysymToKeycode(display, XK_Super_L), locks, root, False, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, XKeysymToKeycode(display, XK_Super_R), locks, root, False, GrabModeAsync, GrabModeAsync);
            XGrabKey(display, XKeysymToKeycode(display, XK_Escape), locks | ControlMask, root, False, GrabModeAsync, GrabModeAsync);
        }
    }

    // --- Tray icons: org.kde.StatusNotifierItem --------------------------------
    // Icons of the older XEmbed kind arrive here too: memphix-session starts
    // xembedsniproxy, which turns them into items of this kind.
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
            gtk_icon_theme_append_search_path(gtk_icon_theme_get_default(), theme.c_str());
        Pixbuf image;
        for (const std::string kind : {"Attention", ""})
        {
            if (image || (!kind.empty() && status != "NeedsAttention")) continue;
            image = Themed(String(properties, (kind + "IconName").c_str()), 16);
            if (!image) image = Picture(properties, (kind + "IconPixmap").c_str());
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
        const auto at = items.find(id);
        if (at == items.end()) return;
        Item &item = *at->second;
        const bool menu = !item.menu.empty() && item.menu != "/";
        if (menu && (button == 2 || (button == 1 && item.only_menu))) { OpenMenu(item, x, y); return; }
        const char *method = button == 1 ? "Activate" : button == 2 ? "ContextMenu" : "SecondaryActivate";
        // libappindicator has no Activate; its icon opens the menu on either button.
        Invoke(item, item.path, ItemInterface, method, g_variant_new("(ii)", x + origin_x, y + origin_y),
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
    GAppInfoMonitor *monitor = nullptr;
    static constexpr const char *Agent = "C:\\WINDOWS\\MEMPHIX.EXE", *Icons = "C:\\WINDOWS\\MEMPHIX";
    static std::string Upper(std::string text) { for (char &c : text) if (c >= 'a' && c <= 'z') c -= 32; return text; }
    static const char *Folder(const char *categories)
    {
        static const std::pair<const char *, const char *> known[] = {
            {"Game", "Games"}, {"Development", "Programming"}, {"Education", "Education"}, {"Science", "Education"},
            {"Graphics", "Graphics"}, {"Network", "Internet"}, {"AudioVideo", "Multimedia"}, {"Audio", "Multimedia"},
            {"Video", "Multimedia"}, {"Office", "Office"}, {"Settings", "Settings"}, {"System", "System Tools"}, {"Utility", "Accessories"}};
        const std::string all = ";" + std::string(categories ? categories : "") + ";";
        for (const auto &[category, folder] : known) if (all.find(";" + std::string(category) + ";") != std::string::npos) return folder;
        return "Other";
    }
    void Rescan()
    {
        if (programs.empty()) return;
        while (!pending.empty()) { g_object_unref(pending.front()); pending.pop_front(); }
        links.clear();
        Files::System().MakeDirectory(Icons);
        Files::System().MakeDirectory((programs + "\\Linux").c_str());
        GList *all = g_app_info_get_all();
        for (GList *at = all; at; at = at->next)
        {
            const char *id = g_app_info_get_id(G_APP_INFO(at->data));
            if (id && g_app_info_should_show(G_APP_INFO(at->data)) && strcmp(id, "neo98.desktop")) pending.push_back(G_APP_INFO(at->data));
            else g_object_unref(at->data);
        }
        g_list_free(all);
        if (pending.empty()) Sweep(programs + "\\Linux");
    }
    void AddProgram(GAppInfo *app)
    {
        auto &files = Files::System();
        const std::string id = g_app_info_get_id(app);
        std::string title = Ansi(g_app_info_get_display_name(app));
        for (char &c : title) if (strchr("\\/:*?\"<>|", c) || static_cast<unsigned char>(c) < 32) c = '-';
        if (title.size() > 80) title.resize(80);
        while (!title.empty() && (title.back() == '.' || title.back() == ' ')) title.pop_back();
        if (title.empty() || Ansi(id).size() > 200) return;
        const std::string folder = programs + "\\Linux\\" + Folder(g_desktop_app_info_get_categories(G_DESKTOP_APP_INFO(app)));
        std::string link = folder + "\\" + title + ".lnk";
        for (int n = 2; links.count(Upper(link)); ++n) link = folder + "\\" + title + " (" + std::to_string(n) + ").lnk";
        if (link.size() >= 259) return;
        links.insert(Upper(link));
        // A name of its own that is short and safe on FAT.
        char leaf[32]; snprintf(leaf, sizeof leaf, "\\%08X.ICO", g_str_hash(id.c_str()));
        const std::string icon = Icons + std::string(leaf);
        unsigned node = 0; struct stat status{};
        const char *source = g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(app));
        // The time the entry arrived on this computer; packages keep the time
        // of their build as the time of the last change.
        const bool installed = source && !stat(source, &status);
        const std::string stamp = std::to_string(installed ? (long long)status.st_ctime : 0);
        const std::string comment = Ansi(g_app_info_get_description(app) ? g_app_info_get_description(app) : "").substr(0, 200);
        const std::string data = Shortcut(Agent, Ansi(id), icon, comment) + stamp;
        // shortcut: a new icon theme alone changes no icon, delete C:\WINDOWS\MEMPHIX for that.
        if (!files.Lookup(link.c_str(), node) && !files.Materialize(node) && files.Get(node)->size == data.size() &&
            !memcmp(files.Bytes(node), data.data(), data.size()) && !files.Lookup(icon.c_str(), node))
            return;
        std::vector<Pixbuf> images;
        for (const int size : {16, 32, 48})
        {
            Pixbuf image;
            if (GIcon *named = g_app_info_get_icon(app))
                if (GtkIconInfo *info = gtk_icon_theme_lookup_by_gicon(gtk_icon_theme_get_default(), named, size, GTK_ICON_LOOKUP_FORCE_SIZE))
                { image = Own(gtk_icon_info_load_icon(info, nullptr)); g_object_unref(info); }
            if (!image) image = Fallback(size);
            if (image) images.push_back(Scaled(image, size));
        }
        if (!images.empty()) { const auto bytes = IconFile(images); files.Seed(icon.c_str(), bytes.data(), bytes.size()); }
        files.MakeDirectory(folder.c_str());
        if (const unsigned error = files.Seed(link.c_str(), data.data(), data.size()))
            fprintf(stderr, "NEO98 desktop: %s not written, error %u\n", link.c_str(), error);
    }
    // Shortcuts of programs that are gone. Only links to the agent go: what
    // the user put into the folder stays.
    void Sweep(const std::string &folder)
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
            if (data.find(Agent) != std::string::npos) gone.push_back(name);
        }
        for (const auto &name : gone) files.Remove(name.c_str(), false);
        for (const auto &name : folders) { Sweep(name); files.Remove(name.c_str(), true); } // stays unless empty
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
                Sweep(programs + "\\Linux");
                printf("NEO98 HOST desktop programs=%zu\n", links.size()); fflush(stdout);
            }
        }
    }
    static unsigned Run(const std::string &id)
    {
        GDesktopAppInfo *app = g_desktop_app_info_new(id.c_str());
        if (!app) return 2;
        GAppLaunchContext *context = g_app_launch_context_new();
        // The program gets the environment of the session, not the one of the
        // Windows host and its tools.
        char **variables = g_get_environ();
        for (char **at = variables; *at; ++at)
            if (g_str_has_prefix(*at, "NEO98_")) g_app_launch_context_unsetenv(context, std::string(*at, strcspn(*at, "=")).c_str());
        g_strfreev(variables);
        if (const char *path = getenv("MEMPHIX_PATH")) g_app_launch_context_setenv(context, "PATH", path);
        GError *error = nullptr;
        // A thread of its own: this one runs the guest and traps on RDTSC, which a
        // program started from it would inherit, and crash (tools/host_native_cpu.cpp).
        bool okay = false;
        std::thread([&] { okay = g_app_info_launch(G_APP_INFO(app), nullptr, context, &error); }).join();
        if (error) { fprintf(stderr, "NEO98 desktop: %s: %s\n", id.c_str(), error->message); g_error_free(error); }
        g_object_unref(context); g_object_unref(app);
        return okay ? 0 : 31;
    }

  public:
    int origin_x = 0, origin_y = 0; // the guest's screen on the X11 screen
    ~Desktop() override
    {
        if (HostDevices::desktop == this) HostDevices::desktop = nullptr;
        if (display) XCloseDisplay(display);
    }
    // The rest ends with the process: this object lives as long as it does.
    bool Start()
    {
        display = XOpenDisplay(nullptr);
        if (!display) return false;
        Quiet quiet;
        XSelectInput(display, DefaultRootWindow(display), PropertyChangeMask);
        Grab();
        HostDevices::desktop = this;
        name = g_bus_own_name(G_BUS_TYPE_SESSION, WatcherInterface, G_BUS_NAME_OWNER_FLAGS_NONE,
            [](GDBusConnection *connection, const char *, gpointer data) { static_cast<Desktop *>(data)->Serve(connection); },
            [](GDBusConnection *, const char *, gpointer data) {
                static_cast<Desktop *>(data)->Announce("StatusNotifierHostRegistered", ""); },
            [](GDBusConnection *, const char *, gpointer) { fprintf(stderr, "NEO98 desktop: another tray has the icons of Linux programs\n"); },
            this, nullptr);
        monitor = g_app_info_monitor_get();
        g_signal_connect_swapped(monitor, "changed", G_CALLBACK(+[](Desktop *self) { self->Rescan(); }), this);
        return true;
    }
    void Pump()
    {
        if (agent && !User::IsWindow(agent)) { agent = 0; queue.clear(); for (auto &[id, shown] : windows) shown.proxy = 0; }
        Quiet quiet;
        while (XPending(display))
        {
            XEvent event; XNextEvent(display, &event);
            if (event.type == PropertyNotify) stale = true;
            else if (event.type == KeyPress || event.type == KeyRelease) Key(event.xkey);
            else if (event.type == MappingNotify) XRefreshKeyboardMapping(&event.xmapping);
        }
        if (stale) { stale = false; Refresh(); }
        if (agent) Programs();
    }
    unsigned Exchange(AH_Desktop &record) override
    {
        const AH_Desktop asked = record;
        record = {}; record.version = AH_VERSION;
        if (asked.op == AH_DESK_NEXT)
        {
            if (!queue.empty()) { record = queue.front(); queue.pop_front(); }
            return 0;
        }
        if (asked.op == AH_DESK_RUN) return Run(asked.text);
        Quiet quiet;
        if (asked.op == AH_DESK_READY)
        {
            agent = asked.hwnd; queue.clear();
            for (auto &[id, shown] : windows) { shown.proxy = 0; SendWindow(id, shown, true); }
            for (const auto &[id, shown] : tray) Send(shown);
            if (!strncmp(asked.text, "C:\\", 3)) { programs = asked.text; Rescan(); }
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
        const auto at = windows.find(asked.id);
        if (at == windows.end()) return 0; // it closed meanwhile
        const unsigned long window = asked.id;
        switch (asked.op)
        {
        case AH_DESK_PROXY: at->second.proxy = asked.hwnd; if (active == asked.id) Follow(); break;
        case AH_DESK_ACTIVATE:
            // The answer to Follow is not a wish of the user: taken for one, two
            // quick changes of the window in front would chase each other.
            if (activating == asked.id && SDL_GetTicks() - activating_since < 1000) { activating = 0; break; }
            if (active != asked.id) Ask(window, "_NET_ACTIVE_WINDOW", 2, CurrentTime);
            break;
        case AH_DESK_MINIMIZE:
            if (!at->second.minimized) { at->second.minimized = true; XIconifyWindow(display, window, DefaultScreen(display)); }
            break;
        case AH_DESK_RESTORE:
            if (at->second.minimized) { at->second.minimized = false; XMapWindow(display, window); }
            break;
        case AH_DESK_MAXIMIZE:
            Ask(window, "_NET_WM_STATE", 1, Name("_NET_WM_STATE_MAXIMIZED_VERT"), Name("_NET_WM_STATE_MAXIMIZED_HORZ"), 2);
            Ask(window, "_NET_ACTIVE_WINDOW", 2, CurrentTime);
            break;
        case AH_DESK_CLOSE: Ask(window, "_NET_CLOSE_WINDOW", CurrentTime, 2); break;
        default: return 87;
        }
        XFlush(display);
        return 0;
    }
};
} // namespace LinuxDesktop
