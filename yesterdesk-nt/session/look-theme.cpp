/* The themes of GTK and Qt programs, from what look.exe (session/look.c) has
 * written of Windows' controls to $YESTERDESK_NT_LOOK. That folder is also in
 * $XDG_CONFIG_DIRS (session/supervisor.c), for its kdeglobals. The sheets are
 * beside this program. Without a visual style they are the classic controls.
 *
 * At its end it tells the session's XSETTINGS manager (session/xsettings.c) the
 * names of the theme and the font. */
#include "../../yesterdesk-shared/look/look.h"
#include <initializer_list>
#include <xcb/xcb.h>

using namespace LinuxLook;

static std::string read(const fs::path &file)
{
    gchar *data = nullptr;
    gsize size = 0;
    if (!g_file_get_contents(file.c_str(), &data, &size, nullptr)) return {};
    std::string out(data, size);
    g_free(data);
    return out;
}

// What bridge-wm/tips.c does to the tips of Linux programs.
static std::vector<uint32_t> Tip(const Parts &parts, bool shadows)
{
    const char *shell = g_getenv("YESTERDESK_NT_SHELL");
    std::vector<uint32_t> out{shadows, shell && !strcmp(shell, "win7")};
    const auto found = parts.find("TOOLTIP-1-1");
    if (found == parts.end()) return out;
    const Part &part = found->second;
    for (int y = 0; y < part.height / 2; y++)
    {
        uint32_t cut = 0;
        while (int(cut) < part.width / 2 && uint8_t(part.dots[(size_t(y) * part.width + cut) * 4 + 3]) < 128) cut++;
        if (!cut) break;
        out.push_back(cut);
    }
    return out;
}

static bool tell(const std::string &text, const std::vector<uint32_t> &tip)
{
    int number = 0;
    xcb_connection_t *c = xcb_connect(nullptr, &number);
    const auto atom = [&](const std::string &name) {
        xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, uint16_t(name.size()), name.c_str()), nullptr);
        const xcb_atom_t a = r ? r->atom : XCB_NONE;
        free(r);
        return a;
    };
    bool told = false;
    if (!xcb_connection_has_error(c))
    {
        xcb_screen_iterator_t screens = xcb_setup_roots_iterator(xcb_get_setup(c));
        for (int i = 0; i < number && screens.rem > 1; i++) xcb_screen_next(&screens);
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, screens.data->root, atom("_YESTERDESK_NT_TIP"), XCB_ATOM_CARDINAL, 32, uint32_t(tip.size()), tip.data());
        const xcb_atom_t look = atom("_YESTERDESK_NT_LOOK"), utf8 = atom("UTF8_STRING");
        xcb_get_selection_owner_reply_t *r = xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, atom("_XSETTINGS_S" + std::to_string(number))), nullptr);
        if (r && r->owner)
        {
            xcb_generic_error_t *e = xcb_request_check(c, xcb_change_property_checked(c, XCB_PROP_MODE_REPLACE, r->owner, look, utf8, 8, uint32_t(text.size()), text.data()));
            told = !e;
            free(e);
        }
        free(r);
    }
    xcb_disconnect(c);
    return told;
}

