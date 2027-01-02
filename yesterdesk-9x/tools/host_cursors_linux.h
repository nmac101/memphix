// SPDX-License-Identifier: GPL-2.0-or-later
// The pointers of Windows, its scheme's included, as the Xcursor theme
// "Yesterdesk" for Linux programs (docs/DESKTOP-SESSION.md); yesterdesk-session
// names it in XCURSOR_THEME. Written from the user's own Windows.
#pragma once
#include "../src/win98_cursor.h"
#include "../src/registry.h"
#include "../src/x86_app.h"
#include "host_icons_linux.h"
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/cursorfont.h>
#include <cstdio>
#include <filesystem>
#include <glib.h>
#include <sstream>
#include <string>
#include <vector>
// Its header needs the Status of Xlib, which others here undefine.
#define Status int
#include <X11/extensions/Xfixes.h>
#undef Status
#include <X11/extensions/shape.h>
namespace LinuxCursors
{
// The files of the chosen scheme, as text to compare: the picture of an
// animated pointer changes by itself.
inline std::string Chosen()
{
    std::string out;
    auto &registry = Registry::System();
    unsigned key = 0; bool created = false;
    if (registry.Open(registry.roots[1], "Control Panel\\Cursors", false, key, created)) return out;
    for (const char *name : {"Arrow", "IBeam", "Wait", "Crosshair", "UpArrow", "SizeNWSE", "SizeNESW", "SizeWE", "SizeNS", "SizeAll", "No", "Hand", "AppStarting", "Help"})
    {
        const Registry::Value *value = nullptr;
        if (!registry.Query(key, name, value) && value && value->data) out.append(reinterpret_cast<const char *>(value->data), value->size);
        out += '|';
    }
    return out;
}
inline const struct Shape { unsigned id; const char *names; } shapes[] = {
    {Win98Cursor::Arrow, "left_ptr default arrow top_left_arrow right_ptr context-menu dnd-ask X_cursor"},
    {Win98Cursor::IBeam, "xterm text ibeam vertical-text"},
    {Win98Cursor::Wait, "watch wait"},
    {Win98Cursor::Cross, "crosshair cross tcross cross_reverse diamond_cross plus cell zoom-in zoom-out"},
    {Win98Cursor::UpArrow, "center_ptr up_arrow sb_up_arrow"},
    {Win98Cursor::SizeNWSE, "nwse-resize nw-resize se-resize top_left_corner bottom_right_corner ul_angle lr_angle size_fdiag bd_double_arrow"},
    {Win98Cursor::SizeNESW, "nesw-resize ne-resize sw-resize top_right_corner bottom_left_corner ur_angle ll_angle size_bdiag fd_double_arrow"},
    {Win98Cursor::SizeWE, "ew-resize e-resize w-resize col-resize left_side right_side sb_h_double_arrow h_double_arrow size_hor split_h"},
    {Win98Cursor::SizeNS, "ns-resize n-resize s-resize row-resize top_side bottom_side sb_v_double_arrow v_double_arrow double_arrow size_ver split_v"},
    {Win98Cursor::SizeAll, "fleur move all-scroll size_all grabbing closedhand"},
    {Win98Cursor::No, "not-allowed crossed_circle forbidden circle"},
    {Win98Cursor::Hand, "pointer hand hand1 hand2 pointing_hand grab openhand"},
    {Win98Cursor::AppStarting, "left_ptr_watch progress half-busy"},
    {Win98Cursor::Help, "question_arrow help whats_this left_ptr_help"}};
// While something is dragged: the pointers of OLE32.DLL, by their numbers there.
inline const Shape drags[] = {{1, "dnd-none dnd-no-drop no-drop"}, {2, "dnd-move"}, {3, "dnd-copy copy"}, {4, "dnd-link link alias"}};
inline bool Write(X86::Application &app, const std::string &ole)
{
    namespace fs = std::filesystem;
    std::error_code error;
    const fs::path theme = fs::path(g_get_home_dir()) / ".icons/Yesterdesk", folder = theme / "cursors";
    fs::create_directories(folder, error);
    bool arrow = false;
    const auto save = [&](const char *all, const std::vector<std::vector<unsigned>> &pictures) {
        // The file of libXcursor: a header, a table, and the pictures, which
        // an animated pointer shows in turn.
        std::vector<unsigned> file_of{0x72756358u, 16, 0x10000, unsigned(pictures.size())};
        size_t at = 4 * (4 + 3 * pictures.size());
        for (const auto &picture : pictures) { file_of.insert(file_of.end(), {picture[1], picture[2], unsigned(at)}); at += 4 * picture.size(); }
        for (const auto &picture : pictures) file_of.insert(file_of.end(), picture.begin(), picture.end());
        std::istringstream names(all);
        std::string name, first;
        while (names >> name)
        {
            const fs::path file = folder / name;
            // Moved into place: a program may be reading the old one.
            const std::string fresh = file.string() + ".new";
            if (first.empty())
            {
                FILE *out = fopen(fresh.c_str(), "wb");
                if (!out) return false;
                const bool whole = fwrite(file_of.data(), sizeof file_of[0], file_of.size(), out) == file_of.size();
                if (fclose(out) || !whole) { fs::remove(fresh, error); return false; }
                fs::rename(fresh, file, error);
                first = name;
            }
            else if (fs::read_symlink(file, error) != first)
            {
                fs::remove(fresh, error);
                fs::create_symlink(first, fresh, error);
                fs::rename(fresh, file, error);
            }
        }
        return true;
    };
    const auto one = [](int w, int h, int x, int y, unsigned delay, const unsigned *argb) {
        std::vector<unsigned> picture{36, 0xfffd0002u, unsigned(w), 1, unsigned(w), unsigned(h), unsigned(std::clamp(x, 0, w - 1)), unsigned(std::clamp(y, 0, h - 1)), delay};
        picture.insert(picture.end(), argb, argb + size_t(w) * h);
        return picture;
    };
    const LinuxIcons::Program program(ole);
    for (const auto &drag : drags)
    {
        LinuxIcons::Picture picture; int x = 0, y = 0;
        if (program.Pointer(drag.id, picture, x, y) && !save(drag.names, {one(picture.w, picture.h, x, y, 0, picture.argb.data())})) return false;
    }
    for (const auto &shape : shapes)
    {
        static unsigned argb[64 * 64];
        unsigned identifier = 0, handle = 0, steps = 0, delay = 0; int w = 0, h = 0, x = 0, y = 0;
        const unsigned cursor = app.SystemCursor(shape.id);
        std::vector<std::vector<unsigned>> pictures;
        const auto add = [&] { pictures.push_back(one(w, h, x, y, delay, argb)); };
        while (pictures.size() < 256 && X86::Application::HostCursorStep(&app, cursor, unsigned(pictures.size()), steps, delay, w, h, x, y, argb, 64 * 64)) add();
        delay = 0;
        if (pictures.empty() && X86::Application::HostCursorPicture(&app, cursor, identifier, handle, w, h, x, y, argb, 64 * 64) && w > 0 && h > 0) add();
        if (pictures.empty()) continue;
        if (!save(shape.names, pictures)) return false;
        arrow |= shape.id == Win98Cursor::Arrow;
    }
    if (FILE *out = fopen((theme / "index.theme").c_str(), "w")) { fputs("[Icon Theme]\nName=Yesterdesk\nComment=The pointers of Windows\n", out); fclose(out); }
    return arrow;
}
// Qt 6 loads its pointers with libxcb-cursor, which reads the theme from the
// resources of the X server and nowhere else. The user's other lines stay.
inline void Resource(Display *display)
{
    Atom type = 0; int format = 0; unsigned long count = 0, rest = 0; unsigned char *old = nullptr;
    XGetWindowProperty(display, RootWindow(display, 0), XA_RESOURCE_MANAGER, 0, 1 << 20, False, XA_STRING, &type, &format, &count, &rest, &old);
    std::istringstream lines(old && format == 8 ? std::string(reinterpret_cast<char *>(old), count) : std::string());
    if (old) XFree(old);
    std::string text;
    for (std::string line; std::getline(lines, line);)
        if (line.rfind("Xcursor.theme:", 0)) text += line + '\n';
    text += "Xcursor.theme:\tYesterdesk\n";
    // xterm alone pastes the selection with a key; Windows' key means the clipboard.
    if (text.find("VT100.translations") == std::string::npos)
        text += "*VT100.translations:\t#override Shift <Key>Insert: insert-selection(CLIPBOARD)\\n Ctrl <Key>Insert: copy-selection(CLIPBOARD)\n";
    XChangeProperty(display, RootWindow(display, 0), XA_RESOURCE_MANAGER, XA_STRING, 8, PropModeReplace, reinterpret_cast<const unsigned char *>(text.data()), int(text.size()));
}
// The pointer over what sets none of its own: what a program does not name it
// has from the root window.
inline void Root(Display *display)
{
    Resource(display);
    const Cursor arrow = XCreateFontCursor(display, XC_left_ptr);
    XDefineCursor(display, DefaultRootWindow(display), arrow);
    XFreeCursor(display, arrow);
    // Programs that are open have the old pictures; the server knows each by
    // the name it was loaded under.
    const auto renew = [&](const char *all) {
        std::istringstream names(all);
        for (std::string name; names >> name;)
            // The program xterm gives its own the colours of its text; a black one is lost on black.
            if (name == "xterm") continue;
            else if (const Cursor fresh = XcursorLibraryLoadCursor(display, name.c_str()))
            {
                XFixesChangeCursorByName(display, fresh, name.c_str());
                XFreeCursor(display, fresh);
            }
    };
    for (const auto &shape : shapes) renew(shape.names);
    for (const auto &drag : drags) renew(drag.names);
}
// Pointer trails: the pointer is the X server's, so Windows cannot draw them. Up
// to `length` - 1 windows with the picture the pointer had there. Like the
// driver of Windows, one that rests loses the oldest every 55 ms.
class Trails
{
    std::vector<Window> shadows; // oldest first
    int last_x = 0, last_y = 0;
    bool known = false, moved = false;
    gint64 ticked = 0;
    void Drop(Display *display) { XDestroyWindow(display, shadows.front()); shadows.erase(shadows.begin()); }
    static Window Show(Display *display, int x, int y)
    {
        XFixesCursorImage *image = XFixesGetCursorImage(display);
        if (!image) return 0;
        const int w = image->width, h = image->height, screen = DefaultScreen(display);
        std::vector<XRectangle> solid;
        XImage *picture = XCreateImage(display, DefaultVisual(display, screen), unsigned(DefaultDepth(display, screen)), ZPixmap, 0, nullptr, unsigned(w), unsigned(h), 32, 0);
        if (picture) picture->data = static_cast<char *>(calloc(size_t(picture->bytes_per_line), size_t(h)));
        for (int row = 0; picture && picture->data && row < h; ++row)
            for (int column = 0; column < w; ++column)
            {
                const unsigned long pixel = image->pixels[row * w + column];
                if (!(pixel >> 24 & 255)) continue;
                XPutPixel(picture, column, row, pixel & 0xffffff);
                solid.push_back({short(column), short(row), 1, 1});
            }
        Window window = 0;
        if (!solid.empty())
        {
            XSetWindowAttributes attributes{}; attributes.override_redirect = True;
            window = XCreateWindow(display, DefaultRootWindow(display), x - image->xhot, y - image->yhot, unsigned(w), unsigned(h), 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect, &attributes);
            const Pixmap back = XCreatePixmap(display, window, unsigned(w), unsigned(h), unsigned(DefaultDepth(display, screen)));
            XPutImage(display, back, DefaultGC(display, screen), picture, 0, 0, 0, 0, unsigned(w), unsigned(h));
            XSetWindowBackgroundPixmap(display, window, back); XFreePixmap(display, back);
            XShapeCombineRectangles(display, window, ShapeBounding, 0, 0, solid.data(), int(solid.size()), ShapeSet, Unsorted);
            XShapeCombineRectangles(display, window, ShapeInput, 0, 0, nullptr, 0, ShapeSet, Unsorted);
            XMapRaised(display, window);
        }
        if (picture) XDestroyImage(picture);
        XFree(image);
        return window;
    }
public:
    void Pump(Display *display, unsigned length)
    {
        Window at = 0, over = 0; int x = 0, y = 0, u = 0, v = 0; unsigned mask = 0;
        if (length < 2 || !XQueryPointer(display, DefaultRootWindow(display), &at, &over, &x, &y, &u, &v, &mask))
        {
            while (!shadows.empty()) Drop(display);
            known = false;
            return;
        }
        if (known && (x != last_x || y != last_y))
        {
            while (shadows.size() > length - 2) Drop(display);
            if (const Window window = Show(display, last_x, last_y)) shadows.push_back(window);
            moved = true;
        }
        known = true; last_x = x; last_y = y;
        if (const gint64 now = g_get_monotonic_time(); now - ticked >= 55000)
        {
            ticked = now;
            if (!std::exchange(moved, false) && !shadows.empty()) Drop(display);
        }
    }
};
}
