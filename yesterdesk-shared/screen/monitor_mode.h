// SPDX-License-Identifier: GPL-2.0-or-later
// The first monitor in another mode for a while: that of DOS for Setup, MS-DOS
// mode and the stop screen, that of a program of Windows (docs/DESKTOP-SESSION.md); then in its usual one.
#pragma once
#define Status int // Xlib's macro, which another header takes away again
#include <X11/extensions/Xrandr.h>
#undef Status
#include <gdk/gdkx.h>
#include <algorithm>
#include <cmath>
#include <utility>
class MonitorMode
{
    RRCrtc screen = 0; RROutput output = 0; RRMode usual = 0, current = 0;
    int asked_w = 0, asked_h = 0;
    unsigned grown_w = 0, grown_h = 0; // the size of the screen of X before a larger mode
    // shortcut: a crash leaves the monitor in this mode until the X server
    // ends, a watching process if that ever happens.
    bool Switch(RRMode mode)
    {
        Display *display = gdk_x11_get_default_xdisplay();
        gdk_x11_display_error_trap_push(gdk_display_get_default());
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        XRRCrtcInfo *now = all ? XRRGetCrtcInfo(display, all, screen) : nullptr;
        const auto resize = [&](unsigned w, unsigned h) { XRRSetScreenSize(display, DefaultRootWindow(display), int(w), int(h), int(w * 254 / 960), int(h * 254 / 960)); };
        for (int k = 0; now && k < all->nmode; ++k)
        {
            if (all->modes[k].id != mode) continue;
            Window root = 0; int x = 0, y = 0; unsigned w = 0, h = 0, border = 0, depth = 0;
            XGetGeometry(display, DefaultRootWindow(display), &root, &x, &y, &w, &h, &border, &depth);
            const unsigned need_w = std::max(w, unsigned(now->x) + all->modes[k].width), need_h = std::max(h, unsigned(now->y) + all->modes[k].height);
            if (need_w == w && need_h == h) continue;
            if (!grown_w) grown_w = w, grown_h = h;
            resize(need_w, need_h);
        }
        const bool done = now && XRRSetCrtcConfig(display, all, screen, CurrentTime, now->x, now->y, mode, now->rotation, now->outputs, now->noutput) == RRSetConfigSuccess;
        if (grown_w && (mode == usual || !done)) { resize(grown_w, grown_h); grown_w = 0; }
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
    // The usual mode may be another one next time.
    void Restore() { if (Changed()) Switch(usual); asked_w = asked_h = 0; screen = 0; output = 0; usual = current = 0; }
    // True when it is in a new mode: its size, else 640x480 when `dos`, and its
    // place. DOS has 60 Hz; Windows keeps the rate of the usual mode if it can.
    bool Set(int &w, int &h, int &x, int &y, bool dos = true)
    {
        if (w == asked_w && h == asked_h) return false;
        asked_w = w; asked_h = h;
        Display *display = gdk_x11_get_default_xdisplay();
        gdk_x11_display_error_trap_push(gdk_display_get_default());
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        const RROutput primary = XRRGetOutputPrimary(display, DefaultRootWindow(display));
        for (int i = 0; all && !usual && i < all->noutput; ++i)
        {
            // The first monitor, or the primary one: that is where Windows will be.
            // The primary output may have no monitor.
            XRROutputInfo *info = XRRGetOutputInfo(display, all, all->outputs[i]);
            if (info && info->crtc && (!screen || all->outputs[i] == primary)) { screen = info->crtc; output = all->outputs[i]; }
            if (info) XRRFreeOutputInfo(info);
        }
        XRRCrtcInfo *now = screen ? XRRGetCrtcInfo(display, all, screen) : nullptr;
        XRROutputInfo *info = screen ? XRRGetOutputInfo(display, all, output) : nullptr;
        const auto rate = [](const XRRModeInfo &mode) {
            const double lines = mode.vTotal * (mode.modeFlags & RR_DoubleScan ? 2.0 : 1.0);
            return mode.hTotal && lines ? double(mode.dotClock) / mode.hTotal / lines : 60;
        };
        double wanted = 70; // VGA's rate for DOS
        for (int k = 0; !dos && now && k < all->nmode; ++k)
            if (all->modes[k].id == (usual ? usual : now->mode)) wanted = rate(all->modes[k]);
        RRMode found = 0; int found_w = 0, found_h = 0; double off = 1e9;
        for (const auto &[wide, high] : {std::pair{w, h}, dos ? std::pair{640, 480} : std::pair{w, h}})
            for (int i = 0; !(found && found_w != wide) && now && info && now->noutput == 1 && i < info->nmode; ++i)
                for (int k = 0; k < all->nmode; ++k)
                {
                    const XRRModeInfo &mode = all->modes[k];
                    if (mode.id != info->modes[i] || int(mode.width) != wide || int(mode.height) != high || mode.modeFlags & RR_Interlace) continue;
                    const double away = std::abs(rate(mode) - wanted);
                    if (away < off) { found = mode.id; found_w = wide; found_h = high; off = away; }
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
