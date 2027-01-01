// SPDX-License-Identifier: GPL-2.0-or-later
// The programs of Linux as those of file types in Windows.
//   HKCR\YesterDesk.App.<hash>    each program that opens files, by an .exe of its
//                              name in C:\WINDOWS\YDESK98: "Open with" lists it
//   HKCR\YesterDesk.<MIME type>   opens with the default program of Linux
//   HKCR\.ext                  points to that class where Windows has no program
//                              of its own, or the user chose one in Linux; its
//                              value "YesterDesk" keeps what was there before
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
#include <utility>
#include <vector>
namespace LinuxTypes
{
// Of the package: programs of Windows, and whatever Windows has for a type.
constexpr const char *Own = "yesterdesk-open.desktop", *Guest = "yesterdesk-windows.desktop", *Disc = "yesterdesk-disc.desktop";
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
// An address, not a file.
inline bool Link(const std::string &text)
{
    for (const char *scheme : {"http:", "https:", "ftp:", "mailto:"}) if (!strncasecmp(text.c_str(), scheme, strlen(scheme))) return true;
    return false;
}
// Who chose the program of a type last. `seen` is what Remember() kept of the
// last time: the choice of the user in Linux, whether Windows had the last word,
// and the command in Windows. The two sides are never mixed: one of them holds.
enum class Last { Nobody, Linux, Windows };
inline std::string Remember(const std::string &linux_choice, bool windows, const std::string &command)
{
    return linux_choice + (windows ? "|w|" : "||") + command;
}
// `ours`: the command is the one that asks Linux. `picked`: it is no program that
// came with Windows, so somebody chose it.
inline Last Latest(const std::string &seen, const std::string &linux_choice, const std::string &command, bool ours, bool picked)
{
    const size_t a = seen.find('|'), b = a == std::string::npos ? a : seen.find('|', a + 1);
    if (b == std::string::npos) return !ours && picked ? Last::Windows : linux_choice.empty() ? Last::Nobody : Last::Linux;
    if (seen.compare(0, a, linux_choice)) return linux_choice.empty() ? Last::Nobody : Last::Linux;
    if (!ours && !command.empty() && seen.compare(b + 1, std::string::npos, command)) return Last::Windows;
    if (b - a > 1 && !command.empty()) return Last::Windows;
    return linux_choice.empty() ? Last::Nobody : Last::Linux;
}
// A program that came with Windows, or a command without a folder.
inline bool Stock(std::string command)
{
    for (char &c : command) c = g_ascii_tolower(c);
    if (command.find(":\\") == std::string::npos) return true;
    for (const char *place : {"c:\\windows\\", "\\internet explorer\\", "\\intern~1\\", "\\outlook express\\", "\\outloo~1\\", "\\accessories\\", "\\access~1\\",
                              "\\windows media player\\", "\\window~1\\", "\\netmeeting\\", "\\netmee~1\\", "\\common files\\", "\\common~1\\"})
        if (command.find(place) != std::string::npos) return true;
    return false;
}
inline bool CdImage(const std::string &type)
{
    for (const char *one : {"vnd.efi.iso", "x-cd-image", "x-iso9660-image", "x-cue", "x-nrg", "x-discjuggler-cd-image"}) if (type == std::string("application/") + one) return true;
    return false;
}
class Types
{
    std::vector<std::pair<std::string, std::string>> pending; // extension or scheme, MIME type
    std::map<std::string, std::string> classes, programs;     // MIME type to class; .exe of a Linux program to its id
    std::set<std::string> extensions, handed;                 // handed: MIME types that Linux leaves to Windows
    GKeyFile *choices = nullptr, *session = nullptr;          // of the user; of this session only
    std::string session_path;
    // Windows runs these itself, whatever Linux has for them.
    static bool Reserved(const std::string &extension)
    {
        static const std::set<std::string> own{".exe", ".com", ".bat", ".pif", ".lnk", ".scr", ".cpl", ".reg", ".inf", ".dll", ".sys", ".vxd", ".drv",
                                               ".386", ".ocx", ".msi", ".hlp", ".cnt", ".grp", ".url", ".theme", ".scf", ".fon", ".ttf", ".job",
                                               ".js", ".jse", ".vbs", ".vbe", ".wsf", ".wsh", ".hta", ".htt", ".cab", ".cda"};
        return own.count(extension);
    }
    const std::string &Class(const std::string &type, GAppInfo *app, const std::string &icons, const std::string &opener)
    {
        const auto known = classes.find(type);
        if (known != classes.end()) return known->second;
        std::string &name = classes[type];
        name = "YesterDesk." + type;
        for (char &c : name) if (c == '/') c = '.';
        char *text = g_content_type_get_description(type.c_str());
        char *ansi = text ? g_convert_with_fallback(text, -1, "WINDOWS-1252", "UTF-8", "_", nullptr, nullptr, nullptr) : nullptr;
        Put(name, ansi ? ansi : type);
        g_free(ansi); g_free(text);
        const std::string leaf = Icon(app), disc = icons.substr(0, icons.rfind('\\')) + "\\PROGMAN.EXE";
        unsigned node = 0;
        // The image of a CD is a CD, whatever opens it.
        if (CdImage(type) && !Files::System().Lookup(disc.c_str(), node)) Put(name + "\\DefaultIcon", disc + ",13");
        else if (!Files::System().Lookup((icons + leaf).c_str(), node)) Put(name + "\\DefaultIcon", icons + leaf + ",0");
        Put(name + "\\shell\\open\\command", "\"" + opener + "\" \"%1\"");
        return name;
    }
    static std::string Upper(std::string text) { for (char &c : text) c = g_ascii_toupper(c); return text; }
    static std::string First(GKeyFile *file, const std::string &type)
    {
        char **ids = g_key_file_get_string_list(file, "Default Applications", type.c_str(), nullptr, nullptr);
        const std::string id = ids && ids[0] ? ids[0] : "";
        g_strfreev(ids);
        return id;
    }
    static std::string Command(const std::string &key)
    {
        const std::string owner = key[0] == '.' ? Value(key) : key;
        if (owner.empty()) return "";
        const std::string verb = Value(owner + "\\shell"), command = Value(owner + "\\shell\\" + (verb.empty() ? "open" : verb) + "\\command");
        return command.empty() ? Value(owner + "\\shell\\open\\command") : command;
    }
    // The Linux program that a command of Windows starts: what "Open with" wrote.
    std::string Id(const std::string &command) const
    {
        const std::string text = Upper(command);
        const size_t from = text[0] == '"', to = text.find(".EXE");
        const auto at = to == std::string::npos ? programs.end() : programs.find(text.substr(from, to + 4 - from));
        return at == programs.end() ? "" : at->second;
    }
    // What Linux has for a type when nobody chose.
    static GAppInfo *Usual(const std::string &type)
    {
        GAppInfo *app = g_app_info_get_default_for_type(type.c_str(), FALSE);
        const auto windows = [](GAppInfo *one) { const char *id = g_app_info_get_id(one); return id && (!strcmp(id, Own) || !strcmp(id, Guest)); };
        if (!app || !windows(app)) return app;
        g_object_unref(app); app = nullptr;
        GList *all = g_app_info_get_all_for_type(type.c_str());
        for (GList *at = all; at && !app; at = at->next) if (!windows(G_APP_INFO(at->data))) app = G_APP_INFO(g_object_ref(at->data));
        g_list_free_full(all, g_object_unref);
        return app;
    }
    // A scheme has no class to change: what Windows has goes aside, with the DDE
    // conversation that ShellExecute would try before the command.
    static constexpr const char *Parts[] = {"command", "ddeexec", "ddeexec\\Application", "ddeexec\\Topic"};
    static void Take(const std::string &scheme, const std::string &opener, bool ours)
    {
        const std::string open = scheme + "\\shell\\open\\";
        if (!ours)
        {
            for (const char *part : Parts) Put(scheme + "\\YesterDesk", Value(open + part), part);
            // Internet Explorer would ask at every start to be the default again,
            // with Yes under the Enter key. Internet Options can turn it on.
            auto &store = Registry::System();
            unsigned key = 0; bool created = false;
            if (!store.Open(store.roots[1], "Software\\Microsoft\\Internet Explorer\\Main", true, key, created)) store.Set(key, "Check_Associations", 1, "no", 3);
        }
        Registry::System().DeleteKey(Classes(), (open + "ddeexec").c_str());
        Put(open + "command", "\"" + opener + "\" \"%1\"");
        // LINUX.EXE takes it without a new program, and at any length: a command ends at 520.
        Put(open + "ddeexec", "%1"); Put(open + "ddeexec\\Application", "YesterDesk"); Put(open + "ddeexec\\Topic", "WWW_OpenURL");
    }
    static void Restore(const std::string &scheme)
    {
        Registry::System().DeleteKey(Classes(), (scheme + "\\shell\\open\\ddeexec").c_str());
        for (const char *part : Parts)
            if (const std::string before = Value(scheme + "\\YesterDesk", part); !before.empty()) Put(scheme + "\\shell\\open\\" + part, before);
    }
    static bool Handled(const std::string &key)
    {
        if (key[0] != '.') return !Value(key + "\\YesterDesk", "command").empty() || !Command(key).empty();
        const std::string now = Value(key), base = Starts(now, "YesterDesk.") ? Value(key, "YesterDesk") : now;
        return !base.empty() && Key(base + "\\shell");
    }
    static void Load(GKeyFile *&file, const std::string &path)
    {
        if (file) g_key_file_free(file);
        file = g_key_file_new();
        g_key_file_load_from_file(file, path.c_str(), G_KEY_FILE_KEEP_COMMENTS, nullptr);
    }
    // Set by every change of the classes that is not made here.
    static bool &Changed() { static bool changed = false; return changed; }
    static bool &Writing() { static bool writing = false; return writing; }
    struct Quiet { Quiet() { Writing() = true; } ~Quiet() { Writing() = false; } };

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
    static void Watch()
    {
        Registry::Observe([](unsigned, const char *path, const char *) {
            if (!Writing() && (!strncasecmp(path, "HKEY_CLASSES_ROOT", 17) || !strncasecmp(path, "HKEY_LOCAL_MACHINE\\Software\\Classes", 35))) Changed() = true;
        });
    }
    static bool News() { return std::exchange(Changed(), false); }
    void Forget() { programs.clear(); }
    void Begin()
    {
        pending.clear(); classes.clear(); extensions.clear(); handed.clear();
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
        for (const char *scheme : {"http", "https", "ftp", "mailto"}) if (Key(scheme)) pending.emplace_back(scheme, std::string("x-scheme-handler/") + scheme);
        const std::string config = g_get_user_config_dir();
        Load(choices, config + "/mimeapps.list");
        Load(session, session_path = config + "/yesterdesk-mimeapps.list");
    }
    // A program that opens files. `path` is its .exe.
    void Program(const std::string &path, const char *id)
    {
        const Quiet quiet;
        char hash[16]; snprintf(hash, sizeof hash, "%08X", g_str_hash(id));
        programs[Upper(path)] = id; programs[std::string("YesterDesk.App.") + hash] = id;
        Put(std::string("YesterDesk.App.") + hash + "\\shell\\open\\command", "\"" + path + "\" \"%1\"");
    }
    // One extension or scheme; false when all are done.
    bool Step(const std::string &icons, const std::string &opener)
    {
        if (pending.empty()) return false;
        const Quiet quiet;
        const auto [key, type] = pending.back(); pending.pop_back();
        const bool scheme = key[0] != '.';
        if (!scheme) extensions.insert(key);
        const auto asks = [&](const std::string &command) { return Upper(command).find(Upper(opener)) != std::string::npos; };
        const std::string command = Command(key), now = Value(key), seen = Value(key, "YesterDesk.Seen"), picked = Id(command);
        std::string choice = First(choices, type);
        const bool automatic = now.size() > 10 && !strcasecmp(now.c_str() + now.size() - 10, "_auto_file"); // of "Open with"
        Last last = Latest(seen, choice, command, asks(command), automatic || !picked.empty() || (choice.empty() && !Stock(command)));
        GAppInfo *app = nullptr;
        if (last == Last::Windows && !picked.empty())
        {
            // A Linux program chosen in Windows is a choice for Linux as well.
            if ((app = G_APP_INFO(g_desktop_app_info_new(picked.c_str()))) && (choice == picked || g_app_info_set_as_default_for_type(app, type.c_str(), nullptr))) choice = picked;
            last = Last::Linux;
        }
        else if (last == Last::Linux) app = G_APP_INFO(g_desktop_app_info_new(choice.c_str()));
        if (!app && last != Last::Windows) app = Usual(type);
        const char *id = app ? g_app_info_get_id(app) : nullptr;
        const bool handled = Handled(key), windows = last == Last::Windows || !id || !strcmp(id, Own) || !strcmp(id, Guest) || (handled && Starts(id, "yesterdesk-") && strcmp(id, "yesterdesk-terminal.desktop"));
        if (windows)
        {
            if (asks(command)) { if (scheme) Restore(key); else if (Starts(now, "YesterDesk.")) { const std::string before = Value(key, "YesterDesk"); Apply(key, now, before.empty() ? "-" : before); } }
            if (handled && (last == Last::Windows || !id || !strcmp(id, Guest))) handed.insert(type);
        }
        else if (picked != id)
        {
            if (scheme) Take(key, opener, asks(command));
            else if (const std::string &wanted = Class(type, app, icons, opener); wanted != now) Apply(key, now, wanted);
        }
        if (app) g_object_unref(app);
        const std::string after = Command(key);
        if (!seen.empty() || !after.empty() || !choice.empty()) Put(key, Remember(choice, last == Last::Windows, after), "YesterDesk.Seen");
        return true;
    }
    static void Apply(const std::string &extension, const std::string &now, const std::string &to)
    {
        if (to.empty()) return;
        if (Starts(to, "YesterDesk.") && !Starts(now, "YesterDesk.")) Put(extension, now, "YesterDesk");
        Put(extension, to == "-" ? "" : to);
    }
    // What belongs to programs and types that are gone.
    void End()
    {
        const Quiet quiet;
        // Linux opens in Windows what Windows was chosen for, or has alone. A file
        // of this session: other desktops cannot reach Windows.
        bool changed = false;
        char **types = g_key_file_get_keys(session, "Default Applications", nullptr, nullptr);
        for (char **at = types; types && *at; ++at)
            if (!handed.count(*at) && First(session, *at) == Guest) changed |= g_key_file_remove_key(session, "Default Applications", *at, nullptr);
        g_strfreev(types);
        for (const auto &type : handed)
            if (First(session, type) != Guest) { g_key_file_set_string(session, "Default Applications", type.c_str(), (std::string(Guest) + ";").c_str()); changed = true; }
        if (GError *error = nullptr; changed && !g_key_file_save_to_file(session, session_path.c_str(), &error))
        { fprintf(stderr, "NEO98 desktop: %s\n", error->message); g_error_free(error); }
        auto &store = Registry::System();
        std::vector<std::string> gone, lost;
        unsigned key = 0;
        for (unsigned i = 0; !store.EnumKey(Classes(), i, key); ++i)
        {
            char path[1024];
            if (!store.Path(key, path, sizeof path)) continue;
            const char *slash = strrchr(path, '\\');
            const std::string name = slash ? slash + 1 : path;
            if (Starts(name, "YesterDesk.App.") && !programs.count(name)) gone.push_back(name);
            else if (name[0] == '.' && Starts(Value(name), "YesterDesk.") && !extensions.count(name)) lost.push_back(name);
        }
        for (const auto &name : gone) store.DeleteKey(Classes(), name.c_str());
        for (const auto &name : lost) { const std::string before = Value(name, "YesterDesk"); Apply(name, Value(name), before.empty() ? "-" : before); }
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
