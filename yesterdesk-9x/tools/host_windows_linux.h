// SPDX-License-Identifier: GPL-2.0-or-later
// The windows of Windows as windows of X11 (docs/DESKTOP-SESSION.md): one on
// the root window for each of the top level, with its name, class, type and
// state, so xprop, wmctrl and a compositor find what they expect. USER still
// draws all of them into one picture and keeps their order; here each gets the
// part of it that is its own, and X covers, moves and uncovers them.
#pragma once
#include "../src/same_pixels.h"
#include "../src/user.h"
#include "../src/x86_app.h"
#include <X11/Xatom.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/shape.h>
#include <SDL.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <strings.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace LinuxWindows
{
using Rect = Gdi::RECT;
using Rects = std::vector<Rect>;
inline bool Empty(const Rect &r) { return r.left >= r.right || r.top >= r.bottom; }
inline Rect Common(const Rect &a, const Rect &b)
{
    return {std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
}
inline Rect Moved(const Rect &r, int dx, int dy) { return {r.left + dx, r.top + dy, r.right + dx, r.bottom + dy}; }
inline bool Same(const Rect &a, const Rect &b) { return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom; }
inline Rects Common(const Rects &a, const Rects &b)
{
    Rects out;
    for (const auto &p : a) for (const auto &q : b) if (const Rect r = Common(p, q); !Empty(r)) out.push_back(r);
    return out;
}
// `list` without what `away` covers.
inline Rects Without(Rects list, const Rects &away)
{
    for (const auto &c : away)
    {
        Rects left;
        for (const auto &r : list)
        {
            const Rect both = Common(r, c);
            if (Empty(both)) { left.push_back(r); continue; }
            for (const Rect &piece : {Rect{r.left, r.top, r.right, both.top}, Rect{r.left, both.bottom, r.right, r.bottom},
                                      Rect{r.left, both.top, both.left, both.bottom}, Rect{both.right, both.top, r.right, both.bottom}})
                if (!Empty(piece)) left.push_back(piece);
        }
        list = std::move(left);
    }
    return list;
}
// What differs between two pictures inside `box`, a rectangle for each run of
// rows, and the first picture becomes the second there.
inline Rects Update(uint32_t *shown, size_t shown_pitch, const uint32_t *now, size_t pitch, const Rect &box)
{
    constexpr int Band = 16;
    Rects out;
    for (int y = box.top; y < box.bottom; y += Band)
    {
        const int end = std::min<int>(y + Band, box.bottom);
        Rect r{box.right, 0, box.left, 0};
        for (int row = y; row < end; ++row)
        {
            uint32_t *a = shown + row * shown_pitch; const uint32_t *b = now + row * pitch;
            const int from = SameFromLeft(a, b, box.left, box.right);
            if (from == box.right) continue;
            const int to = SameFromRight(a, b, from, box.right);
            memcpy(a + from, b + from, size_t(to - from) * 4);
            if (!r.bottom) r.top = row;
            r.bottom = row + 1; r.left = std::min<int>(r.left, from); r.right = std::max<int>(r.right, to);
        }
        if (!r.bottom) continue;
        if (!out.empty() && out.back().bottom == r.top && out.back().left == r.left && out.back().right == r.right) out.back().bottom = r.bottom;
        else out.push_back(r);
    }
    return out;
}

// The picture as the X server shows it, in memory it shares.
struct Picture
{
    Display *display = nullptr;
    XShmSegmentInfo segment{};
    XImage *image = nullptr;
    GC gc = nullptr;
    uint32_t *Row(int y) { return reinterpret_cast<uint32_t *>(image->data + size_t(y) * size_t(image->bytes_per_line)); }
    void Free()
    {
        if (!image) return;
        XShmDetach(display, &segment); XSync(display, False);
        XDestroyImage(image); shmdt(segment.shmaddr);
        image = nullptr;
    }
    bool Fit(Display *to, int w, int h)
    {
        if (image && image->width == w && image->height == h) return true;
        Free();
        display = to;
        const int screen = DefaultScreen(display);
        if (!XShmQueryExtension(display)) return false;
        XImage *made = XShmCreateImage(display, DefaultVisual(display, screen), unsigned(DefaultDepth(display, screen)), ZPixmap, nullptr, &segment, unsigned(w), unsigned(h));
        if (!made) return false;
        const auto fail = [&] { XFree(made); return false; };
        if (made->bits_per_pixel != 32 || made->red_mask != 0xff0000 || made->byte_order != LSBFirst) return fail();
        segment.shmid = shmget(IPC_PRIVATE, size_t(made->bytes_per_line) * size_t(h), IPC_CREAT | 0600);
        if (segment.shmid < 0) return fail();
        void *memory = shmat(segment.shmid, nullptr, 0);
        const bool there = memory != reinterpret_cast<void *>(-1);
        if (there)
        {
            segment.shmaddr = made->data = static_cast<char *>(memory);
            XShmAttach(display, &segment); XSync(display, False);
        }
        shmctl(segment.shmid, IPC_RMID, nullptr); // it goes with the last of us two
        if (!there) return fail();
        if (!gc) gc = XCreateGC(display, DefaultRootWindow(display), 0, nullptr);
        XSetGraphicsExposures(display, gc, False);
        image = made;
        return true;
    }
};

struct Pane
{
    Window window = 0;
    unsigned hwnd = 0;
    bool foreign = false;  // the frame of a Linux window: whoever made it takes it away
    bool managed = false;  // with a title bar or a button of the taskbar, not a menu
    bool shown = false, shaped = false, named = false;
    Rect place{};          // on the screen of Windows
    Rects visible;         // what of it is seen, as last painted
    std::string title;
    unsigned style = 0, extended = 0, owner = 0, icon_tries = 0;
    std::vector<unsigned long> state;
};

class Screen
{
    Display *display = nullptr;
    unsigned long root = 0, shell = 0, canvas = 0;
    Picture picture;
    std::map<unsigned, Pane> panes;            // by the handle in Windows
    std::map<unsigned long, unsigned> handles; // and that by the window of X
    Rects ground;                              // what the canvas shows: the desktop itself
    std::vector<unsigned long> order;          // front to back, as told to X
    std::vector<unsigned long> listed, stacked;
    Cursor pointer = 0;
    unsigned geometry = 0, front = 0;
    enum { Unknown, Canvas, Windows } shows = Unknown;
    bool unsent = false, due = true;
    static constexpr unsigned Outline = ~0u;   // of a drag without the contents, as a window of its own
    static constexpr unsigned Flying = ~1u;    // the caption of a window that is minimized or restored, too
    static bool Drawing(unsigned hwnd) { return hwnd >= Flying; }

    Atom Name(const char *name) { return XInternAtom(display, name, False); }
    void Set(unsigned long window, const char *name, Atom type, const std::vector<unsigned long> &values)
    {
        XChangeProperty(display, window, Name(name), type, 32, PropModeReplace, reinterpret_cast<const unsigned char *>(values.data()), int(values.size()));
    }
    void SetText(unsigned long window, const char *name, const std::string &text)
    {
        XChangeProperty(display, window, Name(name), Name("UTF8_STRING"), 8, PropModeReplace, reinterpret_cast<const unsigned char *>(text.data()), int(text.size()));
    }
    static std::string Class(unsigned hwnd)
    {
        char name[64] = {};
        User::GetClassName(hwnd, name, sizeof name);
        return name;
    }
    static const char *Kind(const Pane &p, const std::string &name)
    {
        static constexpr const char *kinds[][2] = {
            {"#32768", "POPUP_MENU"}, {"BaseBar", "POPUP_MENU"}, {"ComboLBox", "COMBO"}, {"tooltips_class32", "TOOLTIP"}, {"Shell_TrayWnd", "DOCK"}};
        for (const auto &kind : kinds) if (!strcasecmp(name.c_str(), kind[0])) return kind[1];
        if (p.extended & 0x80u) return "UTILITY"; // WS_EX_TOOLWINDOW
        return p.owner ? "DIALOG" : "NORMAL";
    }
    // Its program: what the class of the window is made of, and its icon.
    void Identify(Pane &p)
    {
        unsigned process = 0; char program[256] = {}; int w = 0, h = 0;
        static unsigned argb[128 * 128];
        // The icon may take the program a few turns.
        if (!X86::Application::HostWindowProgram(p.hwnd, process, program, sizeof program, w, h, argb, 128 * 128) && ++p.icon_tries < 16) return;
        p.named = true;
        std::string name = program;
        if (const size_t slash = name.find_last_of('\\'); slash != std::string::npos) name.erase(0, slash + 1);
        if (const size_t dot = name.find_last_of('.'); dot != std::string::npos) name.erase(dot);
        for (char &c : name) if (c >= 'A' && c <= 'Z') c += 32;
        if (name.empty()) name = "windows";
        std::string large = name;
        if (large[0] >= 'a' && large[0] <= 'z') large[0] -= 32;
        XClassHint hint{name.data(), large.data()};
        XSetClassHint(display, p.window, &hint);
        if (w <= 0 || h <= 0) return;
        std::vector<unsigned long> icon{static_cast<unsigned long>(w), static_cast<unsigned long>(h)};
        icon.insert(icon.end(), argb, argb + size_t(w) * h);
        Set(p.window, "_NET_WM_ICON", XA_CARDINAL, icon);
    }
    void Entitle(Pane &p)
    {
        char text[256] = {};
        User::GetWindowText(p.hwnd, text, sizeof text);
        if (p.title == text) return;
        p.title = text;
        const std::string wide = Utf8 ? Utf8(p.title) : p.title;
        SetText(p.window, "_NET_WM_NAME", wide); SetText(p.window, "WM_NAME", wide);
    }
    Pane &Make(unsigned hwnd)
    {
        Pane &p = panes[hwnd];
        p.hwnd = hwnd;
        if (!Drawing(hwnd))
        {
            p.style = User::Style(hwnd); p.extended = User::ExtendedStyle(hwnd); p.owner = User::Owner(hwnd);
            p.managed = (p.style & 0xc00000u) == 0xc00000u || (p.extended & 0x40000u);
        }
        if (const unsigned long frame = Drawing(hwnd) ? 0 : Frame(hwnd))
        {
            p.window = frame; p.foreign = p.named = true; p.managed = false;
            // Its shape and its events: the edges and the title bar are Windows'.
            XSelectInput(display, frame, SubstructureRedirectMask | SubstructureNotifyMask | ExposureMask | Events);
        }
        else
        {
            const std::string name = Drawing(hwnd) ? "" : Class(hwnd);
            XSetWindowAttributes with{};
            with.override_redirect = !p.managed && name != "Shell_TrayWnd";
            with.bit_gravity = NorthWestGravity;
            with.event_mask = ExposureMask | Events | (p.managed ? KeyPressMask | KeyReleaseMask : 0);
            with.cursor = pointer;
            p.window = XCreateWindow(display, root, 0, 0, 1, 1, 0, CopyFromParent, InputOutput, CopyFromParent,
                                     CWOverrideRedirect | CWBitGravity | CWEventMask | CWCursor, &with);
            if (Drawing(hwnd)) XShapeCombineRectangles(display, p.window, ShapeInput, 0, 0, nullptr, 0, ShapeSet, Unsorted);
            else
            {
                char host[256] = {};
                gethostname(host, sizeof host - 1);
                XChangeProperty(display, p.window, XA_WM_CLIENT_MACHINE, XA_STRING, 8, PropModeReplace, reinterpret_cast<const unsigned char *>(host), int(strlen(host)));
                Set(p.window, "_NET_WM_PID", XA_CARDINAL, {static_cast<unsigned long>(getpid())});
                Set(p.window, "_NET_WM_WINDOW_TYPE", XA_ATOM, {Name((std::string("_NET_WM_WINDOW_TYPE_") + Kind(p, name)).c_str())});
                Set(p.window, "_NET_WM_DESKTOP", XA_CARDINAL, {0});
                Set(p.window, "_NET_FRAME_EXTENTS", XA_CARDINAL, {0, 0, 0, 0});
                Set(p.window, "WM_PROTOCOLS", XA_ATOM, {Name("WM_DELETE_WINDOW")});
                Set(p.window, "XdndAware", XA_ATOM, {5});
                p.title = "\1"; Entitle(p); // also an empty one is told
                Identify(p);
                if (const auto over = panes.find(p.owner); p.owner && over != panes.end()) XSetTransientForHint(display, p.window, over->second.window);
                if (Before) Before(name, p.window);
            }
        }
        handles[p.window] = hwnd;
        if (p.foreign && pointer) XDefineCursor(display, p.window, pointer);
        return p;
    }
    void Hide(Pane &p)
    {
        if (p.shown) XUnmapWindow(display, p.window);
        p.shown = false; p.visible.clear();
    }
    static Rects Ask(unsigned (*ask)(User::HWND, Rect *, unsigned), unsigned hwnd)
    {
        static Rects all(256);
        unsigned count = ask(hwnd, all.data(), unsigned(all.size()));
        if (count > all.size()) { all.resize(count); count = ask(hwnd, all.data(), count); }
        return Rects(all.begin(), all.begin() + count);
    }
    // One part of the picture to the window whose it is.
    void Put(unsigned long window, const Rect &place, const Rects &visible, const Rect &part)
    {
        for (const auto &v : visible)
            if (const Rect r = Common(v, part); !Empty(r))
            {
                XShmPutImage(display, window, picture.gc, picture.image, r.left, r.top, r.left - place.left, r.top - place.top,
                             unsigned(r.right - r.left), unsigned(r.bottom - r.top), False);
                unsent = true;
            }
    }
    void Fill(unsigned long window, const Rect &place, const Rects &fresh, const uint32_t *now, int w)
    {
        for (const auto &r : fresh)
        {
            for (int y = r.top; y < r.bottom; ++y) memcpy(picture.Row(y) + r.left, now + size_t(y) * w + r.left, size_t(r.right - r.left) * 4);
            Put(window, place, {r}, r);
        }
    }
    void Restack(const std::vector<unsigned long> &now)
    {
        if (now == order) return;
        // The first goes where the first one was: the menus of Linux programs stay in front.
        if (now[0] != (order.empty() ? 0 : order[0]))
        {
            XWindowChanges change{}; change.stack_mode = 0; // Above, a name SDL's users undefine
            const bool there = !order.empty() && std::find(now.begin(), now.end(), order[0]) != now.end();
            change.sibling = there ? order[0] : 0;
            XConfigureWindow(display, now[0], CWStackMode | (there ? CWSibling : 0), &change);
        }
        order = now;
        XRestackWindows(display, order.data(), int(order.size()));
    }
    // Every window where Windows has it. `redo` is what the picture and the
    // screen may differ in afterwards.
    void Arrange(const SDL_Rect &area, const uint32_t *now, Rect &redo)
    {
        const int w = area.w, h = area.h;
        const Rects screen{{0, 0, w, h}};
        struct Step { Pane *pane; Rects fresh, known; std::vector<uint32_t> old; Rect from; bool first; };
        std::vector<Step> steps;
        std::vector<unsigned long> stack;
        if (above) stack.push_back(above);
        std::vector<unsigned> seen;
        const auto place = [&](unsigned hwnd, const Rect &at, Rects visible, const Rects &shape)
        {
            const auto was = panes.find(hwnd);
            Pane &p = was != panes.end() ? was->second : Make(hwnd);
            seen.push_back(hwnd);
            Step s{&p, {}, {}, {}, p.place, !p.shown};
            const int dx = at.left - p.place.left, dy = at.top - p.place.top;
            for (const auto &r : p.visible) if (const Rect m = Common(Common(Moved(r, dx, dy), at), screen[0]); !Empty(m)) s.known.push_back(m);
            s.known = Common(s.known, visible);
            s.fresh = Without(visible, s.known);
            if ((dx || dy) && !s.known.empty())
            {
                const int wide = s.from.right - s.from.left;
                s.old.resize(size_t(wide) * size_t(s.from.bottom - s.from.top));
                const Rect r = Common(s.from, screen[0]);
                for (int y = r.top; y < r.bottom; ++y)
                    memcpy(s.old.data() + size_t(y - s.from.top) * wide + (r.left - s.from.left), picture.Row(y) + r.left, size_t(r.right - r.left) * 4);
            }
            // A shape only for what is none of a plain window.
            const bool plain = shape.size() == 1 && Same(shape[0], at);
            if (!plain)
            {
                std::vector<XRectangle> cut;
                for (const auto &r : shape)
                    cut.push_back({short(r.left - at.left), short(r.top - at.top), static_cast<unsigned short>(r.right - r.left), static_cast<unsigned short>(r.bottom - r.top)});
                XShapeCombineRectangles(display, p.window, ShapeBounding, 0, 0, cut.data(), int(cut.size()), ShapeSet, Unsorted);
            }
            else if (p.shaped) XShapeCombineMask(display, p.window, ShapeBounding, 0, 0, 0, ShapeSet);
            p.shaped = !plain;
            if (!p.shown || !Same(p.place, at))
                XMoveResizeWindow(display, p.window, area.x + at.left, area.y + at.top, unsigned(at.right - at.left), unsigned(at.bottom - at.top));
            p.place = at; p.visible = std::move(visible);
            stack.push_back(p.window);
            steps.push_back(std::move(s));
        };
        Rect line{}; int cx = 0, cy = 0;
        if (User::FlyingCaption(&line)) place(Flying, line, Common({line}, screen), {line});
        if (User::DragOutline(&line, &cx, &cy))
        {
            const Rects edges = Without({line}, {{line.left + cx, line.top + cy, line.right - cx, line.bottom - cy}});
            place(Outline, line, Common(edges, screen), edges);
        }
        for (unsigned hwnd = User::GetTopWindow(0); hwnd; hwnd = User::GetWindow(hwnd, 2))
        {
            Rect at{};
            if (!User::IsVisible(hwnd) || (User::Style(hwnd) & 0x20000000u) || !User::GetWindowRect(hwnd, &at) || Empty(at)) continue;
            const std::string name = Class(hwnd);
            if (name == "Progman") continue;
            // Without a frame its Linux window has just gone.
            if (name == "YesterdeskProxy" && !Frame(hwnd)) continue;
            if (name == "YesterdeskProxy" && Whole(hwnd))
            {
                // It has the screen for itself (Desktop::Follow), over the taskbar and all that stays on top.
                stack.insert(stack.begin(), Frame(hwnd));
                if (const auto p = panes.find(hwnd); p != panes.end()) p->second.visible.clear(), p->second.place = {}, seen.push_back(hwnd);
                continue;
            }
            place(hwnd, at, Common(Ask(User::WindowVisibleRects, hwnd), screen), Ask(User::WindowShapeRects, hwnd));
        }
        for (auto p = panes.begin(); p != panes.end();)
        {
            if (std::find(seen.begin(), seen.end(), p->first) != seen.end()) { ++p; continue; }
            const bool gone = !Drawing(p->first) && !User::IsWindow(p->first);
            if (!gone || !p->second.foreign) Hide(p->second);
            if (gone && !p->second.foreign) XDestroyWindow(display, p->second.window);
            if (gone) { handles.erase(p->second.window); p = panes.erase(p); }
            else ++p;
        }
        stack.push_back(shell);
        Restack(stack);
        for (auto &s : steps) if (s.first) { XMapWindow(display, s.pane->window); s.pane->shown = true; }
        // What went along with its window shows there what it did before.
        for (const auto &s : steps)
        {
            if (s.old.empty()) continue;
            const int wide = s.from.right - s.from.left, dx = s.pane->place.left - s.from.left, dy = s.pane->place.top - s.from.top;
            for (const auto &r : s.known)
            {
                for (int y = r.top; y < r.bottom; ++y)
                    memcpy(picture.Row(y) + r.left, s.old.data() + size_t(y - dy - s.from.top) * wide + (r.left - dx - s.from.left), size_t(r.right - r.left) * 4);
                redo = Empty(redo) ? r : Rect{std::min(redo.left, r.left), std::min(redo.top, r.top), std::max(redo.right, r.right), std::max(redo.bottom, r.bottom)};
            }
        }
        // The canvas has what no window has.
        Rects desktop = screen;
        for (const auto &s : steps) desktop = Without(std::move(desktop), s.pane->visible);
        Fill(canvas, screen[0], Without(desktop, ground), now, w);
        ground = std::move(desktop);
        for (const auto &s : steps) Fill(s.pane->window, s.pane->place, s.fresh, now, w);
    }
    static constexpr long Events = ButtonPressMask | ButtonReleaseMask | PointerMotionMask;
public:
    std::function<unsigned long(unsigned)> Frame;  // of a Linux window, by its proxy
    std::function<bool(unsigned)> Whole;           // that one covers the screen
    std::function<std::string(const std::string &)> Utf8;
    std::function<void(const std::string &, unsigned long)> Before; // a new window, by its class, not on the screen yet
    unsigned long above = 0;                       // the menu bar, which nothing covers
    void Start(Display *on, unsigned long the_shell, unsigned long the_canvas)
    {
        display = on; root = DefaultRootWindow(on); shell = the_shell; canvas = the_canvas;
        XSelectInput(display, canvas, ExposureMask);
        Set(shell, "_NET_WM_WINDOW_TYPE", XA_ATOM, {Name("_NET_WM_WINDOW_TYPE_DESKTOP")});
    }
    bool Active() const { return shows == Windows; }
    // Whether a window moved since the last picture.
    bool Due() { return due |= User::HostGeometryChanged(geometry); }
    void Again() { due = true; }
    // The place of the screen changed, and the canvas with it.
    void Reset() { shows = Unknown; due = true; }
    bool changed = false; // for Describe
    // False when this display cannot do it: the canvas has to show all of it.
    bool Show(const uint32_t *pixels, const SDL_Rect &area, Rect touched)
    {
        // The server may still read what is about to change.
        if (std::exchange(unsent, false)) XSync(display, False);
        if (!picture.Fit(display, area.w, area.h)) return false;
        const Rect all{0, 0, area.w, area.h};
        touched = Common(touched, all);
        bool moved = Due();
        due = false;
        if (shows != Windows)
        {
            shows = Windows; moved = true;
            ground.clear(); order.clear();
            for (auto &[hwnd, p] : panes) p.visible.clear();
        }
        Rect redo{};
        if (moved) { Arrange(area, pixels, redo); changed = true; }
        for (const Rect &box : {touched, redo})
            if (!Empty(box))
                for (const auto &r : Update(picture.Row(0), size_t(picture.image->bytes_per_line) / 4, pixels, size_t(area.w), box))
                {
                    Put(canvas, all, ground, r);
                    for (const auto &[hwnd, p] : panes) if (p.shown) Put(p.window, p.place, p.visible, r);
                }
        XFlush(display);
        return true;
    }
    // A game, MS-DOS or a crash has the whole screen, on the canvas.
    void Leave()
    {
        if (shows == Canvas) return;
        shows = Canvas;
        XRaiseWindow(display, shell);
    }
    void Exposed(const XExposeEvent &event)
    {
        if (!Active() || !picture.image) return;
        const auto at = handles.find(event.window);
        const Rect place = at == handles.end() ? Rect{0, 0, picture.image->width, picture.image->height} : panes[at->second].place;
        if (at == handles.end() && event.window != canvas) return;
        const Rect part = Moved({event.x, event.y, event.x + event.width, event.y + event.height}, place.left, place.top);
        Put(event.window, place, at == handles.end() ? ground : panes[at->second].visible, part);
    }
    Pane *Of(unsigned long window)
    {
        const auto at = handles.find(window);
        return at == handles.end() ? nullptr : &panes[at->second];
    }
    Pane *Find(unsigned hwnd)
    {
        const auto at = panes.find(hwnd);
        return at == panes.end() ? nullptr : &at->second;
    }
    // The frame of a Linux window goes.
    void Forget(unsigned long frame)
    {
        const auto at = handles.find(frame);
        if (at == handles.end()) return;
        panes.erase(at->second); handles.erase(at);
        order.erase(std::remove(order.begin(), order.end(), frame), order.end());
        due = true;
    }
    void Point(bool shown, int w, int h, int hot_x, int hot_y, const unsigned *argb)
    {
        XcursorImage *image = XcursorImageCreate(shown ? w : 1, shown ? h : 1);
        if (!image) return;
        image->xhot = XcursorDim(shown ? std::clamp(hot_x, 0, w - 1) : 0); image->yhot = XcursorDim(shown ? std::clamp(hot_y, 0, h - 1) : 0);
        if (shown) std::copy_n(argb, size_t(w) * h, image->pixels); else image->pixels[0] = 0;
        const Cursor before = pointer;
        pointer = XcursorImageLoadCursor(display, image);
        XcursorImageDestroy(image);
        for (const auto &[hwnd, p] : panes) XDefineCursor(display, p.window, pointer);
        if (before) XFreeCursor(display, before);
        XFlush(display);
    }
    // The windows that are open and not minimized, with their titles, front to back.
    std::vector<std::pair<unsigned long, std::string>> Open() const
    {
        std::vector<std::pair<unsigned long, std::string>> out;
        for (unsigned hwnd = User::GetTopWindow(0); hwnd; hwnd = User::GetWindow(hwnd, 2))
        {
            const auto at = panes.find(hwnd);
            char text[256] = {};
            if (at == panes.end() || !at->second.shown || (User::Style(hwnd) & 0x20c00000u) != 0x00c00000u || !User::IsVisible(hwnd)) continue;
            if (User::GetWindowText(hwnd, text, sizeof text)) out.emplace_back(at->second.window, text);
        }
        return out;
    }
    // Titles and states, and the lists of the root window: `linux_clients` with
    // the proxy of each.
    void Describe(unsigned foreground, bool look, const std::vector<std::pair<unsigned long, unsigned>> &linux_clients)
    {
        // A minimized window stays in the lists: one that starts so has its window for that.
        if (Active())
            for (unsigned hwnd = User::GetTopWindow(0); look && hwnd; hwnd = User::GetWindow(hwnd, 2))
                if ((User::Style(hwnd) & 0x30c00000u) == 0x30c00000u && !panes.count(hwnd) && !Frame(hwnd) && Class(hwnd) != "YesterdeskProxy") Make(hwnd);
        for (auto &[hwnd, p] : panes)
        {
            if (Drawing(hwnd) || p.foreign) continue;
            if (look) { Entitle(p); if (!p.named) Identify(p); }
            const unsigned style = User::Style(hwnd), extended = User::ExtendedStyle(hwnd);
            std::vector<unsigned long> state;
            const auto add = [&](const char *name) { state.push_back(Name((std::string("_NET_WM_STATE_") + name).c_str())); };
            const bool visible = User::IsVisible(hwnd), minimized = style & 0x20000000u;
            if (minimized) add("HIDDEN");
            if (style & 0x01000000u) add("MAXIMIZED_VERT"), add("MAXIMIZED_HORZ");
            if (extended & 8u) add("ABOVE");
            if (!p.managed || p.owner || (extended & 0x80u)) add("SKIP_TASKBAR");
            if (hwnd == foreground) add("FOCUSED");
            state.push_back(visible ? minimized ? IconicState : NormalState : WithdrawnState); // told as WM_STATE
            if (state == p.state) continue;
            p.state = state; p.style = style;
            const unsigned long now = state.back();
            state.pop_back();
            Set(p.window, "_NET_WM_STATE", XA_ATOM, state);
            if (p.managed) Set(p.window, "WM_STATE", Name("WM_STATE"), {now, 0});
        }
        std::vector<unsigned long> all, stack;
        for (const auto &[hwnd, p] : panes) if (p.managed && !p.foreign && !p.state.empty() && p.state.back() != WithdrawnState) all.push_back(p.window);
        for (const auto &[client, proxy] : linux_clients) all.push_back(client);
        // Bottom to top; the minimized first.
        for (auto at = order.rbegin(); at != order.rend(); ++at)
        {
            unsigned long window = *at;
            if (const Pane *p = Of(window); p && p->foreign)
                for (const auto &[client, proxy] : linux_clients) if (proxy == p->hwnd) window = client;
            if (std::find(all.begin(), all.end(), window) != all.end()) stack.push_back(window);
        }
        for (const auto window : all) if (std::find(stack.begin(), stack.end(), window) == stack.end()) stack.insert(stack.begin(), window);
        if (all != listed) Set(root, "_NET_CLIENT_LIST", XA_WINDOW, listed = all);
        if (stack != stacked) Set(root, "_NET_CLIENT_LIST_STACKING", XA_WINDOW, stacked = stack);
    }
};
} // namespace LinuxWindows
