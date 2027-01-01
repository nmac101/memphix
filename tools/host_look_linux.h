// SPDX-License-Identifier: GPL-2.0-or-later
// The controls, colours and fonts of Windows for GTK and Qt programs
// (docs/DESKTOP-SESSION.md), written anew when the user's scheme changes.
//   GTK 2-4  a theme in ~/.themes, named to programs by XSETTINGS
// shortcut: an open Qt program keeps its colours until it starts again; Qt hears
// of new ones from the settings portal alone.
//   Qt 5, 6  its own "Windows" style, coloured by the kdeglobals of $XDG_CONFIG_DIRS,
//            and over it tools/yesterdesk/qt_style.cpp, where that is installed
#pragma once
#include "control_art.h"
#include "host_names_linux.h"
#include "host_dos_font_linux.h"
#include "host_sans_font_linux.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <map>
#include <sstream>
#include <string>
#include <vector>
namespace LinuxLook
{
namespace fs = std::filesystem;
struct Font
{
    std::string face; int pixels = 11; bool bold = false, italic = false;
    // A LOGFONT16, with the names that Fonts() gives below.
    static Font From(const unsigned char (&log)[50])
    {
        Font font;
        const char *face = reinterpret_cast<const char *>(log) + 18;
        gchar *utf8 = g_convert(face, gssize(strnlen(face, 31)), "UTF-8", "WINDOWS-1252", nullptr, nullptr, nullptr);
        for (const char *at = utf8 ? utf8 : ""; *at; ++at) if (!strchr("\n\r,=\"<>&", *at)) font.face += *at;
        g_free(utf8);
        for (const auto &[old, now] : {std::pair{"", LinuxSansFont::Family}, {"MS Shell Dlg", LinuxSansFont::Family}, {"Helv", LinuxSansFont::Family}, {"Tms Rmn", "MS Serif"}, {"Courier", "Courier VGA"}})
            if (!g_ascii_strcasecmp(font.face.c_str(), old)) { font.face = now; break; }
        font.pixels = std::clamp(std::abs(int(short(log[0] | log[1] << 8))), 6, 72);
        font.bold = (log[8] | log[9] << 8) >= 600; font.italic = log[10];
        return font;
    }
    std::string Points() const { char out[16]; const int quarters = pixels * 3; snprintf(out, sizeof out, "%d.%02d", quarters / 4, quarters % 4 * 25); return out; }
};
struct Scheme
{
    unsigned colors[29] = {};                // COLOR_*, 00RRGGBB
    Font message, menu;
    unsigned Hash() const
    {
        unsigned hash = 2166136261u;
        const auto add = [&](unsigned value) { hash = (hash ^ value) * 16777619u; };
        for (const unsigned c : colors) add(c & 0xffffff);
        for (const Font *font : {&message, &menu})
        {
            for (const char c : font->face) add((unsigned char)c);
            add(unsigned(font->pixels)); add(font->bold); add(font->italic);
        }
        return hash;
    }
};
inline bool Put(const fs::path &file, const std::string &text)
{
    return g_file_set_contents(file.c_str(), text.data(), gssize(text.size()), nullptr);
}
// The small pictures of the controls. A letter is a colour: k text, w highlight, g grey text,
// l light, s shadow, d dark shadow, f face, b window, t window text, h selected text.
inline bool Pictures(const fs::path &folder, const unsigned (&colors)[29])
{
    const std::map<char, unsigned> paint = {{'k', colors[18]}, {'w', colors[20]}, {'l', colors[22]}, {'s', colors[16]}, {'d', colors[21]},
        {'f', colors[15]}, {'b', colors[5]}, {'t', colors[8]}, {'h', colors[14]}, {'m', colors[7]}, {'g', colors[17]}};
    const auto draw = [&](const char *name, const std::vector<std::string> &rows, const char *swap = "") {
        GdkPixbuf *picture = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, int(rows[0].size()), int(rows.size()));
        gdk_pixbuf_fill(picture, 0);
        for (size_t y = 0; y < rows.size(); ++y)
            for (size_t x = 0; x < rows[y].size(); ++x)
            {
                char c = rows[y][x];
                for (const char *at = swap; *at; at += 2) if (*at == c) { c = at[1]; break; }
                const auto found = paint.find(c);
                if (found == paint.end()) continue;
                guchar *pixel = gdk_pixbuf_get_pixels(picture) + y * size_t(gdk_pixbuf_get_rowstride(picture)) + x * 4;
                pixel[0] = guchar(found->second >> 16); pixel[1] = guchar(found->second >> 8); pixel[2] = guchar(found->second); pixel[3] = 255;
            }
        const bool saved = gdk_pixbuf_save(picture, (folder / (std::string(name) + ".png")).c_str(), "png", nullptr, nullptr);
        g_object_unref(picture);
        return saved;
    };
    const auto button = [&](const char *name, bool round, bool marked, const char *swap = "", bool mixed = false) {
        std::vector<std::string> rows(13, std::string(13, '.'));
        for (int y = 0; y < 13; ++y) for (int x = 0; x < 13; ++x) rows[size_t(y)][size_t(x)] = ControlArt::At(round, marked, mixed, x, y);
        return draw(name, rows, swap);
    };
    const std::vector<std::string> mark(ControlArt::Tick, ControlArt::Tick + 7), dot(ControlArt::Dot, ControlArt::Dot + 4);
    const std::vector<std::string> right = {"...k....", "...kk...", "...kkk..", "...kkkk.", "...kkk..", "...kk...", "...k....", "........"};
    const std::vector<std::string> plus = {"sssssssss", "sbbbbbbbs", "sbbbtbbbs", "sbbbtbbbs", "sbtttttbs", "sbbbtbbbs", "sbbbtbbbs", "sbbbbbbbs", "sssssssss"};
    auto minus = plus; for (const size_t y : {2u, 3u, 5u, 6u}) minus[y][4] = 'b';
    const auto centred = [](const std::vector<std::string> &rows, size_t height = 14) {
        std::vector<std::string> out(height, std::string(14, '.'));
        for (size_t y = 0; y < 9; ++y) out[y + (height - 8) / 2].replace(2, 9, rows[y]);
        return out;
    };
    // thumb, h or v, the way it points, and 1 for held or greyed.
    for (int kind = 0; kind < 12; ++kind)
    {
        const bool upright = kind & 1, checked = kind & 2; const int way = kind / 4;
        std::vector<std::string> rows(upright ? 11 : 21, std::string(upright ? 21 : 11, '.'));
        for (size_t y = 0; y < rows.size(); ++y) for (size_t x = 0; x < rows[y].size(); ++x) rows[y][x] = ControlArt::Handle(upright, way, checked, 21, int(x), int(y));
        const char name[] = {'t', 'h', 'u', 'm', 'b', upright ? 'v' : 'h', char('0' + way), checked ? '1' : '0', 0};
        if (!draw(name, rows, "bfdk")) return false;
    }
    return draw("dither", {"wf", "fw"}) &&
        draw("down", {"........", "........", ".kkkkkkk", "..kkkkk.", "...kkk..", "....k...", "........", "........"}) &&
        draw("up", {"........", "........", "....k...", "...kkk..", "..kkkkk.", ".kkkkkkk", "........", "........"}) &&
        draw("left", {"....k...", "...kk...", "..kkk...", ".kkkk...", "..kkk...", "...kk...", "....k...", "........"}) &&
        draw("right", right) && draw("rightlit", right, "kh") && draw("rightoff", right, "kg") &&
        draw("downoff", {"..........", "..........", "..........", "..sssssss.", "...sssssww", "....sssww.", ".....sww..", "......w...", "..........", ".........."}) &&
        // Off, on, mixed; held or greyed, on and greyed, on and held.
        button("check0", false, false) && button("check1", false, true) && button("check2", false, true, "bfts", true) &&
        button("check3", false, false, "bf") && button("check4", false, true, "bfts") && button("check5", false, true, "bf") &&
        button("radio0", true, false) && button("radio1", true, true) && button("radio3", true, false, "bf") &&
        button("radio4", true, true, "bfts") && button("radio5", true, true, "bf") &&
        draw("tick", mark, "tm") && draw("ticklit", mark, "th") && draw("tickoff", mark, "tg") && draw("dotoff", dot, "tg") && draw("dot", dot, "tm") && draw("dotlit", dot, "th") &&
        draw("smallup", {"..k..", ".kkk.", "kkkkk"}) && draw("smalldown", {"kkkkk", ".kkk.", "..k.."}) &&
        draw("plus", plus) && draw("minus", minus) && draw("treeplus", centred(plus)) && draw("treeminus", centred(minus)) &&
        draw("treeplus4", centred(plus, 17)) && draw("treeminus4", centred(minus, 17)) &&
        // On the 14 by 12 inside a caption button.
        draw("close", {"..............", "..............", "...kk....kk...", "....kk..kk....", ".....kkkk.....", "......kk......", ".....kkkk.....", "....kk..kk....", "...kk....kk...", "..............", "..............", ".............."}) &&
        draw("maximize", {"..............", "..kkkkkkkkk...", "..kkkkkkkkk...", "..k.......k...", "..k.......k...", "..k.......k...", "..k.......k...", "..k.......k...", "..k.......k...", "..kkkkkkkkk...", "..............", ".............."}) &&
        draw("restore", {"..............", "....kkkkkk....", "....kkkkkk....", "....k....k....", "..kkkkkk.k....", "..kkkkkk.k....", "..k....kkk....", "..k....k......", "..k....k......", "..kkkkkk......", "..............", ".............."}) &&
        draw("minimize", {"..............", "..............", "..............", "..............", "..............", "..............", "..............", "..............", "...kkkkkk.....", "...kkkkkk.....", "..............", ".............."});
}
// GTK keeps a theme it has read under its name, so each scheme has its own.
inline std::string Name(const Scheme &scheme)
{
    char out[24]; snprintf(out, sizeof out, "YesterDesk-%08x", scheme.Hash());
    return out;
}
// themes: ~/.themes; sheet: the text of gtk.css; config: the folder of the session.
inline bool Write(const Scheme &scheme, const fs::path &themes, const std::string &sheet, const fs::path &config, const std::string &behaviour)
{
    const auto &c = scheme.colors;
    std::error_code error;
    const fs::path theme = themes / Name(scheme);
    std::string css, rc;
    char line[300];
    const struct { const char *name; int index; } names[] = {{"caption", 2}, {"nocaption", 3}, {"menu", 4}, {"window", 5}, {"menutext", 7},
        {"windowtext", 8}, {"captiontext", 9}, {"highlight", 13}, {"highlighttext", 14}, {"face", 15}, {"shadow", 16}, {"graytext", 17},
        {"btntext", 18}, {"nocaptiontext", 19}, {"hilight", 20}, {"dkshadow", 21}, {"light", 22}, {"infotext", 23}, {"infobk", 24}, {"hotlight", 26},
        {"caption2", 27}, {"nocaption2", 28},
        // What programs ask a theme for by name.
        {"theme_bg_color", 15}, {"theme_fg_color", 18}, {"theme_base_color", 5}, {"theme_text_color", 8}, {"theme_selected_bg_color", 13},
        {"theme_selected_fg_color", 14}, {"insensitive_bg_color", 15}, {"insensitive_fg_color", 17}, {"borders", 16}};
    for (const auto &entry : names) { snprintf(line, sizeof line, "@define-color %s #%06x;\n", entry.name, c[entry.index] & 0xffffff); css += line; }
    css += sheet;
    fs::create_directories(theme / "gtk-2.0", error);
    for (const char *version : {"gtk-3.0", "gtk-4.0"})
    {
        fs::create_directories(theme / version, error);
        const std::string foreign = version[4] == '3' ? " /* GTK 4 */" : " /* GTK 3 */";
        std::string own;
        std::istringstream lines(css);
        for (std::string text; std::getline(lines, text);)
            if (text.size() < foreign.size() || text.compare(text.size() - foreign.size(), std::string::npos, foreign)) own += text + "\n";
        if (!Pictures(theme / version, c) || !Put(theme / version / "gtk.css", own)) return false;
    }
    // GTK 2 without an engine draws nearly what Windows does.
    snprintf(line, sizeof line, "style \"windows\" {\n  xthickness = 2\n  ythickness = 2\n  GtkCheckButton::indicator-size = 13\n  GtkRange::slider-width = 16\n  GtkButton::child-displacement-x = 1\n  GtkButton::child-displacement-y = 1\n  GtkButton::displace-focus = 0\n"); rc = line;
    const struct { const char *part, *state; int index; } parts[] = {{"bg", "NORMAL", 15}, {"bg", "PRELIGHT", 15}, {"bg", "ACTIVE", 15}, {"bg", "INSENSITIVE", 15}, {"bg", "SELECTED", 13},
        {"fg", "NORMAL", 18}, {"fg", "PRELIGHT", 18}, {"fg", "ACTIVE", 18}, {"fg", "INSENSITIVE", 17}, {"fg", "SELECTED", 14},
        {"base", "NORMAL", 5}, {"base", "PRELIGHT", 5}, {"base", "ACTIVE", 13}, {"base", "INSENSITIVE", 15}, {"base", "SELECTED", 13},
        {"text", "NORMAL", 8}, {"text", "PRELIGHT", 8}, {"text", "ACTIVE", 14}, {"text", "INSENSITIVE", 17}, {"text", "SELECTED", 14}};
    for (const auto &p : parts) { snprintf(line, sizeof line, "  %s[%s] = \"#%06x\"\n", p.part, p.state, c[p.index] & 0xffffff); rc += line; }
    snprintf(line, sizeof line, "}\nstyle \"menu\" {\n  bg[PRELIGHT] = \"#%06x\"\n  fg[PRELIGHT] = \"#%06x\"\n}\nclass \"GtkWidget\" style \"windows\"\nwidget_class \"*<GtkMenuItem>*\" style \"menu\"\n", c[13] & 0xffffff, c[14] & 0xffffff);
    if (!Put(theme / "gtk-2.0/gtkrc", rc + line)) return false;
    // Qt
    std::string kde = "[KDE]\nwidgetStyle=Windows\n" + behaviour + "[Icons]\nTheme=YesterDesk-Icons\n[General]\n";
    const auto font = [](const Font &f) { return f.face + "," + f.Points() + ",-1,5," + (f.bold ? "75" : "50") + "," + (f.italic ? "1" : "0") + ",0,0,0,0\n"; };
    kde += "font=" + font(scheme.message) + "toolBarFont=" + font(scheme.message) + "smallestReadableFont=" + font(scheme.message) + "menuFont=" + font(scheme.menu);
    const auto group = [&](const char *name, int back, int text) {
        const auto rgb = [&](int i) { snprintf(line, sizeof line, "%u,%u,%u", c[i] >> 16 & 255, c[i] >> 8 & 255, c[i] & 255); return std::string(line); };
        kde += std::string("[Colors:") + name + "]\nBackgroundNormal=" + rgb(back) + "\nBackgroundAlternate=" + rgb(back) + "\nForegroundNormal=" + rgb(text) +
               "\nForegroundInactive=" + rgb(17) + "\nForegroundLink=" + rgb(26) + "\nForegroundVisited=" + rgb(26) + "\nDecorationFocus=" + rgb(13) + "\nDecorationHover=" + rgb(13) + "\n";
    };
    group("Window", 15, 18); group("Button", 15, 18); group("View", 5, 8); group("Selection", 13, 14); group("Tooltip", 24, 23);
    std::string shades;
    for (const auto &[name, i] : {std::pair<const char *, int>{"light", 20}, {"midlight", 22}, {"dark", 16}, {"shadow", 21}, {"gray", 17}})
    { snprintf(line, sizeof line, "%s=#%06x\n", name, c[i] & 0xffffff); shades += line; }
    if (!Put(config / "kdeglobals", kde) || !Put(config / "yesterdesk-qt.ini", shades)) return false;
    // Those of the schemes before; a program that has one keeps it in memory.
    for (const auto &entry : fs::directory_iterator(themes, error))
    {
        const std::string name = entry.path().filename();
        if (name.size() == 16 && !name.compare(0, 8, "YesterDesk-") && name != Name(scheme)) fs::remove_all(entry.path(), error);
    }
    return true;
}
using LinuxNames::DrivePath;
// The bitmap fonts of Windows: the name in the file, the one here, how its files
// begin, and the font for letters that it lacks. A plain "Courier" would also be
// taken by every web page and PDF that asks for one. System is bold as it is.
// main: the points at which it is used most.
struct Bitmaps { const char *family, *name, *file, *start, *other; bool bold; unsigned main; };
inline constexpr Bitmaps bitmap_fonts[] = {
    {"MS Sans Serif", LinuxSansFont::Family, "sans", "SSERIFE", "Tahoma", true, 8}, {"MS Serif", "MS Serif", "serif", "SERIFE", "Times New Roman", true, 10},
    {"Small Fonts", "Small Fonts", "small", "SMALLE", "Tahoma", true, 7}, {"Courier", "Courier VGA", "courier", "COURE", "Courier New", true, 10},
    {"Fixedsys", "Fixedsys", "fixedsys", "VGAFIX", "Courier New", true, 12}, {"Terminal", "Terminal", "terminal", "VGAOEM", "Courier New", true, 12},
    {"System", "System", "system", "VGASYS", "Tahoma", false, 10}};
