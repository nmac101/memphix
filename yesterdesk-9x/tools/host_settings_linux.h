// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_menu.h"
#include "host_settings.h"
#include "linux_session.h"

namespace LinuxHost
{
// machine = FOLDER in settings.ini gives drive C: of a start that names none.
inline void UseSettingsMachine(int argc, char **argv)
{
    if (const char *root = getenv("NEO98_WIN98_ROOT"); root && *root) return;
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--drive-c") || !strcmp(argv[i], "--system-tree") || !strcmp(argv[i], "--ram-drive")) return;
    HostSettings::Settings settings;
    char folder[PATH_MAX];
    if (HostSettings::Load(settings) && HostSettings::Ready(settings.machine) && realpath(settings.machine.c_str(), folder))
        setenv("NEO98_WIN98_ROOT", HostSettings::DriveC(folder).c_str(), 1);
}
class Preferences
{
    bool enabled = false;
    HostSettings::Settings saved;
    std::vector<std::string> arguments;
    std::vector<char *> pointers;

  public:
    bool Enabled() const
    {
        return enabled;
    }
    bool Load(int &argc, char **&argv, Options &options)
    {
        const auto drives = HostVolume::Scan(argc, argv);
        const char *override = getenv("NEO98_SETTINGS_FILE");
        enabled = !drives.ram || (override && *override);
        if (!enabled)
            return true;
        // As in the app on the Mac: next to the log, and next to drive C:.
        // The defaults of the options are relative, and the desktop starts
        // the app in the home directory or somewhere it cannot write.
        options.reports = HostSettings::LogDirectory() + "/crash-reports";
        options.printer = HostSettings::PrintDirectory(drives.drive_c ? drives.drive_c : HostVolume::DefaultDriveC());
        HostSettings::FileOverride() =
            override && *override
                ? override
                : drives.drive_c ? std::string(drives.drive_c) + ".linux-host.ini" : std::string();
        if (!HostSettings::Load(saved))
            return true;
        options.scale = saved.scale;
        options.fullscreen = saved.fullscreen;
        options.refresh = saved.refresh;
        options.frame_limit = saved.frame_limit;
        options.offline = !saved.online;
        options.wifi = saved.wifi;
        options.microphone = saved.microphone;
        options.soundfont = saved.soundfont;
        options.extra_soundfont = saved.extra_soundfont;
        options.net_listen = saved.net_listen;
        options.seamless = saved.seamless;
        options.seamless_taskbar = saved.seamless_taskbar;
        options.seamless_windows = saved.seamless_windows;
        options.seamless_icons = saved.seamless_icons;
        options.seamless_dock = saved.seamless_dock;
        options.pause_unfocused = saved.pause_unfocused;
        options.wheel_focus = saved.wheel_focus;
        for (unsigned port = 0; port < 4; ++port)
        {
            const auto name = "NEO98_COM" + std::to_string(port + 1);
            if (!getenv(name.c_str()) && !saved.com[port].empty())
                setenv(name.c_str(), saved.com[port].c_str(), 1);
        }
        for (int i = 0; i < argc; ++i)
            arguments.emplace_back(argv[i]);
        bool letters[26] = {};
        for (unsigned i = 0; i < drives.count; ++i)
            letters[drives.extra[i].letter - 'A'] = true;
        for (char letter = 'D'; letter <= 'Z'; ++letter)
            if (!letters[letter - 'A'] && !saved.drives[letter - 'A'].empty())
            {
                arguments.emplace_back("--drive");
                arguments.emplace_back(std::string(1, letter) + "=" + saved.drives[letter - 'A']);
            }
        // A command-line CD always takes precedence over the saved medium.
        bool cd = false;
        for (int i = 1; i < argc; ++i)
            if (!strcmp(argv[i], "--cdrom"))
                cd = true;
        if (!cd && !saved.cdrom.empty() && !letters[4] && saved.drives[4].empty())
        {
            arguments.emplace_back("--cdrom");
            arguments.emplace_back("E=" + saved.cdrom);
        }
        for (auto &argument : arguments)
            pointers.push_back(argument.data());
        argc = int(pointers.size());
        pointers.push_back(nullptr);
        argv = pointers.data();
        return true;
    }
    void Save(const HostMenu::State &state)
    {
        if (!enabled)
            return;
        saved.scale = state.scale;
        saved.fullscreen = state.fullscreen;
        saved.refresh = state.refresh;
        saved.frame_limit = state.frame_limit;
        saved.online = state.online;
        saved.wifi = state.wifi;
        saved.microphone = state.microphone;
        saved.soundfont = state.soundfont_kept;
        saved.extra_soundfont = state.extra_soundfont_kept;
        saved.net_listen = state.net_listen;
        saved.seamless = state.seamless;
        saved.seamless_taskbar = state.seamless_taskbar;
        saved.seamless_windows = state.seamless_windows;
        saved.seamless_icons = state.seamless_icons;
        saved.seamless_dock = state.seamless_dock;
        saved.pause_unfocused = state.pause_unfocused;
        saved.wheel_focus = state.wheel_focus;
        saved.cdrom = state.cdrom;
        saved.drives[3] = state.drive_d;
        for (unsigned port = 0; port < 4; ++port)
            saved.com[port] = state.com[port];
        if (!HostSettings::Save(saved))
            fprintf(stderr, "Could not save settings: %s\n", HostSettings::File().c_str());
    }
};
} // namespace LinuxHost
