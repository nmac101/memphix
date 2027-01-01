// SPDX-License-Identifier: GPL-2.0-or-later
// The file dialogs and message boxes of Windows for Linux programs. A program asks the portal of
// its desktop for one (org.freedesktop.portal.FileChooser); this is the half
// behind it, and a LINUX.EXE of its own shows Open, Save As or Browse for Folder.
// tools/yesterdesk/message-box asks for the message boxes.
// shortcut: a program that takes its question back leaves the dialog open; the
// answer goes nowhere then. Request.Close when somebody meets that.
#pragma once
#include "../src/host_devices_abi.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gio/gio.h>
#include <map>
#include <string>
#include <unistd.h>
#include <vector>
namespace LinuxDialog
{
// "*.[pP][nN][gG]" of GTK as "*.png": Windows does not tell the cases apart.
inline std::string Plain(const std::string &glob)
{
    if (glob == "*") return "*.*";
    std::string out;
    for (size_t i = 0; i < glob.size(); ++i)
    {
        const size_t end = glob[i] == '[' ? glob.find(']', i + 1) : std::string::npos;
        if (end == std::string::npos) { out += glob[i]; continue; }
        const std::string set = glob.substr(i + 1, end - i - 1);
        if (set.size() == 1 || (set.size() == 2 && g_ascii_tolower(set[0]) == g_ascii_tolower(set[1]))) out += char(g_ascii_tolower(set[0]));
        else out += '?';
        i = end;
    }
    return out;
}
// The extensions of a MIME type, or of all below "image/*".
inline std::vector<std::string> Extensions(const std::string &type)
{
    static const std::vector<std::pair<std::string, std::string>> known = [] {
        std::vector<std::pair<std::string, std::string>> list;
        std::vector<std::string> folders{g_get_user_data_dir()};
        for (const char *const *at = g_get_system_data_dirs(); *at; ++at) folders.push_back(*at);
        for (const auto &folder : folders)
        {
            std::ifstream file(folder + "/mime/globs2"); // weight:type:glob
            for (std::string line; std::getline(file, line);)
            {
                const size_t a = line.find(':'), b = line.find(':', a + 1);
                if (line[0] == '#' || b == std::string::npos || line.compare(b + 1, 2, "*.")) continue;
                list.emplace_back(line.substr(a + 1, b - a - 1), line.substr(b + 1, line.find(':', b + 1) - b - 1));
            }
        }
        return list;
    }();
    if (type == "application/octet-stream" || type == "*/*") return {"*.*"};
    std::vector<std::string> out;
    const bool all = type.size() > 2 && !type.compare(type.size() - 2, 2, "/*");
    for (const auto &[name, glob] : known)
        if (all ? !name.compare(0, type.size() - 1, type, 0, type.size() - 1) : name == type) out.push_back(glob);
    return out;
}
// What one filter shows, as Windows has it; no longer than `most`.
inline std::string Patterns(GVariant *filter, size_t most = 1000)
{
    std::string out;
    const auto add = [&](const std::string &one) {
        if (one.empty() || one.find_first_of(";|") != std::string::npos || (";" + out + ";").find(";" + one + ";") != std::string::npos ||
            out.size() + one.size() + 1 > most) return;
        out += (out.empty() ? "" : ";") + one;
    };
    GVariant *rules = g_variant_get_child_value(filter, 1);
    for (gsize i = 0; i < g_variant_n_children(rules); ++i)
    {
        unsigned kind = 0; const char *text = "";
        g_variant_get_child(rules, i, "(u&s)", &kind, &text);
        if (!kind) add(Plain(text));
        else for (const auto &one : Extensions(text)) add(Plain(one));
    }
    g_variant_unref(rules);
    return out.empty() ? "*.*" : out;
}
class Dialogs
{
    struct Asked
    {
        GDBusMethodInvocation *invocation;
        GVariant *options;
        std::string title, folder, name, text;
        unsigned type = 0, flags = 0, owner = 0, filter = 0;
        std::vector<GVariant *> filters;
        std::vector<std::string> chosen;
        std::function<void(unsigned, const std::string &)> done; // YesterDesk itself asks
    };
    std::map<unsigned, Asked> open;
    unsigned last = 0;
    std::string place; // where the last dialog ended

