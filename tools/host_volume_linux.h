// SPDX-License-Identifier: GPL-2.0-or-later
// The volume of the Linux desktop session (docs/DESKTOP-SESSION.md) is the one
// of Windows: its volume control moves the main volume of Linux, which the
// Linux programs have as well. amixer reaches a sound card and, through their
// ALSA plugins, PipeWire and PulseAudio. Without it Windows has a volume of
// its own as before.
// shortcut: Linux programs that change the volume are seen at the next start
// of Windows only; listen to the ALSA control when the slider has to follow.
#pragma once
#include "../src/sound.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/wait.h>
#include <glib.h>
namespace LinuxVolume
{
class Master
{
    GPid running = 0;
    bool asked = false, works = false, mute = false;
    unsigned level = 0;
    static unsigned Level() { const unsigned pair = Sound::Shared().MasterVolume(); return std::max(pair & 0xffff, pair >> 16); }
    // Both sides, so the balance stays.
    static void Set(unsigned level)
    {
        const unsigned pair = Sound::Shared().MasterVolume(), most = Level();
        const auto side = [&](unsigned one) { return most ? unsigned((unsigned long long)one * level / most) : level; };
        Sound::Shared().SetMasterVolume(side(pair & 0xffff) | side(pair >> 16) << 16);
    }
    static unsigned Percent(unsigned level) { return (level * 100 + 0x7fff) / 0xffff; }

public:
    // Windows starts again and sets the levels it has saved.
    void Forget() { asked = works = false; Sound::Shared().SetMasterOutside(false); }
    void Pump()
    {
        auto &sound = Sound::Shared();
        if (!asked)
        {
            asked = true;
            const bool first = !works;
            const char *command[] = {"amixer", "-M", "sget", "Master", nullptr};
            gchar *text = nullptr; int status = 1;
            if (g_spawn_sync(nullptr, const_cast<gchar **>(command), nullptr, GSpawnFlags(G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL),
                             nullptr, nullptr, &text, nullptr, &status, nullptr) && !status && text)
                // "Front Left: Playback 23593 [36%] [on]"
                if (const char *at = strstr(text, "%]"))
                {
                    const char *digits = at; while (digits > text && digits[-1] >= '0' && digits[-1] <= '9') --digits;
                    level = unsigned(std::min(100, atoi(digits))) * 0xffff / 100;
                    mute = strstr(at, "[off]") && !strstr(at, "[on]");
                    works = true;
                    if (Percent(Level()) == Percent(level)) level = Level(); else Set(level);
                    sound.SetMasterMute(mute); sound.SetMasterOutside(true);
                }
            g_free(text);
            if (first) fprintf(stderr, works ? "NEO98 desktop: the volume of Linux is %u%%%s\n" : "NEO98 desktop: no volume of Linux\n", Percent(level), mute ? ", mute" : "");
        }
        if (running && waitpid(running, nullptr, WNOHANG)) running = 0;
        // One at a time: while the slider moves the last place counts.
        if (!works || running || (Level() == level && sound.MasterMute() == mute)) return;
        level = Level(); mute = sound.MasterMute();
        const std::string percent = std::to_string(Percent(level)) + "%";
        const char *command[] = {"amixer", "-q", "-M", "sset", "Master", percent.c_str(), mute ? "mute" : "unmute", nullptr};
        if (!g_spawn_async(nullptr, const_cast<gchar **>(command), nullptr, GSpawnFlags(G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDERR_TO_DEV_NULL),
                           nullptr, nullptr, &running, nullptr)) running = 0;
    }
    // A key of the keyboard: louder, quieter, or with 0 mute.
    void Key(int percent)
    {
        auto &sound = Sound::Shared();
        // Linux may have changed the volume meanwhile, unless Windows just did.
        if (works && !running && Level() == level && sound.MasterMute() == mute) { asked = false; Pump(); }
        if (percent) Set(unsigned(std::clamp(int(Percent(Level())) + percent, 0, 100)) * 0xffff / 100);
        if (percent >= 0) sound.SetMasterMute(!percent && !sound.MasterMute());
        X86::Application::HostMasterVolume();
    }
};
// One for the session: the start of Windows asks it before the desktop is there.
inline Master &Shared() { static Master master; return master; }
}
