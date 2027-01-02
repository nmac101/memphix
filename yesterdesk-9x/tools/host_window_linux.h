// SPDX-License-Identifier: GPL-2.0-or-later
// The toolkit (docs/TOOLKIT.md): windows with the controls of Windows, described
// in a few lines of text. This reads the description and keeps the values;
// LINUX.EXE shows each window (tools/host_devices/window.h). Yesterdesk has its own
// windows from it, and other programs over D-Bus or with the command yesterdesk-window.
#pragma once
#include "../src/host_devices_abi.h"
#include "../src/user.h"
#include "../src/x86_app.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <functional>
#include <gio/gio.h>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace LinuxWindow
{
inline std::string Coded(const std::string &text, const char *to, const char *from)
{
    gchar *made = g_convert_with_fallback(text.c_str(), gssize(text.size()), to, from, "?", nullptr, nullptr, nullptr);
    const std::string out = made ? made : ""; g_free(made); return out;
}
// Lines end in CR LF in Windows.
inline std::string ToWindows(const std::string &text)
{
    std::string out;
    for (const char c : Coded(text, "WINDOWS-1252", "UTF-8")) { if (c == '\n') out += '\r'; if (c != '\r') out += c; }
    return out;
}
inline std::string FromWindows(const char *text, size_t most)
{
    std::string out;
    for (const char c : std::string(text, strnlen(text, most))) if (c != '\r') out += c;
    return Coded(out, "UTF-8", "WINDOWS-1252");
}
// A word of the description, whatever is in it; and a text whose "&" is no underline.
inline std::string Quoted(const std::string &text) { gchar *made = g_shell_quote(text.c_str()); const std::string out = made; g_free(made); return out; }
inline std::string Plain(const std::string &text) { std::string out; for (const char c : text) { out += c; if (c == '&') out += c; } return out; }

// What the user did: a control has a new value, a button was pressed, or with
// `closed` the window is gone, by the button `name` or without one.
using Heard = std::function<void(const std::string &name, const std::string &value, bool closed)>;

class Windows
{
    struct Part { unsigned kind = 0, parent = 0, flags = 0; int low = 0, high = 100, wide = 0, lines = 0; std::string name, label, value; std::vector<std::string> items; };
    struct Change { unsigned part, what; std::string value; };
    struct Window { std::vector<Part> parts; std::deque<Change> changes; unsigned hwnd = 0, owner = 0; Heard heard; };
    std::map<unsigned, Window> open;
    unsigned last = 0;
    static constexpr size_t Most = 200, Rows = 4000, Text = 1000;

    static bool Number(const std::string &text, int &number)
    {
        char *end = nullptr; const long value = strtol(text.c_str(), &end, 0);
        if (text.empty() || *end || value < -1000000000 || value > 1000000000) return false;
        number = int(value); return true;
    }
    static bool Words(const std::string &line, std::vector<std::string> &words, std::string &error)
    {
        words.clear();
        gchar **made = nullptr; int count = 0; GError *wrong = nullptr;
        if (g_shell_parse_argv(line.c_str(), &count, &made, &wrong)) words.assign(made, made + count);
        else if (!g_error_matches(wrong, G_SHELL_ERROR, G_SHELL_ERROR_EMPTY_STRING)) error = wrong->message; // not a comment or an empty line
        g_clear_error(&wrong); g_strfreev(made);
        return error.empty();
    }
    // The value as the control takes it; false for one it cannot have.
    static bool Fits(const Part &part, std::string &value)
    {
        int number = 0;
        if (part.kind == AH_GUI_ICON)
        {
            static const std::pair<const char *, const char *> icons[] = {{"error", "32513"}, {"question", "32514"}, {"warning", "32515"}, {"information", "32516"}, {"windows", "32517"}};
            for (const auto &[name, id] : icons) if (value == name) { value = id; return true; }
            return false;
        }
        if (part.kind == AH_GUI_EDIT) return value.size() <= Text;
        if (part.kind == AH_GUI_CHECK || part.kind == AH_GUI_RADIO) return value == "0" || value == "1";
        if (part.kind == AH_GUI_LIST || part.kind == AH_GUI_COMBO) return Number(value, number) && number >= -1;
        if (part.kind == AH_GUI_SLIDER || part.kind == AH_GUI_PROGRESS) return Number(value, number) && number >= part.low && number <= part.high;
        return false;
    }
    bool Read(const std::string &description, Window &window, std::string &error)
    {
        static const std::map<std::string, unsigned> kinds = {{"window", AH_GUI_WINDOW}, {"row", AH_GUI_ROW}, {"column", AH_GUI_COLUMN}, {"group", AH_GUI_GROUP}, {"text", AH_GUI_TEXT},
            {"icon", AH_GUI_ICON}, {"line", AH_GUI_LINE}, {"button", AH_GUI_BUTTON}, {"check", AH_GUI_CHECK}, {"radio", AH_GUI_RADIO}, {"edit", AH_GUI_EDIT}, {"list", AH_GUI_LIST},
            {"combo", AH_GUI_COMBO}, {"slider", AH_GUI_SLIDER}, {"progress", AH_GUI_PROGRESS}};
        static const std::map<std::string, unsigned> flags = {{"disabled", AH_GUI_DISABLED}, {"default", AH_GUI_DEFAULT}, {"cancel", AH_GUI_CANCEL}, {"stays", AH_GUI_STAYS},
            {"password", AH_GUI_PASSWORD}, {"readonly", AH_GUI_READONLY}, {"wide", AH_GUI_WIDE}, {"right", AH_GUI_RIGHT}, {"center", AH_GUI_CENTER}, {"quiet", AH_GUI_QUIET}};
        std::vector<unsigned> inside{0};
        std::istringstream lines(description); std::string line; std::vector<std::string> words;
        unsigned number = 0;
        const auto wrong = [&](const std::string &why) { error = "line " + std::to_string(number) + ": " + why; return false; };
        while (std::getline(lines, line))
        {
            ++number;
            if (!Words(line, words, error)) return wrong(error);
            if (words.empty()) continue;
            auto &parts = window.parts;
            if (words[0] == "end") { if (inside.size() < 2) return wrong("nothing to end"); inside.pop_back(); continue; }
            if (words[0] == "item")
            {
                if (words.size() != 2 || parts.empty() || (parts.back().kind != AH_GUI_LIST && parts.back().kind != AH_GUI_COMBO)) return wrong("an item has one text and comes after a list or a combo");
                if (parts.back().items.size() == Rows) return wrong("too many items");
                parts.back().items.push_back(words[1]); continue;
            }
            const auto kind = kinds.find(words[0]);
            if (kind == kinds.end()) return wrong("no such control: " + words[0]);
            if ((kind->second == AH_GUI_WINDOW) != parts.empty()) return wrong("the first line is the window, and only that one");
            if (parts.size() == Most) return wrong("too many controls");
            Part part; part.kind = kind->second; part.parent = inside.back(); part.lines = part.kind == AH_GUI_LIST ? 8 : 1;
            size_t next = 1;
            const bool labelled = part.kind == AH_GUI_WINDOW || part.kind == AH_GUI_GROUP || part.kind == AH_GUI_TEXT || part.kind == AH_GUI_BUTTON || part.kind == AH_GUI_CHECK || part.kind == AH_GUI_RADIO;
            if (labelled) { if (words.size() < 2) return wrong("a text is missing"); part.label = words[next++]; }
            if (part.kind == AH_GUI_ICON) { if (words.size() < 2) return wrong("which icon?"); part.value = words[next++]; }
            for (; next < words.size(); ++next)
            {
                const size_t is = words[next].find('=');
                const std::string name = words[next].substr(0, is), value = is == std::string::npos ? "" : words[next].substr(is + 1);
                if (is == std::string::npos) { const auto flag = flags.find(name); if (flag == flags.end()) return wrong("no such word: " + name); part.flags |= flag->second; continue; }
                int *const into = name == "min" ? &part.low : name == "max" ? &part.high : name == "width" ? &part.wide : name == "lines" ? &part.lines : nullptr;
                if (name == "name") part.name = value;
                else if (name == "value") part.value = value;
                else if (name == "owner" && part.kind == AH_GUI_WINDOW) { int id = 0; if (!Number(value, id)) return wrong("no window: " + value); window.owner = owner ? owner(unsigned(id)) : 0; }
                else if (!into || !Number(value, *into)) return wrong("no such setting: " + words[next]);
            }
            if (part.low > part.high || part.wide < 0 || part.wide > 2000 || part.lines < 1 || part.lines > 50) return wrong("a number is out of range");
            if (part.label.size() > Text) return wrong("the text is too long");
            if (!part.value.empty() && !Fits(part, part.value)) return wrong("it cannot have the value " + part.value);
            for (const auto &each : parts) if (!part.name.empty() && each.name == part.name) return wrong("two are called " + part.name);
            parts.push_back(std::move(part));
            if (kind->second == AH_GUI_ROW || kind->second == AH_GUI_COLUMN || kind->second == AH_GUI_GROUP) inside.push_back(unsigned(parts.size()) - 1);
        }
        if (window.parts.empty()) { error = "there is no window"; return false; }
        return true;
    }
    void Queue(Window &window, unsigned part, unsigned what, const std::string &value = "")
    {
        // Only the newest of a value that changes faster than Windows shows it.
        for (auto &each : window.changes) if (each.part == part && each.what == what) { each.value = value; return; }
        window.changes.push_back({part, what, value});
        if (window.hwnd) User::PostMessage(window.hwnd, 0x401, 0, 0);
    }
    static void Long(AH_Desktop &out, const std::string &text) { snprintf(reinterpret_cast<char *>(out.pixels), sizeof out.pixels, "%s", ToWindows(text).c_str()); }

  public:
    std::function<bool(unsigned)> start;        // LINUX.EXE for this one
    std::function<unsigned(unsigned)> owner;    // the window of Windows around one of X11

    // 0 with the reason in `error`.
    unsigned Open(const std::string &description, Heard heard, std::string &error)
    {
        Window window;
        if (!Read(description, window, error)) return 0;
        window.heard = std::move(heard);
        const unsigned id = ++last;
        open.emplace(id, std::move(window));
        if (start && start(id)) return id;
        open.erase(id); error = "Windows is not running"; return 0;
    }
    // One line: `set NAME value=.. text=.. enabled=..`, or `items NAME "one" "two"`.
    bool Set(unsigned id, const std::string &line, std::string &error)
    {
        const auto at = open.find(id); std::vector<std::string> words;
        if (at == open.end()) { error = "the window is closed"; return false; }
        if (!Words(line, words, error)) return false;
        if (words.empty()) return true;
        auto &parts = at->second.parts;
        unsigned part = 0;
        while (part < parts.size() && (words.size() < 2 || words[1].empty() || parts[part].name != words[1])) ++part;
        if ((words[0] != "set" && words[0] != "items") || part == parts.size()) { error = "no such control: " + line; return false; }
        Part &to = parts[part];
        if (words[0] == "items")
        {
            if ((to.kind != AH_GUI_LIST && to.kind != AH_GUI_COMBO) || words.size() - 2 > Rows) { error = "it has no items"; return false; }
            to.items.assign(words.begin() + 2, words.end()); to.value = "-1";
            auto &changes = at->second.changes; // a value from before is of the items before
            changes.erase(std::remove_if(changes.begin(), changes.end(), [&](const Change &each) { return each.part == part && each.what == AH_GUI_SET_VALUE; }), changes.end());
            Queue(at->second, part, AH_GUI_SET_ITEMS);
            return true;
        }
        for (size_t i = 2; i < words.size(); ++i)
        {
            const size_t is = words[i].find('=');
            const std::string name = words[i].substr(0, is);
            std::string value = is == std::string::npos ? "" : words[i].substr(is + 1);
            if (name == "text" && value.size() <= Text) { if (to.label != value) { to.label = value; Queue(at->second, part, AH_GUI_SET_LABEL, value); } }
            else if (name == "enabled" && (value == "0" || value == "1")) Queue(at->second, part, AH_GUI_SET_ENABLED, value);
            else if (name == "value" && Fits(to, value)) { Keep(parts, part, value); Queue(at->second, part, AH_GUI_SET_VALUE, value); }
            else { error = "it cannot have " + words[i]; return false; }
        }
        return true;
    }
    std::string Value(unsigned id, const std::string &name) const
    {
        const auto at = open.find(id);
        if (at != open.end()) for (const auto &part : at->second.parts) if (part.name == name) return part.value;
        return "";
    }
    bool Showing(unsigned id) const { return open.count(id); }
    void Front(unsigned id) { const auto at = open.find(id); if (at != open.end() && at->second.hwnd) X86::Application::RequestForeground(at->second.hwnd); }
    // Without a word to the one who opened it.
    void Close(unsigned id)
    {
        const auto at = open.find(id);
        if (at == open.end()) return;
        const unsigned hwnd = at->second.hwnd;
        open.erase(at);
        if (hwnd) User::PostMessage(hwnd, 0x401, 0, 0);
    }
    void End(unsigned id, unsigned button = 0)
    {
        const auto at = open.find(id);
        if (at == open.end()) return;
        const Window window = std::move(at->second); open.erase(at);
        if (window.heard) window.heard(button < window.parts.size() ? window.parts[button].name : "", "", true);
    }
    // Windows went, and its windows with it.
    void EndAll() { while (!open.empty()) End(open.begin()->first); }
    unsigned Exchange(const AH_Desktop &in, AH_Desktop &out)
    {
        const auto at = open.find(in.id);
        if (at == open.end()) return 87;
        Window &window = at->second;
        if (in.op == AH_DESK_GUI_END) { End(in.id, in.parent); return 0; }
        if (in.op == AH_DESK_GUI_NEXT)
        {
            if (window.changes.empty()) return 0;
            const Change change = window.changes.front(); window.changes.pop_front();
            out.parent = change.part; out.flags = change.what; Long(out, change.value);
            return 0;
        }
        if (in.op == AH_DESK_GUI_OPENED) { window.hwnd = in.hwnd; return 0; }
        if (in.parent >= window.parts.size()) return 87;
        const Part &part = window.parts[in.parent];
        if (in.op == AH_DESK_GUI_ITEM)
        {
            if (in.flags >= part.items.size()) return 18;
            Long(out, part.items[in.flags]); return 0;
        }
        if (in.op == AH_DESK_GUI_CHANGED)
        {
            const std::string value = FromWindows(reinterpret_cast<const char *>(in.pixels), sizeof in.pixels), name = part.name;
            if (part.kind != AH_GUI_BUTTON) Keep(window.parts, in.parent, value);
            if (const Heard heard = window.heard; heard && !name.empty()) heard(name, value, false); // it may close the window
            return 0;
        }
        out.flags = part.flags; out.w = part.wide;
        Long(out, part.kind == AH_GUI_EDIT ? part.value : part.label);
        if (!in.parent) { out.id = unsigned(window.parts.size()) - 1; out.hwnd = window.owner; return 0; }
        out.id = part.kind; out.hwnd = part.parent; out.x = part.low; out.y = part.high; out.h = part.lines;
        if (part.kind != AH_GUI_EDIT) snprintf(out.text, sizeof out.text, "%s", part.value.c_str());
        return 0;
    }

    // --- For other programs: io.github.nmac101.Yesterdesk.Toolkit --------------------------------
    // Event goes to the program that opened the window; when that leaves the bus, its windows close.
    static constexpr const char *Interface = "io.github.nmac101.Yesterdesk.Toolkit", *Path = "/io/github/nmac101/Yesterdesk/Toolkit";
    void Serve(GDBusConnection *bus)
    {
        static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='io.github.nmac101.Yesterdesk.Toolkit'>"
            "<method name='Open'><arg name='description' type='s' direction='in'/><arg name='window' type='u' direction='out'/></method>"
            "<method name='Change'><arg name='window' type='u' direction='in'/><arg name='line' type='s' direction='in'/></method>"
            "<method name='Close'><arg name='window' type='u' direction='in'/></method>"
            "<signal name='Event'><arg name='window' type='u'/><arg name='name' type='s'/><arg name='value' type='s'/><arg name='closed' type='b'/></signal></interface></node>", nullptr);
        static const GDBusInterfaceVTable table = {[](GDBusConnection *bus, const char *sender, const char *, const char *, const char *name, GVariant *arguments, GDBusMethodInvocation *call, gpointer to) {
                static_cast<Windows *>(to)->Asked(bus, sender, name, arguments, call); }, nullptr, nullptr, {}};
        g_dbus_connection_register_object(bus, Path, node->interfaces[0], &table, this, nullptr, nullptr);
        g_bus_own_name_on_connection(bus, Interface, G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);
    }

  private:
    struct Caller { std::string name; guint watch; };
    std::map<unsigned, Caller> callers; // by window
    void Left(unsigned id) { if (const auto at = callers.find(id); at != callers.end()) { g_bus_unwatch_name(at->second.watch); callers.erase(at); } }
    void Asked(GDBusConnection *bus, const char *sender, const std::string &method, GVariant *arguments, GDBusMethodInvocation *call)
    {
        const auto refuse = [&](const std::string &why) { g_dbus_method_invocation_return_dbus_error(call, "io.github.nmac101.Yesterdesk.Toolkit.Error", why.c_str()); };
        std::string error; const char *text = ""; guint32 id = 0;
        if (method == "Open")
        {
            g_variant_get(arguments, "(&s)", &text);
            if (strlen(text) > 1 << 20) return refuse("the description is too long");
            auto mine = std::make_shared<unsigned>(0);
            *mine = id = Open(text, [this, bus, mine, to = std::string(sender)](const std::string &name, const std::string &value, bool closed) {
                if (*mine) g_dbus_connection_emit_signal(bus, to.c_str(), Path, Interface, "Event", g_variant_new("(ussb)", *mine, name.c_str(), value.c_str(), closed), nullptr);
                if (closed) Left(*mine);
            }, error);
            if (!id) return refuse(error);
            struct Gone { Windows *windows; unsigned id; };
            callers[id] = {sender, g_bus_watch_name_on_connection(bus, sender, G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr,
                [](GDBusConnection *, const char *, gpointer data) { const Gone gone = *static_cast<Gone *>(data); gone.windows->Close(gone.id); gone.windows->Left(gone.id); },
                new Gone{this, id}, [](gpointer data) { delete static_cast<Gone *>(data); })};
            g_dbus_method_invocation_return_value(call, g_variant_new("(u)", id));
            return;
        }
        if (method == "Change") g_variant_get(arguments, "(u&s)", &id, &text); else g_variant_get(arguments, "(u)", &id);
        if (const auto at = callers.find(id); at == callers.end() || at->second.name != sender) return refuse("the window is closed");
        if (method == "Close") { Close(id); Left(id); }
        else if (!Set(id, text, error)) return refuse(error);
        g_dbus_method_invocation_return_value(call, nullptr);
    }
    // Of a group of radio buttons only one is set.
    static void Keep(std::vector<Part> &parts, unsigned part, const std::string &value)
    {
        if (parts[part].kind == AH_GUI_RADIO && value == "1") for (auto &each : parts) if (each.kind == AH_GUI_RADIO && each.parent == parts[part].parent) each.value = "0";
        parts[part].value = value;
    }
};
inline Windows windows;
}
