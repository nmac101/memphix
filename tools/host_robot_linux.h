// SPDX-License-Identifier: GPL-2.0-or-later
// A second pointer with a robot at its corner: it shows where a program that
// drives the session (host_automation_linux.h) clicks and types. The real
// pointer stays where it is, and clicks go through this one.
#pragma once
#include <X11/Xlib.h>
#include <X11/extensions/shape.h>
#include <algorithm>
#include <functional>
#include <glib.h>
#include <string>
#include <utility>

namespace LinuxRobot
{
// Drawn for Memphix, in the 16 colours of Windows; '.' is see-through.
inline constexpr const char *Face[16] = {
    ".......KK.......",
    "......KRRK......",
    ".......KK.......",
    "..KKKKKKKKKKKK..",
    "..KWWWWWWWWWDK..",
    "..KWLLLLLLLLDK..",
    ".KKWLCCLLCCLDKK.",
    "KLKWLCBLLCBLDKLK",
    "KLKWLBBLLBBLDKLK",
    ".KKWLLLLLLLLDKK.",
    "..KWLKKKKKKLDK..",
    "..KWLKWWWWKLDK..",
    "..KWLKKKKKKLDK..",
    "..KDDDDDDDDDDK..",
    "..KKKKKKKKKKKK..",
    "................"};
inline constexpr const char *Arrow[19] = {
    "K...........", "KK..........", "KWK.........", "KWWK........", "KWWWK.......", "KWWWWK......", "KWWWWWK.....",
    "KWWWWWWK....", "KWWWWWWWK...", "KWWWWWWWWK..", "KWWWWWKKKKK.", "KWWKWWK.....", "KWK.KWWK....", "KK..KWWK....",
    "K....KWWK...", ".....KWWK...", "......KWWK..", "......KWWK..", ".......KK..."};
constexpr int Tip = 12, Wide = Tip + 20, High = Tip + 19; // the window, and where the point of the arrow is in it
constexpr unsigned Step = 16, Glide = 300, Click = 250; // milliseconds
inline unsigned Colour(char c)
{
    return c == 'W' ? 0xffffff : c == 'L' ? 0xc0c0c0 : c == 'D' ? 0x808080 : c == 'R' ? 0xff0000 : c == 'C' ? 0x00ffff : c == 'B' ? 0x000080 : 0;
}
inline char Pixel(int x, int y, bool click)
{
    if (x >= Tip && x < Tip + 12 && y >= Tip && y < Tip + 19) if (const char c = Arrow[y - Tip][x - Tip]; c != '.') return c;
    if (x >= Wide - 16 && y < 16) return Face[y][x - (Wide - 16)];
    // A click: a line to the left, one up and one between them, a little off the point.
    const int left = Tip - x, up = Tip - y;
    const auto line = [](int away) { return away > 4 && away <= 10; };
    if (click && ((!up && line(left)) || (!left && line(up)) || (left == up && line(left)))) return 'K';
    return '.';
}
inline Display *display = nullptr;
inline Window window = 0;
inline double at_x, at_y, from_x, from_y;
inline int to_x, to_y, frame = -1;
inline guint timer = 0;
inline gint64 began = 0;
inline bool clicks = false;
inline std::function<void()> sound, arrived;

inline void Draw(int now)
{
    if (now == frame) return;
    frame = now;
    const int screen = DefaultScreen(display);
    const Pixmap picture = XCreatePixmap(display, window, Wide, High, unsigned(DefaultDepth(display, screen)));
    const GC gc = XCreateGC(display, picture, 0, nullptr);
    XRectangle cut[Wide * High]; int count = 0;
    for (int y = 0; y < High; ++y)
        for (int x = 0; x < Wide; ++x)
            if (const char c = Pixel(x, y, now); c != '.')
            {
                XSetForeground(display, gc, Colour(c)); XDrawPoint(display, picture, gc, x, y);
                cut[count++] = {short(x), short(y), 1, 1};
            }
    XSetWindowBackgroundPixmap(display, window, picture);
    XShapeCombineRectangles(display, window, ShapeBounding, 0, 0, cut, count, ShapeSet, YXSorted);
    XClearWindow(display, window);
    XFreeGC(display, gc); XFreePixmap(display, picture);
}
inline void Place() { XMoveWindow(display, window, int(at_x) - Tip, int(at_y) - Tip); XRaiseWindow(display, window); XFlush(display); }
inline gboolean Tick(gpointer)
{
    const unsigned passed = unsigned((g_get_monotonic_time() - began) / 1000);
    if (arrived)
    {
        // Slower near both ends.
        const double part = std::min(1.0, double(passed) / Glide), eased = part * part * (3 - 2 * part);
        at_x = from_x + (to_x - from_x) * eased; at_y = from_y + (to_y - from_y) * eased;
        Place();
        if (part < 1) return G_SOURCE_CONTINUE;
        began = g_get_monotonic_time();
        if (clicks) { Draw(1); XFlush(display); if (sound) sound(); }
        std::exchange(arrived, nullptr)();
        if (clicks) return G_SOURCE_CONTINUE;
    }
    else if (passed < Click) return G_SOURCE_CONTINUE;
    Draw(0); XFlush(display); timer = 0;
    return G_SOURCE_REMOVE;
}
inline void Hide()
{
    if (timer) g_source_remove(std::exchange(timer, 0));
    if (window) { XDestroyWindow(display, window); XFlush(display); }
    window = 0;
    if (arrived) std::exchange(arrived, nullptr)();
}
inline void Show()
{
    if (!display || window) return;
    const int screen = DefaultScreen(display);
    at_x = DisplayWidth(display, screen) / 2; at_y = DisplayHeight(display, screen) / 2;
    XSetWindowAttributes with{}; with.override_redirect = True; with.event_mask = VisibilityChangeMask;
    window = XCreateWindow(display, DefaultRootWindow(display), int(at_x) - Tip, int(at_y) - Tip, Wide, High, 0, CopyFromParent, InputOutput, CopyFromParent,
                           CWOverrideRedirect | CWEventMask, &with);
    XStoreName(display, window, "Memphix robot");
    XShapeCombineRectangles(display, window, ShapeInput, 0, 0, nullptr, 0, ShapeSet, Unsorted);
    frame = -1; Draw(0);
    XMapRaised(display, window); XFlush(display);
}
// Goes to a place of the screen, and there does what it came for.
inline void Go(int x, int y, bool click, std::function<void()> then)
{
    if (!window) return then();
    if (timer) g_source_remove(std::exchange(timer, 0));
    if (arrived) std::exchange(arrived, nullptr)(); // two callers at once: neither is held up
    Draw(0);
    from_x = at_x; from_y = at_y; to_x = x; to_y = y; clicks = click; arrived = std::move(then); began = g_get_monotonic_time();
    timer = g_timeout_add(Step, Tick, nullptr);
}
}
