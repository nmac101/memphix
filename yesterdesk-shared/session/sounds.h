// SPDX-License-Identifier: GPL-2.0-or-later
// The sounds of Windows as a sound theme for Linux programs, made on this computer
// from the Windows that is installed.
#pragma once
#include <filesystem>
#include <glib.h>
#include <sstream>
#include <string>
#include <vector>
namespace SoundTheme
{
// An event of Windows and the names that Linux programs have for it.
struct Event { const char *app, *event, *names; };
inline constexpr Event Events[] = {
    {".Default", ".Default", "bell"}, {".Default", "SystemAsterisk", "dialog-information complete message"},
    {".Default", "SystemExclamation", "dialog-warning window-attention"}, {".Default", "SystemHand", "dialog-error suspend-error"},
    {".Default", "SystemQuestion", "dialog-question window-question"}, {".Default", "MailBeep", "message-new-email message-new-instant"},
    {"Explorer", "EmptyRecycleBin", "trash-empty"}, {".Default", "MenuPopup", "menu-popup"}, {".Default", "MenuCommand", "menu-click"}};
// Where the file of an event stands, below HKEY_CURRENT_USER.
inline std::string Key(const Event &event)
{
    return std::string("AppEvents\\Schemes\\Apps\\") + event.app + "\\" + event.event + "\\.Current";
}
// FILES has one for each event, "" for none. An event without one is silent, as in
// Windows, not the one of another theme. False when all are silent.
inline bool Write(const std::string &name, const std::vector<std::string> &files)
{
    namespace fs = std::filesystem;
    std::error_code error;
    const fs::path theme = fs::path(g_get_user_data_dir()) / "sounds" / name;
    fs::remove_all(theme, error); fs::create_directories(theme / "stereo", error);
    bool noise = false;
    const auto put = [&](const char *all, const std::string &path) {
        std::istringstream names(all);
        for (std::string one; names >> one;)
            if (path.empty()) g_file_set_contents((theme / "stereo" / (one + ".disabled")).c_str(), "", 0, nullptr);
            else { fs::create_symlink(fs::absolute(path, error), theme / "stereo" / (one + ".wav"), error); noise = true; }
    };
    for (size_t i = 0; i < std::size(Events); ++i) put(Events[i].names, i < files.size() ? files[i] : "");
    // Windows itself plays these for the frames of Linux windows.
    put("window-new window-close window-minimized window-maximized window-unminimized window-unmaximized", "");
    g_file_set_contents((theme / "index.theme").c_str(), ("[Sound Theme]\nName=" + name + "\nDirectories=stereo\n\n[stereo]\nOutputProfile=stereo\n").c_str(), -1, nullptr);
    return noise;
}
}