    static std::string Bytes(GVariant *options, const char *key)
    {
        GVariant *value = g_variant_lookup_value(options, key, G_VARIANT_TYPE_BYTESTRING);
        const std::string text = value ? g_variant_get_bytestring(value) : "";
        if (value) g_variant_unref(value);
        return text;
    }
    bool Begin(Asked &&asked)
    {
        const unsigned id = ++last;
        open.emplace(id, std::move(asked));
        if (start && start(id)) return true;
        End(id, 2);
        return false;
    }
    void Ask(const char *method, GVariant *arguments, GDBusMethodInvocation *invocation)
    {
        const char *window = "", *title = ""; GVariant *options = nullptr;
        g_variant_get(arguments, "(&o&s&s&s@a{sv})", nullptr, nullptr, &window, &title, &options);
        Asked asked{invocation, options, title};
        gboolean multiple = FALSE, directory = FALSE;
        g_variant_lookup(options, "multiple", "b", &multiple);
        g_variant_lookup(options, "directory", "b", &directory);
        const bool several = !strcmp(method, "SaveFiles");
        asked.flags = (!strcmp(method, "SaveFile") ? AH_DIALOG_SAVE : 0) | (directory || several ? AH_DIALOG_FOLDER : 0) | (multiple ? AH_DIALOG_SEVERAL : 0);
        if (!strncmp(window, "x11:", 4)) asked.owner = unsigned(strtoul(window + 4, nullptr, 16));
        const std::string file = Bytes(options, "current_file");
        asked.folder = file.empty() ? Bytes(options, "current_folder") : std::filesystem::path(file).parent_path().string();
        const char *name = nullptr;
        if (g_variant_lookup(options, "current_name", "&s", &name)) asked.name = name;
        else if (!file.empty()) asked.name = std::filesystem::path(file).filename();
        for (const std::string &other : {place, std::string(getenv("YESTERDESK_DOCUMENTS") ? getenv("YESTERDESK_DOCUMENTS") : ""), std::string(g_get_home_dir())})
            if (!g_file_test(asked.folder.c_str(), G_FILE_TEST_IS_DIR)) asked.folder = other;
        GVariant *current = g_variant_lookup_value(options, "current_filter", G_VARIANT_TYPE("(sa(us))"));
        if (GVariant *list = g_variant_lookup_value(options, "filters", G_VARIANT_TYPE("a(sa(us))")))
        {
            for (gsize i = 0; i < g_variant_n_children(list) && i < 64; ++i)
            {
                asked.filters.push_back(g_variant_get_child_value(list, i));
                if (current && g_variant_equal(current, asked.filters.back())) asked.filter = unsigned(i);
            }
            g_variant_unref(list);
        }
        if (current && asked.filters.empty()) asked.filters.push_back(current);
        else if (current) g_variant_unref(current);
        Begin(std::move(asked));
    }

    void Show(GVariant *arguments, GDBusMethodInvocation *invocation)
    {
        const char *title = "", *text = "";
        Asked asked{invocation, nullptr, ""};
        g_variant_get(arguments, "(&s&suu)", &title, &text, &asked.type, &asked.owner);
        asked.title = title; asked.text = ansi(text);
        asked.flags = AH_DIALOG_MESSAGE;
        Begin(std::move(asked));
    }

