// SPDX-License-Identifier: GPL-2.0-or-later
// The first monitor in a mode of the time of DOS, for Setup and for MS-DOS mode
// (docs/DESKTOP-SESSION.md), and back in its usual one afterwards.
#pragma once
#define Status int // Xlib's macro, which another header takes away again
#include <X11/extensions/Xrandr.h>
#undef Status
#include <gdk/gdkx.h>
#include <cmath>
#include <utility>
class MonitorMode
{
    RRCrtc screen = 0; RROutput output = 0; RRMode usual = 0, current = 0;
    int asked_w = 0, asked_h = 0;
    // shortcut: a crash leaves the monitor in this mode until the X server
    // ends, a watching process if that ever happens.
    bool Switch(RRMode mode)
    {
        Display *display = gdk_x11_get_default_xdisplay();
        gdk_x11_display_error_trap_push(gdk_display_get_default());
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        XRRCrtcInfo *now = all ? XRRGetCrtcInfo(display, all, screen) : nullptr;
        const bool done = now && XRRSetCrtcConfig(display, all, screen, CurrentTime, now->x, now->y, mode, now->rotation, now->outputs, now->noutput) == RRSetConfigSuccess;
        if (now) XRRFreeCrtcInfo(now);
        if (all) XRRFreeScreenResources(all);
        XSync(display, False);
        if (gdk_x11_display_error_trap_pop(gdk_display_get_default()) || !done) return false;
        current = mode;
        return true;
    }
public:
    MonitorMode() = default;
    MonitorMode(const MonitorMode &) = delete;
    ~MonitorMode() { Restore(); }
    bool Changed() const { return current != usual; }
    void Restore() { if (Changed()) Switch(usual); asked_w = asked_h = 0; }
    // True when it is in a new mode: its size, else 640x480, and its place.
    bool Set(int &w, int &h, int &x, int &y)
    {
        if (w == asked_w && h == asked_h) return false;
        asked_w = w; asked_h = h;
        Display *display = gdk_x11_get_default_xdisplay();
        gdk_x11_display_error_trap_push(gdk_display_get_default());
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        for (int i = 0; all && !screen && i < all->noutput; ++i)
        {
            // The first monitor, or the primary one: that is where Windows will be.
            const RROutput primary = XRRGetOutputPrimary(display, DefaultRootWindow(display)), candidate = primary ? primary : all->outputs[i];
            XRROutputInfo *info = XRRGetOutputInfo(display, all, candidate);
            if (info && info->crtc) { screen = info->crtc; output = candidate; }
            if (info) XRRFreeOutputInfo(info);
        }
        XRRCrtcInfo *now = screen ? XRRGetCrtcInfo(display, all, screen) : nullptr;
        XRROutputInfo *info = screen ? XRRGetOutputInfo(display, all, output) : nullptr;
        // The one nearest to 60 Hz of the size, else of 640x480.
        RRMode found = 0; int found_w = 0, found_h = 0; double off = 1e9;
        for (const auto &[wide, high] : {std::pair{w, h}, {640, 480}})
            for (int i = 0; !(found && found_w != wide) && now && info && now->noutput == 1 && i < info->nmode; ++i)
                for (int k = 0; k < all->nmode; ++k)
                {
                    const XRRModeInfo &mode = all->modes[k];
                    if (mode.id != info->modes[i] || int(mode.width) != wide || int(mode.height) != high) continue;
                    const double hertz = mode.hTotal && mode.vTotal ? double(mode.dotClock) / mode.hTotal / mode.vTotal : 60;
                    if (std::abs(hertz - 60) < off) { found = mode.id; found_w = wide; found_h = high; off = std::abs(hertz - 60); }
                }
        if (now) { x = now->x; y = now->y; }
        if (now && !usual) usual = current = now->mode;
        if (now) XRRFreeCrtcInfo(now);
        if (info) XRRFreeOutputInfo(info);
        if (all) XRRFreeScreenResources(all);
        gdk_x11_display_error_trap_pop_ignored(gdk_display_get_default());
        if (!found || (found != current && !Switch(found))) return false;
        w = found_w; h = found_h;
        return true;
    }
};
