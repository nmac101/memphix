// SPDX-License-Identifier: GPL-2.0-or-later
// While a language model uses the computer only the model moves the pointer and
// presses keys and buttons, and the Esc key takes the computer back. Barriers of the X server box the
// pointer in, which hold a mouse but not XWarpPointer, and what moves it
// anyway (a touch screen, another program's test events) is undone. The server
// drops the barriers even if this program dies. Keys and buttons are taken as
// global shortcuts take them, before every program and every other shortcut; a
// menu that is open still hears them. Not by a grab of a device on its own
// (XIGrabDevice): X servers of 2024 crash when such a grab ends.
#pragma once
#include <X11/Xlib.h>
#undef Status
#define Status int // a header before this one took the macro away
#include <X11/XKBlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/scrnsaver.h>
#include <X11/extensions/shape.h> // for robot.h
#undef Status
#include <X11/keysym.h>
#include <cstring>
#include <functional>
#include <glib-unix.h>
#include <utility>
namespace LinuxHold
{
inline Display *own = nullptr;
inline int extension = 0, x = 0, y = 0;
inline guint source = 0;
inline PointerBarrier box[4]{};
inline std::function<void(bool)> escape; // pressed; true: on the test device, so a program did it
inline std::function<void()> refused;    // another key or a button that reached nobody
inline bool locked = false;
// Off for the moment in which the model itself presses a key or a button.
inline void Lock(bool on)
{
    if (!own || on == locked) return;
    locked = on;
    const Window root = DefaultRootWindow(own);
    unsigned char bits[XIMaskLen(XI_LASTEVENT)]{}; XISetMask(bits, XI_KeyPress); XISetMask(bits, XI_ButtonPress);
    XIEventMask presses{XIAllMasterDevices, sizeof bits, bits};
    XIGrabModifiers any{int(XIAnyModifier), 0};
    if (on)
    {
        XIGrabKeycode(own, XIAllMasterDevices, XIAnyKeycode, root, XIGrabModeAsync, XIGrabModeAsync, False, &presses, 1, &any);
        XIGrabButton(own, XIAllMasterDevices, XIAnyButton, root, 0, XIGrabModeAsync, XIGrabModeAsync, False, &presses, 1, &any);
    }
    else
    {
        XIUngrabKeycode(own, XIAllMasterDevices, XIAnyKeycode, root, 1, &any);
        XIUngrabButton(own, XIAllMasterDevices, XIAnyButton, root, 1, &any);
    }
    XSync(own, False);
}
inline void Release()
{
    if (source) g_source_remove(std::exchange(source, 0));
    for (PointerBarrier &each : box) each = 0;
    locked = false;
    if (own) XCloseDisplay(std::exchange(own, nullptr));
}
// The pointer's place from now on.
inline void At(int to_x, int to_y)
{
    if (!own || (box[0] && to_x == x && to_y == y)) return;
    x = to_x; y = to_y;
    const Window root = DefaultRootWindow(own);
    const int wide = DisplayWidth(own, DefaultScreen(own)), high = DisplayHeight(own, DefaultScreen(own));
    for (int i = 0; i < 4; ++i)
    {
        if (box[i]) XFixesDestroyPointerBarrier(own, box[i]);
        const int line = (i < 2 ? x : y) + (i & 1);
        box[i] = i < 2 ? XFixesCreatePointerBarrier(own, root, line, 0, line, high, 0, 0, nullptr) : XFixesCreatePointerBarrier(own, root, 0, line, wide, line, 0, 0, nullptr);
    }
    XFlush(own);
}
inline gboolean Read(gint = 0, GIOCondition = G_IO_IN, gpointer = nullptr)
{
    bool pressed = false, program = false, pushed = false, lost = false;
    while (own && XPending(own))
    {
        XEvent event; XNextEvent(own, &event);
        XGenericEventCookie &cookie = event.xcookie;
        if (event.type != GenericEvent || cookie.extension != extension || !XGetEventData(own, &cookie)) continue;
        const auto *raw = static_cast<const XIRawEvent *>(cookie.data);
        if (cookie.evtype == XI_RawMotion) pushed = true;
        else if (cookie.evtype == XI_KeyPress || cookie.evtype == XI_ButtonPress)
        {
            const auto *at = static_cast<const XIDeviceEvent *>(cookie.data);
            lost |= !(at->flags & XIKeyRepeat) && (cookie.evtype == XI_ButtonPress || (at->detail != XKeysymToKeycode(own, XK_Escape) && !IsModifierKey(XkbKeycodeToKeysym(own, at->detail, 0, 0))));
        }
        else if (raw->detail == XKeysymToKeycode(own, XK_Escape))
        {
            int count = 0; XIDeviceInfo *from = XIQueryDevice(own, raw->sourceid, &count);
            pressed = true; program = from && strstr(from->name, "XTEST");
            if (from) XIFreeDeviceInfo(from);
        }
        XFreeEventData(own, &cookie);
    }
    if (pushed && box[0])
    {
        Window root, child; int now_x = x, now_y = y, in_x, in_y; unsigned mask;
        XQueryPointer(own, DefaultRootWindow(own), &root, &child, &now_x, &now_y, &in_x, &in_y, &mask);
        if (now_x != x || now_y != y) { XWarpPointer(own, 0, root, 0, 0, 0, 0, x, y); XSync(own, False); }
    }
    if (lost && refused) refused();
    if (pressed && escape) escape(program);
    return G_SOURCE_CONTINUE;
}
inline void Hold(const char *name, int from_x, int from_y)
{
    if (own) return;
    int event, error, major = 2, minor = 2, five = 5, zero = 0;
    own = XOpenDisplay(name);
    if (!own) return;
    if (!XQueryExtension(own, "XInputExtension", &extension, &event, &error) || XIQueryVersion(own, &major, &minor) != Success ||
        !XFixesQueryVersion(own, &five, &zero) || five < 5) return Release();
    unsigned char bits[XIMaskLen(XI_LASTEVENT)]{}; XISetMask(bits, XI_RawKeyPress); XISetMask(bits, XI_RawMotion);
    XIEventMask events{XIAllMasterDevices, sizeof bits, bits};
    XISelectEvents(own, DefaultRootWindow(own), &events, 1);
    source = g_unix_fd_add(ConnectionNumber(own), G_IO_IN, Read, nullptr);
    At(from_x, from_y);
    Lock(true);
}
} // namespace LinuxHold
