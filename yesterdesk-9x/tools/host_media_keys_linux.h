// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The extra keys of a keyboard (XF86 keysyms) in the desktop session. Those here
// belong to the desktop, whatever window is in front; Back, Forward and the like
// stay with the program (Shortcut).
#include "host_volume.h"
#include "../src/user.h"
#include <SDL2/SDL.h>
#include <X11/XF86keysym.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gio/gio.h>
#include <string>
namespace MediaKeys
{
enum Kind { None, Louder, Quieter, Mute, Microphone, Play, Stop, Previous, Next, Brighter, Darker, Web, Mail, Program, Terminal, Folder, Messenger, LogOff };
struct Action { KeySym symbol; Kind kind; const char *program = nullptr; };
inline constexpr Action Actions[] = {
    {XF86XK_AudioRaiseVolume, Louder}, {XF86XK_AudioLowerVolume, Quieter}, {XF86XK_AudioMute, Mute}, {XF86XK_AudioMicMute, Microphone},
    {XF86XK_AudioPlay, Play}, {XF86XK_AudioPause, Play}, {XF86XK_AudioStop, Stop}, {XF86XK_AudioPrev, Previous}, {XF86XK_AudioNext, Next},
    {XF86XK_MonBrightnessUp, Brighter}, {XF86XK_MonBrightnessDown, Darker},
    {XF86XK_WWW, Web}, {XF86XK_HomePage, Web}, {XF86XK_Mail, Mail},
    {XF86XK_Calculator, Program, "C:\\WINDOWS\\CALC.EXE"},
    {XF86XK_Explorer, Program, "C:\\WINDOWS\\EXPLORER.EXE"}, {XF86XK_MyComputer, Program, "C:\\WINDOWS\\EXPLORER.EXE"},
    {XF86XK_AudioMedia, Program, "C:\\Program Files\\Windows Media Player\\MPLAYER2.EXE"},
    // The Microsoft MultiMedia Keyboard, by tools/yesterdesk/59-yesterdesk-keyboard.hwdb.
    {XF86XK_Documents, Folder, "YESTERDESK_DOCUMENTS"}, {XF86XK_Launch7, Folder, "YESTERDESK_PICTURES"}, {XF86XK_Launch8, Folder, "YESTERDESK_MUSIC"},
    {XF86XK_Messenger, Messenger}, {XF86XK_Launch9, LogOff},
    {XF86XK_Tools, Program, "C:\\Program Files\\Windows Media Player\\MPLAYER2.EXE"},
};
inline const Action *Find(KeySym symbol)
{
    for (const Action &action : Actions) if (action.symbol == symbol) return &action;
    return nullptr;
}
// A key that repeats while it is held only makes sense for these.
inline bool Repeats(Kind kind) { return kind == Louder || kind == Quieter || kind == Brighter || kind == Darker; }

// The Linux player (MPRIS) that plays, or without one any that is open.
inline std::string LinuxPlayer(GDBusConnection *bus, bool playing)
{
    std::string found;
    if (!bus) return found;
    // shortcut: waits up to 0.2 s for each player, ask without waiting when one hangs the desktop.
    const auto call = [&](const char *name, const char *path, const char *interface, const char *method, GVariant *arguments) {
        return g_dbus_connection_call_sync(bus, name, path, interface, method, arguments, nullptr, G_DBUS_CALL_FLAGS_NO_AUTO_START, 200, nullptr, nullptr); };
    GVariant *names = call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "ListNames", nullptr);
    if (!names) return found;
    GVariantIter *each = nullptr; const char *name = nullptr;
    g_variant_get(names, "(as)", &each);
    while (found.empty() && g_variant_iter_next(each, "&s", &name))
    {
        if (!g_str_has_prefix(name, "org.mpris.MediaPlayer2.")) continue;
        if (!playing) { found = name; break; }
        if (GVariant *answer = call(name, "/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "Get",
                                    g_variant_new("(ss)", "org.mpris.MediaPlayer2.Player", "PlaybackStatus")))
        {
            GVariant *status = nullptr; g_variant_get(answer, "(v)", &status);
            if (g_variant_is_of_type(status, G_VARIANT_TYPE_STRING) && !strcmp(g_variant_get_string(status, nullptr), "Playing")) found = name;
            g_variant_unref(status); g_variant_unref(answer);
        }
    }
    g_variant_iter_free(each); g_variant_unref(names);
    return found;
}
// The players of Windows 98 by the numbers of their own menus and buttons.
inline bool WindowsPlayer(Kind kind)
{
    if (const unsigned window = User::FindWindow("Media Player 2", nullptr))
        return User::PostMessage(window, 0x111, kind == Play ? 3047 : kind == Stop ? 3048 : kind == Previous ? 3049 : 3050, 0);
    if (const unsigned window = User::FindWindow("SJE_CdPlayerClass", nullptr))
        return User::PostMessage(window, 0x111, kind == Play ? (User::IsEnabled(User::GetDlgItem(window, 1000)) ? 1000 : 1001)
                                              : kind == Stop ? 1002 : kind == Previous ? 1003 : 1006, 0);
    return false;
}
// What plays gets the key; then an open player of Windows, then one of Linux.
inline void Player(GDBusConnection *bus, Kind kind)
{
    std::string player = LinuxPlayer(bus, true);
    if (player.empty() && WindowsPlayer(kind)) return;
    if (player.empty()) player = LinuxPlayer(bus, false);
    if (player.empty()) return;
    g_dbus_connection_call(bus, player.c_str(), "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player",
                           kind == Play ? "PlayPause" : kind == Stop ? "Stop" : kind == Previous ? "Previous" : "Next", nullptr, nullptr,
                           G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, nullptr, nullptr);
}
// logind sets the brightness for whoever sits at the computer, without root.
inline void Brightness(int percent)
{
    const char *root = getenv("YESTERDESK_BACKLIGHT");
    std::error_code error;
    for (const auto &entry : std::filesystem::directory_iterator(root ? root : "/sys/class/backlight", error))
    {
        int now = 0, most = 0;
        std::ifstream(entry.path() / "brightness") >> now; std::ifstream(entry.path() / "max_brightness") >> most;
        if (most <= 0) continue;
        // Never quite dark: nobody would find the way back.
        const int step = std::max(1, most * std::abs(percent) / 100), next = std::clamp(percent > 0 ? now + step : now - step, 1, most);
        if (GDBusConnection *system = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr))
        {
            g_dbus_connection_call(system, "org.freedesktop.login1", "/org/freedesktop/login1/session/auto", "org.freedesktop.login1.Session",
                                   "SetBrightness", g_variant_new("(ssu)", "backlight", entry.path().filename().c_str(), unsigned(next)), nullptr,
                                   G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, nullptr, nullptr);
            g_object_unref(system);
        }
        return;
    }
}
// The keys a program gets, as the shortcut Windows 98 programs know.
struct Keys { SDL_Scancode modifier, key; unsigned mod; };
inline Keys Shortcut(SDL_Scancode code)
{
    switch (code)
    {
    case SDL_SCANCODE_AC_BACK: return {SDL_SCANCODE_LALT, SDL_SCANCODE_LEFT, KMOD_LALT};
    case SDL_SCANCODE_AC_FORWARD: return {SDL_SCANCODE_LALT, SDL_SCANCODE_RIGHT, KMOD_LALT};
    case SDL_SCANCODE_AC_REFRESH: return {SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_F5, 0};
    case SDL_SCANCODE_CUT: return {SDL_SCANCODE_LCTRL, SDL_SCANCODE_X, KMOD_LCTRL};
    case SDL_SCANCODE_COPY: return {SDL_SCANCODE_LCTRL, SDL_SCANCODE_C, KMOD_LCTRL};
    case SDL_SCANCODE_PASTE: return {SDL_SCANCODE_LCTRL, SDL_SCANCODE_V, KMOD_LCTRL};
    default: return {SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, 0};
    }
}
}
