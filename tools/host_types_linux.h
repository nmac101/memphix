// SPDX-License-Identifier: GPL-2.0-or-later
// The programs of Linux as those of file types in Windows.
//   HKCR\Memphix.App.<hash>    each program that opens files, by an .exe of its
//                              name in C:\WINDOWS\MEMPHIX: "Open with" lists it
//   HKCR\Memphix.<MIME type>   opens with the default program of Linux
//   HKCR\.ext                  points to that class where Windows has no program
//                              of its own, or the user chose one in Linux; its
//                              value "Memphix" keeps what was there before
// What the user chose in "Open with" of Windows stays.
#pragma once
#include "host_volume.h"
#include "../src/registry.h"
#include <cstring>
#include <fstream>
#include <gio/gdesktopappinfo.h>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace LinuxTypes
{
// Of the package itself: it hands programs of Windows to Windows.
constexpr const char *Own = "memphix-open.desktop";
inline unsigned Classes() { return Registry::System().roots[0]; }
inline std::string Value(const std::string &path, const char *name = "")
{
    auto &store = Registry::System();
    unsigned key = 0; bool created = false; const Registry::Value *value = nullptr;
    if (store.Open(Classes(), path.c_str(), false, key, created) || store.Query(key, name, value) || !value->data || value->type != 1) return "";
    const char *text = reinterpret_cast<const char *>(value->data);
    return std::string(text, strnlen(text, value->size));
}
inline bool Key(const std::string &path)
{
    unsigned key = 0; bool created = false;
    return !Registry::System().Open(Classes(), path.c_str(), false, key, created);
}
inline void Put(const std::string &path, const std::string &text, const char *name = "")
{
    auto &store = Registry::System();
    unsigned key = 0; bool created = false;
    if (Key(path) && Value(path, name) == text) return;
    if (!store.Open(Classes(), path.c_str(), true, key, created)) store.Set(key, name, 1, text.c_str(), unsigned(text.size()) + 1);
}
inline bool Starts(const std::string &text, const char *with) { return !text.compare(0, strlen(with), with); }
// Which class an extension gets, from what Windows has and Linux wants; "" is
// no change. `before` is the class to go back to.
inline std::string Choose(const std::string &now, const std::string &before, bool handled, const std::string &wanted, bool explicitly)
{
    const bool ours = Starts(now, "Memphix.");
    const std::string &base = ours ? before : now;
    if (!ours && now.size() > 10 && !strcasecmp(now.c_str() + now.size() - 10, "_auto_file")) return ""; // chosen in Windows
    const bool take = !wanted.empty() && (explicitly || !handled);
    if (take) return wanted == now ? "" : wanted;
    return ours ? base.empty() ? "-" : base : "";
}
class Types
{
    std::vector<std::pair<std::string, std::string>> pending; // extension, MIME type
    std::map<std::string, std::string> classes;               // MIME type to class; "" has no program
    std::set<std::string> chosen, programs, extensions;
    // Windows runs these itself, whatever Linux has for them.
    static bool Reserved(const std::string &extension)
    {
        static const std::set<std::string> own{".exe", ".com", ".bat", ".pif", ".lnk", ".scr", ".cpl", ".reg", ".inf", ".dll", ".sys", ".vxd", ".drv",
                                               ".386", ".ocx", ".msi", ".hlp", ".cnt", ".grp", ".url", ".theme", ".scf", ".fon", ".ttf", ".job"};
        return own.count(extension);
    }
    const std::string &Class(const std::string &type, const std::string &icons, const std::string &opener)
    {
        const auto known = classes.find(type);
        if (known != classes.end()) return known->second;
        std::string &name = classes[type];
        GAppInfo *app = g_app_info_get_default_for_type(type.c_str(), FALSE);
        if (!app) return name;
        const char *id = g_app_info_get_id(app);
        if (id && strcmp(id, Own))
        {
            name = "Memphix." + type;
            for (char &c : name) if (c == '/') c = '.';
            char *text = g_content_type_get_description(type.c_str());
            char *ansi = text ? g_convert_with_fallback(text, -1, "WINDOWS-1252", "UTF-8", "_", nullptr, nullptr, nullptr) : nullptr;
            Put(name, ansi ? ansi : type);
            g_free(ansi); g_free(text);
            const std::string leaf = Icon(app);
            unsigned node = 0;
            if (!Files::System().Lookup((icons + leaf).c_str(), node)) Put(name + "\\DefaultIcon", icons + leaf + ",0");
            // "Open with" may have put another program here; that stays.
            if (Value(name + "\\shell\\open\\command").empty()) Put(name + "\\shell\\open\\command", "\"" + opener + "\" \"%1\"");
        }
        g_object_unref(app);
        return name;
    }

  public:
    // When the entry of a program arrived on this computer; packages keep the
    // time of their build as the time of the last change.
    static std::string Stamp(GAppInfo *app)
    {
        struct stat status{};
        const char *source = G_IS_DESKTOP_APP_INFO(app) ? g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(app)) : nullptr;
        return std::to_string(source && !stat(source, &status) ? (long long)status.st_ctime : 0) + " 9x";
    }
    // Its icon file: a name that is short and safe on FAT, and a new one when it
    // is drawn again, as Explorer keeps the picture of a name (ShellIconCache).
    static std::string Icon(GAppInfo *app)
    {
        char leaf[32]; snprintf(leaf, sizeof leaf, "\\%08X.ICO", g_str_hash((g_app_info_get_id(app) + Stamp(app)).c_str()));
        return leaf;
    }
    void Begin()
    {
        pending.clear(); classes.clear(); chosen.clear(); programs.clear(); extensions.clear();
        std::vector<std::string> folders{g_get_user_data_dir()};
        for (const char *const *at = g_get_system_data_dirs(); *at; ++at) folders.push_back(*at);
        std::set<std::string> seen;
        for (const auto &folder : folders)
        {
            std::ifstream file(folder + "/mime/globs2");
            for (std::string line; std::getline(file, line);)
            {
                // weight:type:*.ext, heaviest first
                const size_t a = line.find(':'), b = line.find(':', a + 1);
                if (line[0] == '#' || b == std::string::npos || line.compare(b + 1, 2, "*.")) continue;
                std::string extension = line.substr(b + 2, line.find(':', b + 1) - b - 2);
                for (char &c : extension) c = g_ascii_tolower(c);
                if (extension.find_first_of("*?[]\\") != std::string::npos || extension.find('.', 1) != std::string::npos || extension.size() > 20) continue;
                if (!Reserved(extension) && seen.insert(extension).second) pending.emplace_back(extension, line.substr(a + 1, b - a - 1));
            }
        }
        for (const char *name : {"/mimeapps.list", "/memphix-mimeapps.list"})
        {
            GKeyFile *file = g_key_file_new();
            if (g_key_file_load_from_file(file, (g_get_user_config_dir() + std::string(name)).c_str(), G_KEY_FILE_NONE, nullptr))
                if (char **keys = g_key_file_get_keys(file, "Default Applications", nullptr, nullptr))
                {
                    for (char **at = keys; *at; ++at) chosen.insert(*at);
                    g_strfreev(keys);
                }
            g_key_file_free(file);
        }
    }
    // A program that opens files. `path` is its .exe.
    void Program(const std::string &path, const char *id)
    {
        char hash[16]; snprintf(hash, sizeof hash, "%08X", g_str_hash(id));
        programs.insert(std::string("Memphix.App.") + hash);
        Put(std::string("Memphix.App.") + hash + "\\shell\\open\\command", "\"" + path + "\" \"%1\"");
    }
    // One extension; false when all are done.
    bool Step(const std::string &icons, const std::string &opener)
    {
        if (pending.empty()) return false;
        const auto [extension, type] = pending.back(); pending.pop_back();
        extensions.insert(extension);
        const std::string &wanted = Class(type, icons, opener);
        const std::string now = Value(extension), before = Value(extension, "Memphix");
        const std::string &base = Starts(now, "Memphix.") ? before : now;
        Apply(extension, now, Choose(now, before, !base.empty() && Key(base + "\\shell"), wanted, chosen.count(type)));
        return true;
    }
    static void Apply(const std::string &extension, const std::string &now, const std::string &to)
    {
        if (to.empty()) return;
        if (Starts(to, "Memphix.") && !Starts(now, "Memphix.")) Put(extension, now, "Memphix");
        Put(extension, to == "-" ? "" : to);
    }
    // What belongs to programs and types that are gone.
    void End()
    {
        auto &store = Registry::System();
        std::vector<std::string> gone, lost;
        unsigned key = 0;
        for (unsigned i = 0; !store.EnumKey(Classes(), i, key); ++i)
        {
            char path[1024];
            if (!store.Path(key, path, sizeof path)) continue;
            const char *slash = strrchr(path, '\\');
            const std::string name = slash ? slash + 1 : path;
            if (Starts(name, "Memphix.App.") && !programs.count(name)) gone.push_back(name);
            else if (name[0] == '.' && Starts(Value(name), "Memphix.") && !extensions.count(name)) lost.push_back(name);
        }
        for (const auto &name : gone) store.DeleteKey(Classes(), name.c_str());
        for (const auto &name : lost) { const std::string before = Value(name, "Memphix"); Apply(name, Value(name), before.empty() ? "-" : before); }
    }
};
// The file on the disk behind a path of Windows.
inline std::string HostPath(const std::string &guest)
{
    if (guest.size() < 3 || guest[1] != ':') return "";
    const char letter = char(HostVolume::Fold(guest[0]));
    if (auto *layer = HostVolume::Layer(letter); layer && Volume::Mounted(letter) == layer) return layer->HostFile(guest.c_str());
    if (auto *drive = dynamic_cast<HostVolume::Drive *>(Volume::Mounted(letter))) return drive->HostFile(guest.c_str());
    return "";
}
}