// The fonts of drive C:, for programs of this session alone.
inline bool Fonts(const fs::path &config, const fs::path &drive)
{
    const std::string folder = DrivePath(drive, {"WINDOWS", "FONTS"}), pages = DrivePath(drive, {"WINDOWS", "COMMAND", "EGA.CPI"});
    std::error_code error;
    fs::create_directories(config / "fonts", error);
    if (gchar *cpi = nullptr; !fs::exists(config / "fonts/dos.bdf", error))
    {
        gsize size = 0;
        if (!pages.empty()) g_file_get_contents(pages.c_str(), &cpi, &size, nullptr);
        Put(config / "fonts/dos.bdf", LinuxDosFont::Make(std::string(cpi ? cpi : "", size)));
        g_free(cpi);
    }
    std::vector<fs::path> all;
    if (!folder.empty()) for (const auto &file : fs::directory_iterator(folder, error)) all.push_back(file.path());
    std::sort(all.begin(), all.end()); // that of the Western languages first
    std::string rules;
    for (const auto &font : bitmap_fonts)
    {
        const auto file = [&](bool bold) { return config / "fonts" / (std::string(font.file) + (bold ? "b.ttf" : ".ttf")); };
        if (!fs::exists(file(false), error))
        {
            LinuxSansFont::Strikes strikes;
            for (const auto &path : all)
            {
                if (const std::string name = path.filename(); g_ascii_strncasecmp(name.c_str(), font.start, strlen(font.start)) || name.size() >= strlen(font.start) + 6) continue;
                gchar *data = nullptr; gsize size = 0;
                if (g_file_get_contents(path.c_str(), &data, &size, nullptr)) LinuxSansFont::Read(strikes, std::string(data, size), font.family);
                g_free(data);
            }
            // Nobody can read the sizes below 5 points, so they are left out.
            strikes.erase(strikes.begin(), strikes.lower_bound(5));
            for (const bool bold : {true, false})
                if (const std::string made = bold && !font.bold ? "" : LinuxSansFont::Make(strikes, bold, font.name, font.main); !made.empty()) Put(file(bold), made);
        }
        rules += std::string("<alias binding=\"same\"><family>") + font.name + "</family><accept><family>" + font.other + "</family></accept></alias>\n"
            "<match target=\"font\"><test name=\"family\"><string>" + font.name + "</string></test><edit name=\"antialias\" mode=\"assign\"><bool>false</bool></edit>"
            "<edit name=\"embeddedbitmap\" mode=\"assign\"><bool>true</bool></edit><edit name=\"hinting\" mode=\"assign\"><bool>true</bool></edit></match>\n";
    }
    gchar *own = g_markup_escape_text((config / "fonts").c_str(), -1);
    const fs::path file = config / "fonts.conf";
    gchar *name = g_markup_escape_text(folder.c_str(), -1);
    const std::string text = std::string("<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"fonts.dtd\">\n<fontconfig>\n"
        "<include ignore_missing=\"yes\">/etc/fonts/fonts.conf</include>\n") + (folder.empty() ? "" : std::string("<dir>") + name + "</dir>\n") + "<dir>" + own + "</dir>\n"
        "<!-- Pango shows no bitmap fonts. -->\n<selectfont><acceptfont><pattern><patelt name=\"family\"><string>" + LinuxDosFont::Family + "</string></patelt></pattern></acceptfont><rejectfont><glob>*.FON</glob></rejectfont><rejectfont><glob>*.fon</glob></rejectfont></selectfont>\n"
        // For letters that the bitmaps lack, or when there are none.
        + rules +
        "<match target=\"font\"><test name=\"family\"><string>Tahoma</string></test>"
        "<edit name=\"antialias\" mode=\"assign\"><bool>false</bool></edit><edit name=\"hinting\" mode=\"assign\"><bool>true</bool></edit>"
        "<edit name=\"autohint\" mode=\"assign\"><bool>false</bool></edit><edit name=\"hintstyle\" mode=\"assign\"><const>hintfull</const></edit></match>\n</fontconfig>\n";
    g_free(name); g_free(own);
    gchar *now = nullptr;
    const bool same = g_file_get_contents(file.c_str(), &now, nullptr, nullptr) && text == now;
    g_free(now);
    return same || Put(file, text);
}
// The XSETTINGS manager: how GTK programs hear of the theme, also those open.
class Settings
{
    Display *display = nullptr; Window window = 0; unsigned serial = 0;
public:
    void Publish(Display *to, const std::map<std::string, std::string> &strings, const std::map<std::string, int> &numbers)
    {
        const std::string screen = "_XSETTINGS_S" + std::to_string(DefaultScreen(to));
        const Atom selection = XInternAtom(to, screen.c_str(), False), property = XInternAtom(to, "_XSETTINGS_SETTINGS", False);
        const bool first = !window;
        if (first) { display = to; window = XCreateSimpleWindow(to, DefaultRootWindow(to), -2, -2, 1, 1, 0, 0, 0); }
        ++serial;
        std::string out;
        const auto word = [&](unsigned value, int bytes) { for (int i = 0; i < bytes; ++i) out += char(value >> 8 * i); };
        const auto head = [&](int type, const std::string &name) {
            word(unsigned(type), 2); word(unsigned(name.size()), 2); out += name; out.resize((out.size() + 3) & ~size_t(3)); word(serial, 4); };
        word(0, 4); word(serial, 4); word(unsigned(strings.size() + numbers.size()), 4); // least significant byte first
        for (const auto &[name, value] : numbers) { head(0, name); word(unsigned(value), 4); }
        for (const auto &[name, value] : strings) { head(1, name); word(unsigned(value.size()), 4); out += value; out.resize((out.size() + 3) & ~size_t(3)); }
        XChangeProperty(display, window, property, property, 8, PropModeReplace, reinterpret_cast<const unsigned char *>(out.data()), int(out.size()));
        if (first)
        {
            XSetSelectionOwner(display, selection, window, CurrentTime);
            XEvent event{}; auto &m = event.xclient;
            m.type = ClientMessage; m.window = DefaultRootWindow(display); m.message_type = XInternAtom(display, "MANAGER", False); m.format = 32;
            m.data.l[0] = CurrentTime; m.data.l[1] = long(selection); m.data.l[2] = long(window);
            XSendEvent(display, m.window, False, StructureNotifyMask, &event);
        }
        XFlush(display);
    }
};
// `strings` and `numbers` are of the Control Panel (LinuxControl::Panel).
inline void Tell(Settings &settings, Display *display, const Scheme &scheme, std::map<std::string, std::string> strings, std::map<std::string, int> numbers)
{
    strings.insert({{"Net/ThemeName", Name(scheme)}, {"Net/IconThemeName", "YesterDesk-Icons"}, {"Gtk/FontName", scheme.message.face + (scheme.message.bold ? ", Bold " : ", ") + (scheme.message.italic ? "Italic " : "") + scheme.message.Points()},
        {"Gtk/CursorThemeName", "YesterDesk"}, {"Gtk/DecorationLayout", "icon:minimize,maximize,close"}});
    numbers.insert({{"Gtk/OverlayScrolling", 0}, {"Gtk/PrimaryButtonWarpsSlider", 0}, {"Gtk/EnableAnimations", 0}, {"Gtk/DialogsUseHeader", 0}, {"Gtk/CursorThemeSize", 32}, {"Xft/DPI", 96 * 1024}});
    settings.Publish(display, strings, numbers);
}
}