  public:
    std::function<void(GDBusConnection *)> served, named;               // on the bus; and with the name of the portal
    using Done = std::function<void(unsigned answer, const std::string &file)>; // 0 when it was closed or could not be shown
    // For YesterDesk itself: a message box, of a type of MessageBox; false when it could not be shown...
    bool Message(const std::string &title, const std::string &text, unsigned type, Done done)
    {
        Asked asked{nullptr, nullptr, title};
        asked.text = ansi(text); asked.type = type; asked.flags = AH_DIALOG_MESSAGE; asked.done = std::move(done);
        return Begin(std::move(asked));
    }
    // ...and Open or Browse for Folder; `patterns` as in "*.sf2".
    void Choose(const std::string &title, bool directory, const std::vector<std::pair<std::string, std::string>> &patterns, Done done)
    {
        Asked asked{nullptr, nullptr, title};
        asked.flags = directory ? AH_DIALOG_FOLDER : 0; asked.done = std::move(done);
        asked.folder = place.empty() ? g_get_home_dir() : place;
        for (const auto &[name, pattern] : patterns) asked.filters.push_back(g_variant_ref_sink(g_variant_new_parsed("(%s, [(uint32 0, %s)])", name.c_str(), pattern.c_str())));
        Begin(std::move(asked));
    }
    std::function<bool(unsigned)> start;                                // LINUX.EXE for this one
    std::function<unsigned(unsigned)> owner;                            // the window of Windows around one of X11
    std::function<bool(const std::string &, std::string &)> guest, host; // paths of the other side
    std::function<std::string(const std::string &)> ansi;
    // 0 chosen, 1 cancelled, 2 it could not be shown.
    void End(unsigned id, unsigned code, unsigned filter = 0)
    {
        const auto at = open.find(id);
        if (at == open.end()) return;
        Asked asked = std::move(at->second); open.erase(at);
        if (asked.done)
        {
            for (GVariant *one : asked.filters) g_variant_unref(one);
            const std::string file = asked.chosen.empty() ? "" : asked.chosen[0];
            if (!file.empty()) place = asked.flags & AH_DIALOG_FOLDER ? file : std::filesystem::path(file).parent_path().string();
            asked.done(code ? 0 : asked.flags & AH_DIALOG_MESSAGE ? filter : !file.empty(), file);
            return;
        }
        if (asked.flags & AH_DIALOG_MESSAGE)
        {
            g_dbus_method_invocation_return_value(asked.invocation, g_variant_new("(u)", code ? 0 : filter));
            return;
        }
        GVariantBuilder results, uris;
        g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_init(&uris, G_VARIANT_TYPE("as"));
        if (!code && asked.chosen.empty()) code = 1;
        if (!code)
        {
            const std::filesystem::path first = asked.chosen[0];
            place = asked.flags & AH_DIALOG_FOLDER ? first.string() : first.parent_path().string();
            std::vector<std::string> files;
            if (GVariant *names = g_variant_lookup_value(asked.options, "files", G_VARIANT_TYPE("aay")))
            {
                for (gsize i = 0; i < g_variant_n_children(names); ++i)
                {
                    GVariant *one = g_variant_get_child_value(names, i);
                    files.push_back((first / std::filesystem::path(g_variant_get_bytestring(one)).filename()).string());
                    g_variant_unref(one);
                }
                g_variant_unref(names);
            }
            for (const auto &file : files.empty() ? asked.chosen : files)
                if (gchar *uri = g_filename_to_uri(file.c_str(), nullptr, nullptr)) { g_variant_builder_add(&uris, "s", uri); g_free(uri); }
            if (filter < asked.filters.size()) g_variant_builder_add(&results, "{sv}", "current_filter", asked.filters[filter]);
            g_variant_builder_add(&results, "{sv}", "writable", g_variant_new_boolean(TRUE));
            // The extra questions of a program keep the answer it proposes.
            if (GVariant *choices = g_variant_lookup_value(asked.options, "choices", G_VARIANT_TYPE("a(ssa(ss)s)")))
            {
                GVariantBuilder answers; g_variant_builder_init(&answers, G_VARIANT_TYPE("a(ss)"));
                for (gsize i = 0; i < g_variant_n_children(choices); ++i)
                {
                    const char *key = "", *answer = "";
                    g_variant_get_child(choices, i, "(&s&s@a(ss)&s)", &key, nullptr, nullptr, &answer);
                    g_variant_builder_add(&answers, "(ss)", key, answer);
                }
                g_variant_builder_add(&results, "{sv}", "choices", g_variant_builder_end(&answers));
                g_variant_unref(choices);
            }
        }
        g_variant_builder_add(&results, "{sv}", "uris", g_variant_builder_end(&uris));
        g_dbus_method_invocation_return_value(asked.invocation, g_variant_new("(ua{sv})", code, &results));
        for (GVariant *one : asked.filters) g_variant_unref(one);
        g_variant_unref(asked.options);
    }
    // Windows went, and its dialogs with it.
    void EndAll() { while (!open.empty()) End(open.begin()->first, 2); }
    // LINUX.EXE asks about its dialog, or tells what was chosen.
    unsigned Exchange(const AH_Desktop &in, AH_Desktop &out)
    {
        const auto at = open.find(in.id);
        if (at == open.end()) return 87;
        Asked &asked = at->second;
        const auto text = [&](const std::string &utf8) { snprintf(out.text, sizeof out.text, "%s", ansi(utf8).c_str()); };
        if (in.op == AH_DESK_DIALOG_END) { End(in.id, in.flags ? 0 : 1, in.parent); return 0; }
        if (in.op == AH_DESK_DIALOG_FILE)
        {
            std::string path;
            if (!host(std::string(in.text, strnlen(in.text, sizeof in.text)), path)) return 3;
            const std::string folder = asked.flags & AH_DIALOG_FOLDER ? path : std::filesystem::path(path).parent_path().string();
            if (asked.flags & AH_DIALOG_SAVE && access(access(path.c_str(), F_OK) ? folder.c_str() : path.c_str(), W_OK)) return 5;
            asked.chosen.push_back(path);
            return 0;
        }
        if (asked.flags & AH_DIALOG_MESSAGE)
        {
            if (!in.parent) { text(asked.title); out.flags = asked.flags; out.hwnd = owner(asked.owner); out.w = int(asked.type); }
            else snprintf(reinterpret_cast<char *>(out.pixels), sizeof out.pixels, "%s", asked.text.c_str());
            return 0;
        }
        std::string path;
        switch (in.parent)
        {
        case 0: text(asked.title); out.flags = asked.flags; out.hwnd = owner(asked.owner); out.w = int(asked.filters.size()); out.h = int(asked.filter); break;
        case 1: if (guest(asked.folder, path)) snprintf(out.text, sizeof out.text, "%s", path.c_str()); break; // in the letters of Windows already
        case 2: if (!asked.name.empty()) snprintf(out.text, sizeof out.text, "%s", guest(asked.folder + "/" + asked.name, path) ? path.substr(path.rfind('\\') + 1).c_str() : ansi(asked.name).c_str()); break;
        default:
            if (in.parent - 3 >= asked.filters.size()) return 87;
            const char *name = ""; g_variant_get_child(asked.filters[in.parent - 3], 0, "&s", &name);
            text(name);
            snprintf(reinterpret_cast<char *>(out.pixels), sizeof out.pixels, "%s", ansi(Patterns(asked.filters[in.parent - 3])).c_str());
        }
        return 0;
    }
    void Serve()
    {
        g_bus_own_name(G_BUS_TYPE_SESSION, "org.freedesktop.impl.portal.desktop.yesterdesk", G_BUS_NAME_OWNER_FLAGS_NONE, [](GDBusConnection *bus, const char *, gpointer data) {
            static const std::string method = "<arg type='o' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='in'/>"
                                              "<arg type='a{sv}' direction='in'/><arg type='u' direction='out'/><arg type='a{sv}' direction='out'/></method>";
            static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(("<node><interface name='org.freedesktop.impl.portal.FileChooser'><method name='OpenFile'>" + method +
                "<method name='SaveFile'>" + method + "<method name='SaveFiles'>" + method + "</interface><interface name='org.yesterdesk.MessageBox'><method name='Show'>"
                "<arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='u' direction='in'/><arg type='u' direction='in'/><arg type='u' direction='out'/></method></interface></node>").c_str(), nullptr);
            static const GDBusInterfaceVTable table = {[](GDBusConnection *, const char *, const char *, const char *, const char *name, GVariant *arguments,
                                                          GDBusMethodInvocation *invocation, gpointer to) {
                                                           if (!strcmp(name, "Show")) static_cast<Dialogs *>(to)->Show(arguments, invocation);
                                                           else static_cast<Dialogs *>(to)->Ask(name, arguments, invocation); },
                                                       nullptr, nullptr, {}};
            for (int i = 0; i < 2; ++i) g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop", node->interfaces[i], &table, data, nullptr, nullptr);
            if (const auto &more = static_cast<Dialogs *>(data)->served) more(bus);
        }, [](GDBusConnection *bus, const char *, gpointer data) { if (const auto &ready = static_cast<Dialogs *>(data)->named) ready(bus); }, nullptr, this, nullptr);
    }
};
inline Dialogs dialogs;
}
