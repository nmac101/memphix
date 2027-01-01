// SPDX-License-Identifier: GPL-2.0-or-later
// The controls and colours of Windows for GTK and Qt programs, written anew when
// the user's scheme changes: of Windows 98 (yesterdesk-9x/tools/host_look_linux.h)
// and of the others (yesterdesk-nt/session/look-theme.cpp).
//   GTK 2-4  a theme in ~/.themes, named to programs by XSETTINGS
//   Qt 5, 6  its own "Windows" style, coloured by the kdeglobals of $XDG_CONFIG_DIRS,
//            and over it qt_style.cpp, where that is installed
// shortcut: an open Qt program keeps its colours until it starts again; Qt hears
// of new ones from the settings portal alone.
#pragma once
#include "control_art.h"
#include "parts.h"
#include <algorithm>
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
    static Font From(const unsigned char (&log)[50]); // a LOGFONT16: yesterdesk-9x/tools/host_look_linux.h
    std::string Points() const { char out[16]; const int quarters = pixels * 3; snprintf(out, sizeof out, "%d.%02d", quarters / 4, quarters % 4 * 25); return out; }
};
struct Scheme
{
    unsigned colors[29] = {};                // COLOR_*, 00RRGGBB
    Font message, menu;
    unsigned more = 0;                       // what else the theme is made of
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
        if (more) add(more);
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
// A visual style of Windows over the classic controls, and the sheets for it.
struct Style { Parts parts; std::string css, gtkrc, colors; }; // colors: more of them, for qt_style.cpp
// themes: ~/.themes; sheet: the text of gtk.css; config: the folder of the session.
inline bool Write(const Scheme &scheme, const fs::path &themes, const std::string &sheet, const fs::path &config, const std::string &behaviour, const Style *style = nullptr)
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
    static const Parts classic;
    if (style && !Save(style->parts, theme / "parts")) return false;
    css += Expand(sheet, style ? style->parts : classic, theme / "parts");
    if (style) css += Expand(style->css, style->parts, theme / "parts");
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
    rc += line;
    if (style) rc += Expand(style->gtkrc, style->parts, theme / "parts");
    if (!Put(theme / "gtk-2.0/gtkrc", rc)) return false;
    // Qt
    std::string kde = "[KDE]\nwidgetStyle=Windows\n" + behaviour + (scheme.more ? "" : "[Icons]\nTheme=YesterDesk-Icons\n") + "[General]\n";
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
    if (style) shades += style->colors + "parts=" + (theme / "parts").string() + "\n";
    if (!Put(config / "kdeglobals", kde) || !Put(config / "yesterdesk-qt.ini", shades)) return false;
    // Those of the schemes before; a program that has one keeps it in memory.
    for (const auto &entry : fs::directory_iterator(themes, error))
    {
        const std::string name = entry.path().filename();
        if (name.size() == 19 && !name.rfind("YesterDesk-", 0) && name != Name(scheme)) fs::remove_all(entry.path(), error);
    }
    return true;
}
}
