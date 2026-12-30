// SPDX-License-Identifier: GPL-2.0-or-later
// The tray for the icons of older programs (System Tray Protocol, XEmbed):
// such an icon is a window of the program. It lives in one of ours that has no
// shape, so nobody sees it, and Windows shows a picture of it.
#pragma once
#include <SDL.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#define Status int // which other headers here take away
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xdamage.h>
#include <X11/extensions/XTest.h>
#undef Status
#include <X11/extensions/shape.h>
#include <algorithm>
#include <functional>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <map>

namespace LinuxXEmbed
{
class Tray
{
    static constexpr int Size = 16;
    static constexpr unsigned Face = 0xc0c0c0; // of the taskbar; behind an icon without transparency
    struct Icon { unsigned id; Window holder; Damage damage; int depth; bool dirty; Uint32 taken; };
    Display *display = nullptr;
    Window root = 0, owner = 0;
    int damaged = 0;
    std::map<Window, Icon> icons;
    Atom Name(const char *name) { return XInternAtom(display, name, False); }
    void Tell(Window to, Window window, const char *type, long mask, long a, long b, long c, long d)
    {
        XEvent event{}; auto &m = event.xclient;
        m.type = ClientMessage; m.window = window; m.message_type = Name(type); m.format = 32;
        m.data.l[0] = CurrentTime; m.data.l[1] = a; m.data.l[2] = b; m.data.l[3] = c; m.data.l[4] = d;
        XSendEvent(display, to, False, mask, &event);
    }
    void Dock(Window window)
    {
        XWindowAttributes now{};
        if (icons.count(window) || !XGetWindowAttributes(display, window, &now) || now.c_class == InputOnly) return;
        XSetWindowAttributes with{};
        with.override_redirect = True; with.border_pixel = 0; with.colormap = now.colormap;
        with.background_pixel = now.depth == 32 ? 0 : Face;
        Icon icon{next(), 0, 0, now.depth, true, 0};
        icon.holder = XCreateWindow(display, root, -Size, -Size, Size, Size, 0, now.depth, InputOutput, now.visual,
                                    CWOverrideRedirect | CWBorderPixel | CWColormap | CWBackPixel, &with);
        for (const int kind : {ShapeBounding, ShapeInput}) XShapeCombineRectangles(display, icon.holder, kind, 0, 0, nullptr, 0, ShapeSet, Unsorted);
        // Should this host end, the program keeps its window.
        XAddToSaveSet(display, window);
        XCompositeRedirectWindow(display, window, CompositeRedirectManual);
        XReparentWindow(display, window, icon.holder, 0, 0);
        XResizeWindow(display, window, Size, Size);
        XSelectInput(display, window, StructureNotifyMask | PropertyChangeMask);
        icon.damage = XDamageCreate(display, window, XDamageReportNonEmpty);
        XMapWindow(display, icon.holder);
        icons.emplace(window, icon);
        Tell(window, window, "_XEMBED", NoEventMask, 0, 0, long(icon.holder), 0); // XEMBED_EMBEDDED_NOTIFY
        Visible(window);
    }
    // The program shows and hides its icon with a bit of _XEMBED_INFO.
    void Visible(Window window)
    {
        Atom type = 0; int format = 0; unsigned long count = 0, left = 0; unsigned char *data = nullptr;
        bool shown = true;
        if (!XGetWindowProperty(display, window, Name("_XEMBED_INFO"), 0, 2, False, AnyPropertyType, &type, &format, &count, &left, &data) && data && format == 32 && count > 1)
            shown = reinterpret_cast<unsigned long *>(data)[1] & 1;
        if (data) XFree(data);
        if (shown) { XMapWindow(display, window); icons[window].dirty = true; }
        else { XUnmapWindow(display, window); icons[window].dirty = false; hide(icons[window].id); }
    }
    void Leave(Window window)
    {
        const auto at = icons.find(window);
        if (at == icons.end()) return;
        const Icon icon = at->second;
        icons.erase(at); hide(icon.id);
        XDamageDestroy(display, icon.damage);
        XDestroyWindow(display, icon.holder);
    }
    // Null while the program has drawn nothing.
    GdkPixbuf *Picture(Window window, int depth)
    {
        const Pixmap pixmap = XCompositeNameWindowPixmap(display, window);
        XImage *image = XGetImage(display, pixmap, 0, 0, Size, Size, AllPlanes, ZPixmap);
        XFreePixmap(display, pixmap);
        if (!image) return nullptr;
        GdkPixbuf *made = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, Size, Size);
        bool drawn = false;
        for (int y = 0; y < Size; ++y)
            for (int x = 0; x < Size; ++x)
            {
                const unsigned c = unsigned(XGetPixel(image, x, y));
                const unsigned alpha = depth == 32 ? c >> 24 : (c & 0xffffff) == Face ? 0 : 255;
                guchar *p = gdk_pixbuf_get_pixels(made) + y * gdk_pixbuf_get_rowstride(made) + x * 4;
                for (int i = 0; i < 3; ++i) p[i] = alpha ? std::min(255u, (c >> (16 - 8 * i) & 255) * 255 / alpha) : 0; // it was multiplied
                p[3] = guchar(alpha); drawn = drawn || alpha;
            }
        XDestroyImage(image);
        if (!drawn) { g_object_unref(made); return nullptr; }
        return made;
    }
public:
    std::function<unsigned()> next;                                // a number for a new icon
    std::function<void(unsigned, Window, GdkPixbuf *)> show;       // which takes the picture
    std::function<void(unsigned)> hide;
    void Start(Display *with)
    {
        display = with; root = DefaultRootWindow(display);
        int error = 0, major = 0, minor = 2;
        if (!XCompositeQueryExtension(display, &major, &error) || !XCompositeQueryVersion(display, &major, &minor) ||
            !XDamageQueryExtension(display, &damaged, &error) || !XDamageQueryVersion(display, &major, &minor)) return;
        char selection[32]; snprintf(selection, sizeof selection, "_NET_SYSTEM_TRAY_S%d", DefaultScreen(display));
        if (XGetSelectionOwner(display, Name(selection))) return; // another program does it
        owner = XCreateSimpleWindow(display, root, -1, -1, 1, 1, 0, 0, 0);
        XVisualInfo clear{};
        if (XMatchVisualInfo(display, DefaultScreen(display), 32, TrueColor, &clear))
        {
            const unsigned long visual = clear.visualid;
            XChangeProperty(display, owner, Name("_NET_SYSTEM_TRAY_VISUAL"), XA_VISUALID, 32, PropModeReplace, reinterpret_cast<const unsigned char *>(&visual), 1);
        }
        XSetSelectionOwner(display, Name(selection), owner, CurrentTime);
        Tell(root, root, "MANAGER", StructureNotifyMask, long(Name(selection)), long(owner), 0, 0);
    }
    bool Event(const XEvent &event)
    {
        if (!owner) return false;
        if (event.type == ClientMessage && event.xclient.window == owner)
        {
            if (event.xclient.message_type == Name("_NET_SYSTEM_TRAY_OPCODE") && event.xclient.data.l[1] == 0) Dock(Window(event.xclient.data.l[2]));
            return true;
        }
        if (event.type == damaged + XDamageNotify)
        {
            const auto &news = reinterpret_cast<const XDamageNotifyEvent &>(event);
            if (const auto at = icons.find(news.drawable); at != icons.end()) at->second.dirty = true;
            return true;
        }
        const auto at = icons.find(event.xany.window);
        if (at == icons.end()) return false;
        if (event.type == DestroyNotify || (event.type == ReparentNotify && event.xreparent.parent != at->second.holder)) Leave(at->first);
        else if (event.type == PropertyNotify && event.xproperty.atom == Name("_XEMBED_INFO")) Visible(at->first);
        else if (event.type == PropertyNotify && (event.xproperty.atom == XA_WM_NAME || event.xproperty.atom == Name("_NET_WM_NAME"))) at->second.dirty = true;
        else if (event.type == ConfigureNotify && (event.xconfigure.width != Size || event.xconfigure.height != Size)) XResizeWindow(display, at->first, Size, Size);
        return true;
    }
    void Pump()
    {
        const Uint32 now = SDL_GetTicks();
        for (auto &[window, icon] : icons)
        {
            // An icon that moves gets ten pictures a second.
            if (!icon.dirty || now - icon.taken < 100) continue;
            icon.dirty = false; icon.taken = now;
            XDamageSubtract(display, icon.damage, 0, 0);
            if (GdkPixbuf *picture = Picture(window, icon.depth)) show(icon.id, window, picture);
        }
    }
    // A click of `button` (of X); false when the icon is none of these. GTK 3
    // takes no events of other programs, so the server makes this one: the
    // icon is under the pointer for that moment.
    bool Click(unsigned id, unsigned button)
    {
        for (const auto &[window, icon] : icons)
        {
            if (icon.id != id) continue;
            Window at = 0; int x = 0, y = 0, ignored = 0; unsigned keys = 0;
            XQueryPointer(display, root, &at, &at, &x, &y, &ignored, &ignored, &keys);
            XRectangle whole{0, 0, Size, Size};
            XSetWindowBackgroundPixmap(display, icon.holder, 0); // it paints nothing over the taskbar
            XMoveWindow(display, icon.holder, x - Size / 2, y - Size / 2);
            XRaiseWindow(display, icon.holder);
            for (const int kind : {ShapeInput, ShapeBounding}) XShapeCombineRectangles(display, icon.holder, kind, 0, 0, &whole, 1, ShapeSet, Unsorted);
            XTestFakeButtonEvent(display, button, True, CurrentTime);
            XTestFakeButtonEvent(display, button, False, CurrentTime);
            for (const int kind : {ShapeBounding, ShapeInput}) XShapeCombineRectangles(display, icon.holder, kind, 0, 0, nullptr, 0, ShapeSet, Unsorted);
            XSetWindowBackground(display, icon.holder, icon.depth == 32 ? 0 : Face);
            XFlush(display);
            return true;
        }
        return false;
    }
};
} // namespace LinuxXEmbed
