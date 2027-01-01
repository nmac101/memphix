// SPDX-License-Identifier: GPL-2.0-or-later
// The windows and controls of Windows for programs that drive the session
// (yesterdesk-shared/automation/session.h): read from USER, and used with the messages a
// program would post, so neither the mouse nor the keyboard moves.
#pragma once
#include "host_window_linux.h"
#include "../../yesterdesk-shared/automation/session.h"
#include "../src/host_devices_abi.h"
#include "../src/user.h"
#include "../src/win98_frame_control.h"
#include "../src/win98_menu.h"
#include "../src/x86_app.h"
#include "host_tray_linux.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include <gio/gio.h>
#include <string>
#include <vector>

namespace LinuxAutomation
{
inline std::function<bool(const std::string &)> run; // a Linux program; the host sets it

using LinuxWindow::Coded;
inline std::string Class(unsigned h) { char name[128] = {}; User::GetClassName(h, name, sizeof name); return name; }
inline std::string Text(unsigned h)
{
    std::vector<char> text(User::TextLength(h) + 1); User::GetWindowText(h, text.data(), unsigned(text.size())); return text.data();
}
inline std::string Hex(unsigned h) { char text[16]; snprintf(text, sizeof text, "%x", h); return text; }
inline std::string Lower(std::string text) { for (char &c : text) c = g_ascii_tolower(c); return text; }
// "&Open...\tCtrl+O" is "Open...".
inline std::string Label(std::string text)
{
    text.resize(std::min(text.size(), text.find('\t'))); text.erase(std::remove(text.begin(), text.end(), '&'), text.end()); return text;
}
inline std::string ItemText(unsigned menu, unsigned index)
{
    char text[256] = {}; Win98Menu::Info info; info.mask = 0x40; info.text = reinterpret_cast<Win98Menu::P>(text); info.length = sizeof text;
    return User::MenuItemInfo(menu, index, 0x400, info, 0) ? Label(text) : "";
}
inline void Menu(std::string &out, unsigned menu, unsigned depth)
{
    const unsigned count = User::IsMenu(menu) ? User::MenuItemCount(menu) : 0;
    for (unsigned i = 0; i < count && depth < 8; ++i)
    {
        const std::string text = ItemText(menu, i); const unsigned below = User::GetSubMenu(menu, i), state = User::MenuState(menu, i, 0x400);
        if (text.empty() && !below) continue;
        out += std::string(depth * 2, ' ') + "menu \"" + text + "\"" + (state & 3 ? " disabled" : "") + (!below && state & 8 ? " checked" : "") + "\n";
        if (below) Menu(out, below, depth + 1);
    }
}
// The rows of a list come from LINUX.EXE, one after the other, and the caller
// waits for the last. Nothing else does: a program that hangs holds nothing up.
inline std::function<bool(const AH_Desktop &)> ask;
inline Then waiting;
inline std::string rows;
// Where a row is, asked before the pointer goes there.
inline std::function<void()> looked;
inline AH_Desktop row_at;
inline void Row(const AH_Desktop &row)
{
    if (looked) { row_at = row; return; }
    std::string text(row.text, strnlen(row.text, sizeof row.text));
    for (char &c : text) if (c == '\r' || c == '\n') c = ' ';
    rows += std::string(std::min(row.parent, 64u) * 2, ' ') + "row " + std::to_string(row.id) + " \"" + text + "\"";
    if (row.w > 0) { char place[80]; snprintf(place, sizeof place, " inside at %d,%d size %dx%d", row.x, row.y, row.w, row.h); rows += place; }
    rows += std::string(row.flags & AH_ROW_SELECTED ? " selected" : "") + (row.flags & AH_ROW_DISABLED ? " disabled" : "") + (row.flags & AH_ROW_CLOSED ? " closed" : "") + "\n";
}
inline void RowsEnd(bool answered)
{
    if (looked) return std::exchange(looked, nullptr)();
    if (waiting) std::exchange(waiting, nullptr)(answered ? "ok\n" + rows : "error: the program does not answer");
    rows.clear();
}
inline unsigned Kind(unsigned h)
{
    static const struct { const char *name; unsigned kind; } names[] = {{"syslistview", AH_ROWS_LISTVIEW}, {"systreeview", AH_ROWS_TREE}, {"systabcontrol", AH_ROWS_TABS},
        {"toolbarwindow", AH_ROWS_TOOLBAR}, {"listbox", AH_ROWS_LISTBOX}, {"comboboxex", 0}, {"combobox", AH_ROWS_COMBO}, {"combolbox", AH_ROWS_LISTBOX}, {"statusbar", AH_ROWS_STATUS}};
    const std::string own = Lower(Class(h));
    for (const auto &each : names) if (own.find(each.name) != std::string::npos) return each.kind;
    return 0;
}
inline std::string Line(unsigned h)
{
    Gdi::RECT r{}; User::GetWindowRect(h, &r);
    const unsigned style = User::Style(h);
    std::string text = User::IsEdit(h) && style & 0x20 ? "(password)" : Text(h);
    for (char &c : text) if (c == '\r' || c == '\n') c = ' ';
    if (text.size() > 200) text = text.substr(0, 200) + "...";
    char place[96]; snprintf(place, sizeof place, " at %d,%d size %dx%d", r.left, r.top, r.right - r.left, r.bottom - r.top);
    std::string out = "[" + Hex(h) + "] " + Class(h) + " \"" + text + "\"" + place;
    if (!User::IsEnabled(h)) out += " disabled";
    if (style & 0x20000000u && !(style & 0x40000000u)) out += " minimized";
    if (User::IsButton(h)) { const unsigned check = User::ControlMessage(h, 0xf0, 0, 0); if (check) out += check == 1 ? " checked" : " mixed"; }
    if (Kind(h)) out += " rows";
    if (h == User::ForegroundActiveWindow()) out += " active";
    if (h == User::GetFocus()) out += " focus";
    return out + "\n";
}
// The menu of a window, or the one that an open menu is.
inline unsigned OpenMenu(unsigned h) { const unsigned popup = User::PopupMenuOfWindow(h); return popup ? popup : User::GetMenu(h); }
inline void Tree(std::string &out, unsigned h, unsigned depth)
{
    out += std::string(depth * 2, ' ') + Line(h);
    if (!(User::Style(h) & 0x40000000u)) Menu(out, OpenMenu(h), depth + 1);
    for (unsigned child = User::GetWindow(h, 5); child && depth < 32; child = User::GetWindow(child, 2))
        if (User::IsVisible(child)) Tree(out, child, depth + 1);
}
inline void Post(unsigned h, unsigned message, unsigned wp = 0, unsigned lp = 0) { User::PostMessage(h, message, wp, lp); }
inline std::function<void(int &, int &)> on_screen; // from the picture of Windows to the screen; the host sets it
// Chooses an item; with `where`, only tells its place in the open menu or the menu bar.
inline std::string Pick(unsigned h, const std::string &path, bool where = false)
{
    unsigned menu = OpenMenu(h);
    for (size_t from = 0;;)
    {
        const size_t bar = path.find('|', from);
        std::string name = Lower(path.substr(from, bar - from)); unsigned at = ~0u;
        const unsigned count = User::IsMenu(menu) ? User::MenuItemCount(menu) : 0;
        // "Open" finds "Open..." too, when nothing has that very name.
        for (const bool dots : {false, true})
            for (unsigned i = 0; i < count && at == ~0u; ++i) if (Lower(ItemText(menu, i)) == name + (dots ? "..." : "")) at = i;
        if (at == ~0u) return "error: no menu item \"" + name + "\"";
        if (User::MenuState(menu, at, 0x400) & 3) return "error: the menu item is disabled";
        if (bar != std::string::npos) { menu = User::GetSubMenu(menu, at); from = bar + 1; continue; }
        if (where)
        {
            unsigned window = User::PopupWindowForMenu(menu); Gdi::RECT r{};
            const bool strip = !window && menu == User::GetMenu(h);
            if (strip) window = h;
            if (!window || !User::MenuItemRect(window, menu, at, &r)) return "error: that menu is not open";
            int x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            if (strip && User::PointWindow(0, 0, x, y, 0, nullptr, nullptr, 0) != h) return "error: that menu is covered";
            if (on_screen) on_screen(x, y);
            return std::to_string(x) + " " + std::to_string(y);
        }
        if (User::GetSubMenu(menu, at)) return "error: that is a submenu; name one of its items";
        Post(h, 0x111, User::MenuItemID(menu, at) & 0xffff);
        return "ok";
    }
}
inline std::string Key(unsigned h, const std::string &name)
{
    static const struct { const char *name; unsigned code; } names[] = {{"backspace", 8}, {"tab", 9}, {"enter", 13}, {"escape", 27}, {"space", 32},
        {"pageup", 33}, {"pagedown", 34}, {"end", 35}, {"home", 36}, {"left", 37}, {"up", 38}, {"right", 39}, {"down", 40}, {"insert", 45}, {"delete", 46},
        {"f1", 112}, {"f2", 113}, {"f3", 114}, {"f4", 115}, {"f5", 116}, {"f6", 117}, {"f7", 118}, {"f8", 119}, {"f9", 120}, {"f10", 121}, {"f11", 122}, {"f12", 123}};
    for (const auto &key : names)
        if (Lower(name) == key.name)
        {
            // The extended keys say so, or an EDIT takes them for the number pad.
            const unsigned extra = key.code >= 33 && key.code <= 46 ? 1u << 24 : 0;
            Post(h, 0x100, key.code, 1 | extra); Post(h, 0x101, key.code, 0xc0000001u | extra);
            return "ok";
        }
    return "error: no such key: one of backspace tab enter escape space pageup pagedown end home left up right down insert delete f1 to f12";
}
// The system colours, by their names in the registry. Without text, tells them;
// else sets those of "Name #rrggbb" on each line.
inline std::string Colors(const std::string &text)
{
    const auto &names = Win98Frame::SystemColorNames;
    std::string out;
    if (text.empty())
    {
        for (unsigned i = 0; i < std::size(names); ++i)
        {
            const unsigned color = Win98Frame::SystemColorAnswers()[i]; char line[64];
            snprintf(line, sizeof line, "%s #%02x%02x%02x\n", names[i], color >> 16 & 255, color >> 8 & 255, color & 255); out += line; // 00RRGGBB
        }
        return out;
    }
    std::vector<AH_Desktop> all;
    for (size_t from = 0; from < text.size();)
    {
        const size_t end = std::min(text.find('\n', from), text.size()); const std::string line = text.substr(from, end - from); from = end + 1;
        char name[64]; unsigned r, g, b; int used = 0; unsigned i = 0;
        if (sscanf(line.c_str(), "%63s #%2x%2x%2x%n", name, &r, &g, &b, &used) != 4 || size_t(used) != line.size()) return "error: \"" + line + "\" is no name with a colour like #008080";
        while (i < std::size(names) && Lower(names[i]) != Lower(name)) ++i;
        if (i == std::size(names)) return "error: no colour \"" + std::string(name) + "\"; get_colors lists them";
        AH_Desktop record{}; record.op = AH_DESK_COLOR; record.id = i; record.parent = r | g << 8 | b << 16; strcpy(record.text, names[i]); all.push_back(record);
    }
    if (all.empty()) return "error: no colours";
    all.back().flags = 1;
    for (const AH_Desktop &record : all) if (!ask || !ask(record)) return Starting;
    return "ok";
}
// `a` and `b` are the numbers of the call: a place, a row.
inline std::string Do(const std::string &what, unsigned h, int a, int b, const std::string &text)
{
    if (what == "run") { if (text.empty()) return "error: no program"; const size_t cut = text.find('\n');
        // START.EXE: `program "argument"`, or the file alone.
        if (cut == std::string::npos) X86::Application::RequestOpen(text.c_str()); else X86::Application::RequestOpen(text.substr(cut + 1).c_str(), text.substr(0, cut).c_str());
        return "ok"; }
    if (what == "command") { if (text.empty()) return "error: no program"; X86::Application::RequestOpen("", text.c_str()); return "ok"; }
    if (what == "linux") return run && run(Coded(text, "UTF-8", "WINDOWS-1252")) ? "ok" : "error: the program could not be started";
    if (what == "programs")
    {
        std::string out;
        X86::Application::EachProcess([](void *to, unsigned id, unsigned parent, const char *path) {
            std::string line = Hex(id) + " " + path + (parent ? " started by " + Hex(parent) : ""); unsigned seen = 0;
            for (unsigned top = User::GetTopWindow(0); top; top = User::GetWindow(top, 2))
                if (User::WindowProcess(top) == id && User::IsVisible(top) && Text(top) != Notice) line += (seen++ ? ", " : " windows ") + Hex(top) + " \"" + Text(top) + "\"";
            *static_cast<std::string *>(to) += line + (seen ? "\n" : " no window\n");
        }, &out);
        return out;
    }
    if (what == "colors") return Colors(text);
    if (what == "windows")
    {
        std::string out;
        for (unsigned top = User::GetTopWindow(0); top; top = User::GetWindow(top, 2)) if (User::IsVisible(top) && Text(top) != Notice) out += Line(top);
        return out;
    }
    if (!User::IsWindow(h)) return "error: there is no such window now";
    if (what == "inspect") { std::string out; Tree(out, h, 0); return out; }
    if (what == "text") return Text(h);
    if (what == "close") { Post(h, 0x10); return "ok"; }
    if (what == "focus") { X86::Application::RequestForeground(h); return "ok"; }
    // What a user could not reach is refused, as behind a question of the program.
    if (!User::ReceivesInput(h)) return "error: it is disabled, or a dialog in front of it waits for an answer";
    if (what == "menu") return Pick(h, text);
    if (what == "item") return Pick(h, text, true);
    if (what == "key") return Key(h, text);
    if (what == "click" && a < 0)
    {
        if (!User::IsButton(h)) return "error: not a button; give x and y inside it";
        Post(h, 0xf5); return "ok"; // BM_CLICK
    }
    if (what == "click" || what == "double" || what == "right")
    {
        const unsigned down = what == "right" ? 0x204 : 0x201, held = what == "right" ? 2 : 1, at = unsigned(b) << 16 | (unsigned(a) & 0xffff);
        Post(h, down, held, at); Post(h, down + 1, 0, at);
        if (what == "double") { Post(h, 0x203, 1, at); Post(h, 0x202, 0, at); }
        return "ok";
    }
    if (what == "type")
    {
        // As a user does it: a click into the field, which is then the one with the keys.
        if (Gdi::RECT r{}; User::IsEdit(h) && User::ClientScreenRect(h, &r))
        {
            unsigned top = h;
            while (User::Style(top) & 0x40000000u) top = User::Parent(top);
            X86::Application::RequestForeground(top);
            const unsigned at = unsigned((r.bottom - r.top) / 2) << 16 | unsigned((r.right - r.left) / 2);
            Post(h, 0x201, 1, at); Post(h, 0x202, 0, at);
            if (!a) Post(h, 0xb1, 0x7fffffff, 0x7fffffff); // EM_SETSEL: added at the end
        }
        if (a) Post(h, 0xb1, 0, ~0u); // all of it is replaced
        if (a && text.empty()) Post(h, 0x102, 8, 1);
        for (const char c : text) if (c != '\r') Post(h, 0x102, c == '\n' ? 13 : (unsigned char)c, 1);
        return b ? Key(h, "enter") : "ok";
    }
    return "error: unknown action";
}
// Where the robot goes for a call, in the picture of Windows, and whether it clicks there.
inline bool Spot(const std::string &what, unsigned h, int a, int b, const std::string &text, int &x, int &y, bool &click)
{
    click = what == "click" || what == "double" || what == "right" || what == "menu" || what == "select" || what == "close" || (what == "type" && User::IsWindow(h) && User::IsEdit(h));
    if ((!click && what != "type" && what != "key") || !User::IsWindow(h) || !User::IsVisible(h)) return false;
    Gdi::RECT r{};
    if (!User::GetWindowRect(h, &r)) return false;
    if (what == "close") { x = r.right - 12; y = r.top + 12; return true; } // the X of its title bar
    if (what == "menu")
    {
        const unsigned menu = User::GetMenu(h); const std::string name = Lower(text.substr(0, text.find('|')));
        for (unsigned i = 0, count = User::IsMenu(menu) ? User::MenuItemCount(menu) : 0; i < count; ++i)
            if (Lower(ItemText(menu, i)) == name) { User::MenuItemRect(h, menu, i, &r); break; }
    }
    else if (click && a >= 0 && what != "select" && what != "type" && User::ClientScreenRect(h, &r)) { x = r.left + a; y = r.top + b; return true; }
    x = (r.left + r.right) / 2; y = (r.top + r.bottom) / 2;
    return true;
}
// What a window draws itself has no control to ask: it is painted once more,
// and the texts it draws meanwhile are the answer.
struct Heard { unsigned window = 0, process = 0; std::string texts; Then asked; };
inline Heard heard;
inline void Hear(Gdi::HDC dc, int x, int y, const char *text, unsigned length)
{
    const unsigned from = User::WindowFromDC(dc);
    unsigned top = from;
    while (top && top != heard.window) top = User::Parent(top);
    // Without a window it is a picture of the program, drawn first and copied then; its place is unknown.
    if (from ? !top : User::CurrentProcess() != heard.process) return;
    std::string said(text, length);
    for (char &c : said) if ((unsigned char)c < 32) c = ' ';
    if (said.find_first_not_of(' ') == std::string::npos) return;
    char place[64] = " in a picture";
    if (from) snprintf(place, sizeof place, " at %d,%d in %x", x, y, from);
    said = "text \"" + said + "\"" + place + "\n";
    if (heard.texts.size() < 32768 && heard.texts.find(said) == std::string::npos) heard.texts += said;
}
inline void Listen(const Then &then, unsigned h)
{
    heard = {h, User::WindowProcess(h), {}, then}; Gdi::text_heard = Hear;
    User::RedrawWindow(h, nullptr, 0, 0x85, nullptr, nullptr); // RDW_INVALIDATE, _ERASE, _ALLCHILDREN
    g_timeout_add(300, [](gpointer) -> gboolean {
        Gdi::text_heard = nullptr;
        std::exchange(heard.asked, nullptr)("ok\n" + heard.texts);
        return G_SOURCE_REMOVE;
    }, nullptr);
}
// The rows of a list, or picks one.
inline void List(const Then &then, unsigned h, int row, bool add = false)
{
    if (!User::IsWindow(h) || !Kind(h)) return then("error: not a list, tree, combo box, toolbar or tab control");
    if (row >= 0 && (!User::ReceivesInput(h))) return then("error: it is disabled, or a dialog in front of it waits for an answer");
    if (waiting || looked) return then("error: busy, try again");
    AH_Desktop record{}; record.op = AH_DESK_ROWS; record.hwnd = h; record.id = Kind(h); record.parent = unsigned(row + 1); record.flags = add ? 2 : 0;
    if (!ask || !ask(record)) return then(Starting);
    waiting = then;
}
inline void Act(const Call &call, const Then &answer)
{
    const unsigned h = call.h;
    const Then then = [answer](const std::string &text) { answer(Coded(text, "UTF-8", "WINDOWS-1252")); };
    if (call.what == "select" || call.what == "rows") return List(then, h, call.what == "select" ? call.a : -1, call.b != 0);
    if (call.what == "drawn") return !User::IsWindow(h) ? then("error: there is no such window now") : heard.asked ? then("error: busy, try again") : Listen(then, h);
    then(Do(call.what, h, call.a, call.b, Coded(call.text, "WINDOWS-1252", "UTF-8")));
}
inline void Find(const Call &call, const std::function<void(const Place *)> &then)
{
    const unsigned h = call.h; int x = 0, y = 0; bool click = false;
    if (!Spot(call.what, h, call.a, call.b, Coded(call.text, "WINDOWS-1252", "UTF-8"), x, y, click)) return then(nullptr);
    if (call.what == "select" && !waiting && !looked && ask && Kind(h) && User::ReceivesInput(h))
    {
        AH_Desktop record{}; record.op = AH_DESK_ROWS; record.hwnd = h; record.id = Kind(h); record.parent = unsigned(call.a + 1); record.flags = 1;
        row_at = {};
        looked = [=] {
            Place to{x, y, true}; Gdi::RECT r{};
            if (row_at.w > 0 && User::ClientScreenRect(h, &r))
                to.x = std::clamp(r.left + row_at.x + row_at.w / 2, r.left, std::max(r.left, r.right - 1)), to.y = std::clamp(r.top + row_at.y + row_at.h / 2, r.top, std::max(r.top, r.bottom - 1));
            if (on_screen) on_screen(to.x, to.y);
            then(&to);
        };
        if (!ask(record)) RowsEnd(false);
        return;
    }
    if (on_screen) on_screen(x, y);
    // A key to what the pointer is on already, such as an icon that was selected, leaves it there.
    Gdi::RECT r{};
    if (!click && LinuxRobot::window && User::GetWindowRect(h, &r))
    {
        if (on_screen) on_screen(r.left, r.top), on_screen(r.right, r.bottom);
        LinuxRobot::Look();
        if (LinuxRobot::at_x >= r.left && LinuxRobot::at_x < r.right && LinuxRobot::at_y >= r.top && LinuxRobot::at_y < r.bottom) return then(nullptr);
    }
    const Place to{x, y, click};
    then(&to);
}
// The question's window: the balloons of this Windows have no buttons. In front of all
// but without the keys: what the user types does not answer it.
inline unsigned asks = 0;
inline bool Question(bool on)
{
    auto &windows = LinuxWindow::windows; std::string error;
    windows.Close(std::exchange(asks, 0));
    if (on) asks = windows.Open("window '" + std::string(Title) + "' quiet\nrow\nicon question\ncolumn\n"
        "text '" + Asks[0] + "' width=292\ntext '" + Asks[1] + "'\ntext '" + Asks[2] + "'\ntext '" + Countdown() + "' name=left width=292\nend\nend\nrow center\n"
        "button '&Allow' name=allow\nbutton '&Disallow' name=no default cancel\nend\n",
        [](const std::string &name, const std::string &, bool closed) { if (closed) { asks = 0; Decided(name == "allow"); } }, error);
    return asks;
}
inline bool Notify(const char *text, unsigned end) { AH_Desktop record{}; record.op = AH_DESK_NOTICE; record.flags = end; strcpy(record.text, text); return ask && ask(record); }
inline void Beep(unsigned id) { AH_Desktop beep{}; beep.op = AH_DESK_BEEP; beep.id = id; if (ask) ask(beep); } // 1: a click, 2: NOTIFY.WAV
inline void Start(Display *display)
{
    tell = [](const char *text) { return Notify(text, 0); };
    bye = [](const char *text) { Notify(text, 1); Beep(2); };
    ding = [] { Beep(0); };
    question = Question;
    counted = [] { std::string error; LinuxWindow::windows.Set(asks, "set left 'text=" + Countdown() + "'", error); };
    busy = LinuxTray::Busy; spot = Find; act = Act;
    LinuxRobot::display = display; LinuxRobot::sound = [] { Beep(1); };
    Serve();
}
} // namespace LinuxAutomation
