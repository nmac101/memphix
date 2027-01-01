// SPDX-License-Identifier: GPL-2.0-or-later
// The programs that start with the session (XDG autostart).
#pragma once
#include <filesystem>
#include <functional>
#include <gio/gdesktopappinfo.h>
#include <set>
#include <string>
#include <vector>
namespace LinuxSession
{
// shortcut: an adapter plugged in later needs a new login; when that is
// missed, watch org.bluez.
inline bool Bluetooth()
{
    std::error_code error;
    const std::filesystem::directory_iterator adapters("/sys/class/bluetooth", error);
    return !error && adapters != std::filesystem::directory_iterator();
}
// RUN gets each of them, with the name of its file, and owns it.
inline void Autostart(const std::function<void(const std::string &, GDesktopAppInfo *)> &run)
{
    std::vector<std::string> folders{g_get_user_config_dir()};
    for (const char *const *at = g_get_system_config_dirs(); *at; ++at) folders.push_back(*at);
    std::set<std::string> seen;
    for (const auto &folder : folders)
    {
        GDir *directory = g_dir_open((folder + "/autostart").c_str(), 0, nullptr);
        if (!directory) continue;
        while (const char *file = g_dir_read_name(directory))
        {
            if (!g_str_has_suffix(file, ".desktop") || !seen.insert(file).second) continue;
            GDesktopAppInfo *app = g_desktop_app_info_new_from_filename((folder + "/autostart/" + file).c_str());
            if (!app) continue;
            if (g_desktop_app_info_get_is_hidden(app) || !g_desktop_app_info_get_show_in(app, nullptr) ||
                (g_desktop_app_info_has_key(app, "X-GNOME-Autostart-enabled") && !g_desktop_app_info_get_boolean(app, "X-GNOME-Autostart-enabled")) ||
                (!strcmp(file, "blueman.desktop") && !Bluetooth()))
                g_object_unref(app);
            else run(file, app);
        }
        g_dir_close(directory);
    }
}
}
