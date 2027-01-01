// SPDX-License-Identifier: GPL-2.0-or-later
// The controls, colours and fonts of Windows for GTK and Qt programs
// (docs/DESKTOP-SESSION.md): the fonts of drive C: and what tells programs of
// both. yesterdesk-shared/look writes the themes.
#pragma once
#include "../../yesterdesk-shared/look/look.h"
#include "host_names_linux.h"
#include "host_dos_font_linux.h"
#include "host_sans_font_linux.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <array>
namespace LinuxLook
{
// With the names that Fonts() gives below.
inline Font Font::From(const unsigned char (&log)[50])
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
            "<match target=\"font\"><test name=\"family\"><string>" + font.name + "</string></test><edit name=\"embeddedbitmap\" mode=\"assign\"><bool>true</bool></edit></match>\n";
    }
    gchar *own = g_markup_escape_text((config / "fonts").c_str(), -1);
    gchar *plain = g_markup_escape_text((config / "system-font.conf").c_str(), -1);
    const fs::path file = config / "fonts.conf";
    gchar *name = g_markup_escape_text(folder.c_str(), -1);
    const std::string text = std::string("<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"fonts.dtd\">\n<fontconfig>\n"
        "<include ignore_missing=\"yes\">/etc/fonts/fonts.conf</include>\n") + (folder.empty() ? "" : std::string("<dir>") + name + "</dir>\n") + "<dir>" + own + "</dir>\n"
        "<!-- Pango shows no bitmap fonts. -->\n<selectfont><acceptfont><pattern><patelt name=\"family\"><string>" + LinuxDosFont::Family + "</string></patelt></pattern></acceptfont><rejectfont><glob>*.FON</glob></rejectfont><rejectfont><glob>*.fon</glob></rejectfont></selectfont>\n"
        // For letters that the bitmaps lack, or when there are none.
        + rules +
        "<include ignore_missing=\"yes\">" + plain + "</include>\n"
        // Windows 98 has no ClearType, so no font is smoothed.
        "<match target=\"font\"><edit name=\"antialias\" mode=\"assign\"><bool>false</bool></edit><edit name=\"rgba\" mode=\"assign\"><const>none</const></edit><edit name=\"hinting\" mode=\"assign\"><bool>true</bool></edit>"
        "<edit name=\"autohint\" mode=\"assign\"><bool>false</bool></edit><edit name=\"hintstyle\" mode=\"assign\"><const>hintfull</const></edit></match>\n</fontconfig>\n";
    g_free(name); g_free(own); g_free(plain);
    gchar *now = nullptr;
    const bool same = g_file_get_contents(file.c_str(), &now, nullptr, nullptr) && text == now;
    g_free(now);
    return same || Put(file, text);
}
// The font of the scheme for programs that ask for a plain one, or for that of another desktop.
inline void SystemFont(const fs::path &config, const Scheme &scheme)
{
    std::string text = "<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"fonts.dtd\">\n<fontconfig>\n";
    for (const char *name : {"sans-serif", "Sans", "system-ui", "Cantarell", "Adwaita Sans", "Ubuntu", "Ubuntu Sans"})
        text += std::string("<match target=\"pattern\"><test name=\"family\"><string>") + name + "</string></test><edit name=\"family\" mode=\"prepend\" binding=\"strong\"><string>" + scheme.message.face + "</string></edit></match>\n";
    Put(config / "system-font.conf", text + "</fontconfig>\n");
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
