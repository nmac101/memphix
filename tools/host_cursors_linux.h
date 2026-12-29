// SPDX-License-Identifier: GPL-2.0-or-later
// The pointers of Windows, its scheme's included, as the Xcursor theme
// "Memphix" for Linux programs (docs/DESKTOP-SESSION.md); memphix-session
// names it in XCURSOR_THEME. Written from the user's own Windows.
// shortcut: written when Windows starts, one picture of an animated pointer;
// a scheme chosen later shows in Linux programs after the next login.
#pragma once
#include "../src/win98_cursor.h"
#include "../src/x86_app.h"
#include <X11/Xlib.h>
#include <X11/cursorfont.h>
#include <cstdio>
#include <filesystem>
#include <glib.h>
#include <sstream>
#include <string>
#include <vector>
namespace LinuxCursors
{
inline bool Write(X86::Application &app)
{
    static const struct { unsigned id; const char *names; } shapes[] = {
        {Win98Cursor::Arrow, "left_ptr default arrow top_left_arrow right_ptr context-menu copy alias dnd-copy dnd-link dnd-ask X_cursor"},
        {Win98Cursor::IBeam, "xterm text ibeam vertical-text"},
        {Win98Cursor::Wait, "watch wait"},
        {Win98Cursor::Cross, "crosshair cross tcross cross_reverse diamond_cross plus cell zoom-in zoom-out"},
        {Win98Cursor::UpArrow, "center_ptr up_arrow sb_up_arrow"},
        {Win98Cursor::SizeNWSE, "nwse-resize nw-resize se-resize top_left_corner bottom_right_corner ul_angle lr_angle size_fdiag bd_double_arrow"},
        {Win98Cursor::SizeNESW, "nesw-resize ne-resize sw-resize top_right_corner bottom_left_corner ur_angle ll_angle size_bdiag fd_double_arrow"},
        {Win98Cursor::SizeWE, "ew-resize e-resize w-resize col-resize left_side right_side sb_h_double_arrow h_double_arrow size_hor split_h"},
        {Win98Cursor::SizeNS, "ns-resize n-resize s-resize row-resize top_side bottom_side sb_v_double_arrow v_double_arrow double_arrow size_ver split_v"},
        {Win98Cursor::SizeAll, "fleur move all-scroll size_all dnd-move grabbing closedhand"},
        {Win98Cursor::No, "not-allowed no-drop crossed_circle forbidden circle dnd-none dnd-no-drop"},
        {Win98Cursor::Hand, "pointer hand hand1 hand2 pointing_hand grab openhand"},
        {Win98Cursor::AppStarting, "left_ptr_watch progress half-busy"},
        {Win98Cursor::Help, "question_arrow help whats_this left_ptr_help"}};
    namespace fs = std::filesystem;
    std::error_code error;
    const fs::path theme = fs::path(g_get_home_dir()) / ".icons/Memphix", folder = theme / "cursors";
    fs::create_directories(folder, error);
    bool arrow = false;
    for (const auto &shape : shapes)
    {
        static unsigned argb[64 * 64];
        unsigned identifier = 0, handle = 0; int w = 0, h = 0, x = 0, y = 0;
        if (!X86::Application::HostCursorPicture(&app, app.SystemCursor(shape.id), identifier, handle, w, h, x, y, argb, 64 * 64) || w <= 0 || h <= 0) continue;
        // The file of libXcursor: a header, a table of one entry, the picture.
        const unsigned size = unsigned(w), kind = 0xfffd0002u;
        const unsigned header[] = {0x72756358u, 16, 0x10000, 1, kind, size, 28, 36, kind, size, 1, unsigned(w), unsigned(h), unsigned(std::clamp(x, 0, w - 1)), unsigned(std::clamp(y, 0, h - 1)), 0};
        std::istringstream names(shape.names);
        std::string name, first;
        while (names >> name)
        {
            const fs::path file = folder / name;
            if (first.empty())
            {
                // Moved into place: a program may be reading the old one.
                const std::string fresh = file.string() + ".new";
                FILE *out = fopen(fresh.c_str(), "wb");
                if (!out) return false;
                const bool whole = fwrite(header, sizeof header, 1, out) == 1 && fwrite(argb, sizeof *argb, size_t(w) * h, out) == size_t(w) * h;
                if (fclose(out) || !whole) { fs::remove(fresh, error); return false; }
                fs::rename(fresh, file, error);
                first = name; arrow |= shape.id == Win98Cursor::Arrow;
            }
            else if (!fs::is_symlink(file, error)) fs::create_symlink(first, file, error);
        }
    }
    if (FILE *out = fopen((theme / "index.theme").c_str(), "w")) { fputs("[Icon Theme]\nName=Memphix\nComment=The pointers of Windows\n", out); fclose(out); }
    return arrow;
}
// The pointer over what sets none of its own: what a program does not name it
// has from the root window.
inline void Root(Display *display)
{
    const Cursor arrow = XCreateFontCursor(display, XC_left_ptr);
    XDefineCursor(display, DefaultRootWindow(display), arrow);
    XFreeCursor(display, arrow);
}
}
