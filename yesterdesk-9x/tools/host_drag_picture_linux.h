// SPDX-License-Identifier: GPL-2.0-or-later
// The picture that a Linux program drags along with the pointer. X11 alone shows
// no window through another, so what is see-through in it is cut out, and what
// is half so becomes a pattern of dots, as Windows 98 does it.
#pragma once
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#define Status int // which other headers here take away
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xdamage.h>
#undef Status
#include <X11/extensions/shape.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace LinuxDragPicture
{
class Pictures
{
    struct One { Damage damage; int wide, high; std::string shows; };
    Display *display = nullptr;
    int damaged = 0;
    std::map<Window, One> all;
    Atom Name(const char *name) { return XInternAtom(display, name, False); }
    // GTK 3 tells it; for the others it is one of the program that drags.
    bool Dragged(Window window)
    {
        Atom type = 0; int format = 0; unsigned long count = 0, left = 0; unsigned char *data = nullptr;
        bool is = false;
        if (!XGetWindowProperty(display, window, Name("_NET_WM_WINDOW_TYPE"), 0, 1, False, XA_ATOM, &type, &format, &count, &left, &data) && data && count)
            is = *reinterpret_cast<Atom *>(data) == Name("_NET_WM_WINDOW_TYPE_DND");
        if (data) XFree(data);
        // shortcut: this many bits number the windows of a program, unless the server is started for more than 256 of them.
        const Window dragging = is ? 0 : XGetSelectionOwner(display, Name("XdndSelection"));
        return is || (dragging && dragging >> 21 == window >> 21);
    }
    void Cut(Window window, One &one)
    {
        const Pixmap pixmap = XCompositeNameWindowPixmap(display, window);
        XImage *image = XGetImage(display, pixmap, 0, 0, unsigned(one.wide), unsigned(one.high), AllPlanes, ZPixmap);
        XFreePixmap(display, pixmap);
        if (!image) return;
        const auto same = [&] { return one.shows.size() == size_t(image->bytes_per_line) * image->height && !memcmp(one.shows.data(), image->data, one.shows.size()); };
        unsigned most = 0, least = 255;
        for (int y = 0; y < one.high; ++y)
            for (int x = 0; x < one.wide; ++x) { const unsigned a = unsigned(XGetPixel(image, x, y) >> 24 & 255); most = std::max(most, a); least = std::min(least, a); }
        if (most && least < 255 && !same()) // it drew something, and this is not what came of it here
        {
            static constexpr unsigned char order[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
            const int row = (one.wide + 7) / 8;
            std::vector<char> bits(size_t(row) * one.high);
            for (int y = 0; y < one.high; ++y)
                for (int x = 0; x < one.wide; ++x)
                {
                    const unsigned c = unsigned(XGetPixel(image, x, y)), a = c >> 24;
                    // A picture that is pale as a whole is shown in full.
                    if (!a || a * 16 <= most * order[y & 3][x & 3]) continue;
                    bits[size_t(y) * row + x / 8] |= char(1 << (x & 7));
                    unsigned full = 0xff; // the colours were multiplied
                    for (int shift = 16; shift >= 0; shift -= 8) full = full << 8 | std::min(255u, (c >> shift & 255) * 255 / a);
                    XPutPixel(image, x, y, full);
                }
            const Pixmap mask = XCreateBitmapFromData(display, window, bits.data(), unsigned(one.wide), unsigned(one.high));
            XShapeCombineMask(display, window, ShapeBounding, 0, 0, mask, ShapeSet);
            XFreePixmap(display, mask);
            const GC gc = XCreateGC(display, window, 0, nullptr);
            XPutImage(display, window, gc, image, 0, 0, 0, 0, unsigned(one.wide), unsigned(one.high));
            XFreeGC(display, gc);
            // What is cut away keeps what the program drew: after a repaint of the rest all of it is there again.
            one.shows.assign(image->data, size_t(image->bytes_per_line) * image->height);
        }
        XDestroyImage(image);
    }
    void Take(Window window, int wide, int high)
    {
        XCompositeRedirectWindow(display, window, CompositeRedirectAutomatic);
        One &one = all[window] = {XDamageCreate(display, window, XDamageReportNonEmpty), wide, high, {}};
        Cut(window, one);
    }
    void Drop(Window window)
    {
        const auto at = all.find(window);
        if (at == all.end()) return;
        XDamageDestroy(display, at->second.damage);
        XCompositeUnredirectWindow(display, window, CompositeRedirectAutomatic);
        all.erase(at);
    }
public:
    void Start(Display *with)
    {
        int error = 0, major = 0, minor = 2;
        if (XCompositeQueryExtension(with, &major, &error) && XCompositeQueryVersion(with, &major, &minor) &&
            XDamageQueryExtension(with, &damaged, &error) && XDamageQueryVersion(with, &major, &minor)) display = with;
    }
    void Event(const XEvent &event)
    {
        if (!display) return;
        if (event.type == MapNotify && event.xmap.override_redirect)
        {
            const Window window = event.xmap.window;
            XWindowAttributes now{};
            if (all.count(window) || !XGetWindowAttributes(display, window, &now) || now.depth != 32 || now.c_class == InputOnly ||
                XGetSelectionOwner(display, Name("_NET_WM_CM_S0"))) return; // a compositor does it better
            if (Dragged(window)) Take(window, now.width, now.height);
        }
        else if (all.empty()) return;
        else if (event.type == UnmapNotify) Drop(event.xunmap.window);
        else if (event.type == DestroyNotify) Drop(event.xdestroywindow.window);
        else if (event.type == ConfigureNotify)
        {
            const auto at = all.find(event.xconfigure.window);
            if (at == all.end() || (at->second.wide == event.xconfigure.width && at->second.high == event.xconfigure.height)) return;
            at->second.wide = event.xconfigure.width; at->second.high = event.xconfigure.height; at->second.shows.clear();
            XShapeCombineMask(display, at->first, ShapeBounding, 0, 0, 0, ShapeSet); // the program draws all of it again
        }
        else if (event.type == damaged + XDamageNotify)
        {
            const auto at = all.find(reinterpret_cast<const XDamageNotifyEvent &>(event).drawable);
            if (at == all.end()) return;
            XDamageSubtract(display, at->second.damage, 0, 0);
            Cut(at->first, at->second);
        }
    }
};
} // namespace LinuxDragPicture