int main()
{
    const char *folder = g_getenv("YESTERDESK_NT_LOOK");
    if (!folder || !*folder) { fprintf(stderr, "look-theme: no $YESTERDESK_NT_LOOK\n"); return 2; }
    std::error_code error;
    const fs::path look = folder, here = fs::read_symlink("/proc/self/exe", error).parent_path(), themes = fs::path(g_get_home_dir()) / ".themes";
    const std::string text = read(look / "look.txt"), raw = read(look / "look.raw"), sheet = read(here / "gtk.css");
    Style style{{}, read(here / "themed.css"), read(here / "themed.gtkrc"), {}};
    Scheme scheme;
    size_t at = 0;
    int dpi = 96, flat = 0, bar = 0, shadows = 0;
    unsigned twice = 500, caret = 530; // ms: a double-click, and half the blinking of the caret
    const char *chosen = g_getenv("YESTERDESK_NT_LINUX_FONT"); // in place of that of the scheme
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        int index = 0, pixels = 0, weight = 0, italic = 0, face = 0;
        unsigned color = 0;
        char name[16];
        if (sscanf(line.c_str(), "color %d %x", &index, &color) == 2 && index >= 0)
        {
            if (index < 29) scheme.colors[index] = color;
            const char *also = index == 6 ? "windowframe" : index == 29 ? "menuhilight" : index == 30 ? "menubar" : nullptr;
            char define[64];
            snprintf(define, sizeof define, "@define-color %s #%06x;\n", also ? also : "", color & 0xffffff);
            if (also) style.css = define + style.css;
            snprintf(define, sizeof define, "%s=#%06x\n", also ? also : "", color & 0xffffff);
            if (also) style.colors += define;
        }
        else if (sscanf(line.c_str(), "dpi %d", &dpi) == 1) dpi = std::clamp(dpi, 48, 960);
        else if (sscanf(line.c_str(), "flat %d", &flat) == 1 || sscanf(line.c_str(), "bar %d", &bar) == 1 || sscanf(line.c_str(), "dropshadow %d", &shadows) == 1 || sscanf(line.c_str(), "clicks %u %u", &twice, &caret) == 2) continue;
        else if (sscanf(line.c_str(), "shadow %x", &color) == 1)
        {
            char css[100];
            snprintf(css, sizeof css, "headerbar:not(:backdrop) .title { text-shadow: 1px 1px #%06x; }\n", color & 0xffffff);
            style.css += css;
        }
        else if (sscanf(line.c_str(), "font %15s %d %d %d %n", name, &pixels, &weight, &italic, &face) == 4 && face)
        {
            Font font;
            for (const char c : line.substr(size_t(face))) if (!strchr("\n\r,=\"<>&", c)) font.face += c;
            if (chosen && *chosen) font.face = chosen;
            font.pixels = std::clamp((pixels * 96 + dpi / 2) / dpi, 6, 200); font.bold = weight >= 600; font.italic = italic;
            if (!strcmp(name, "message")) scheme.message = font;
            else if (!strcmp(name, "menu")) scheme.menu = font;
            else if (!strcmp(name, "caption"))
                style.css += "headerbar .title { font: " + std::string(font.italic ? "italic " : "") + (font.bold ? "bold " : "normal ") + font.Points() + "pt \"" + font.face + "\"; }\n";
        }
        else if (!line.compare(0, 5, "part ") && !ReadPart(style.parts, line, raw, at)) { fprintf(stderr, "look-theme: %s\n", line.c_str()); return 1; }
    }
    if (const int edge = Frames(style.parts))
    {
        // The bar is over the frame too: its picture has the frame's upper corners.
        char css[700];
        snprintf(css, sizeof css, ".solid-csd decoration { padding: %1$dpx; } /* GTK 3 */\nwindow.solid-csd { padding: %1$dpx; } /* GTK 4 */\n"
            ".solid-csd headerbar.titlebar, .solid-csd .titlebar headerbar { margin: -%1$dpx -%1$dpx 0 -%1$dpx; padding: %1$dpx %2$dpx 0 %2$dpx; }\n"
            "headerbar.titlebar, .titlebar headerbar { min-height: %3$dpx; }\n", edge, edge + 2, std::clamp(bar, 10, 200));
        style.css += css;
        if (const auto button = style.parts.find("WINDOW-18-1"); button != style.parts.end())
        {
            snprintf(css, sizeof css, "headerbar button.titlebutton, windowcontrols > button { min-width: %dpx; min-height: %dpx; }\n", button->second.width, button->second.height);
            style.css += css;
        }
    }
    if (!style.parts.empty()) Composed(style.parts, int(scheme.colors[4]), flat ? int(scheme.colors[16]) : -1);
    if (sheet.empty() || scheme.message.face.empty()) { fprintf(stderr, "look-theme: %s is not all there\n", sheet.empty() ? "the program" : folder); return 1; }
    const std::string self = read("/proc/self/exe"); // another version may write the same differently
    for (const std::string *part : std::initializer_list<const std::string *>{&self, &text, &raw, &sheet, &style.css, &style.gtkrc}) scheme.more = scheme.more * 31 + g_bytes_hash(g_bytes_new_static(part->data(), part->size()));
    const std::string name = Name(scheme);
    // `name` is written last: what it names is complete.
    if (read(look / "name") != name || !fs::exists(themes / name, error))
    {
        fs::remove(look / "name", error);
        if (!Write(scheme, themes, sheet, look, "DoubleClickInterval=" + std::to_string(twice) + "\nCursorBlinkRate=" + std::to_string(2 * caret) + "\n", style.parts.empty() ? nullptr : &style) || !Put(look / "name", name)) { fprintf(stderr, "look-theme: the theme was not written\n"); return 1; }
    }
    const std::vector<uint32_t> tip = Tip(style.parts, shadows);
    const std::string clicks = "\n" + std::to_string(twice) + "\n" + std::to_string(caret);
    if (chosen && !*chosen) return tell(name + "\n" + clicks, tip) ? 0 : 1;
    return tell(name + "\n" + scheme.message.face + (scheme.message.bold ? ", Bold " : ", ") + (scheme.message.italic ? "Italic " : "") + scheme.message.Points() + clicks, tip) ? 0 : 1;
}
