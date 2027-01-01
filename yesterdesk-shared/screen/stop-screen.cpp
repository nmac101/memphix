// SPDX-License-Identifier: GPL-2.0-or-later
// stop-screen VERSION STOP REASON [LOG] [--text FILE] [--repair]: the blue screen of that
// Windows, when its session cannot start or has ended by itself. Needs no Wine and no window manager.
//   VERSION   win98, win2k, xp, win7 or reactos
//   STOP      the stop code and its parameters, in hexadecimal with commas: C000021A,1,3
//             (win98: the processor's exception, or -)
//   REASON    what happened, in plain words; LOG: the file with the messages
//   --text    that Windows' own wording (w4w writes it at setup, from the user's disc)
//   --repair  F8 is offered too
// Ends with 0 after a key, 8 after F8; 1 without a display, with the text on stderr.
#include "boot_font.h"
#include "monitor_mode.h"
#include "vga_font.h"
#include "vga_font_8x8.h"
#include <gdk/gdkkeysyms.h>
#include <glib-unix.h>
#include <sys/prctl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
constexpr int Columns = 80;
using Texts = std::map<unsigned, std::string>;
// The messages of ntoskrnl.exe: a stop code's own, and these.
enum : unsigned { Intro = 0x4000007f, First = 0x40000081, Steps = 0x40000082, Technical = 0x40000083 };

struct Version
{
    const char *name, *title;
    const unsigned char *font;
    int letter, line, wide, high; // the dots of a letter, of a line, and of the screen
    unsigned blue;
    const char *codes; // the code page of the font
};
// Sizes and colours as in screenshots of each version.
constexpr Version versions[] = {
    {"win98", "Windows 98", VgaFont, 16, 16, 720, 400, 0x0000aa, "CP437"},
    {"win2k", "Windows 2000", VgaFont8x8, 8, 9, 640, 480, 0x000080, "CP437"},
    {"xp", "Windows XP", BootFont, 13, 14, 640, 480, 0x000082, "ISO-8859-1"},
    {"win7", "Windows 7", BootFont, 13, 14, 640, 480, 0x000082, "ISO-8859-1"},
    {"reactos", "ReactOS", BootFont, 13, 14, 640, 480, 0x000080, "ISO-8859-1"},
};

// The names that Microsoft documents for the codes that the sessions use.
const std::map<unsigned, const char *> names = {
    {0x6f, "SESSION3_INITIALIZATION_FAILED"}, {0x74, "BAD_SYSTEM_CONFIG_INFO"}, {0x75, "CANNOT_WRITE_CONFIGURATION"},
    {0x7b, "INACCESSIBLE_BOOT_DEVICE"}, {0xc000021a, "STATUS_SYSTEM_PROCESS_TERMINATED"}};

// Our own wording, in the places of the real one.
Texts Own(const Version &version)
{
    const std::string title = version.title, install = std::string("yesterdesk-nt --install ") + version.name;
    return {{Intro, title + " has met a problem and was stopped, so that nothing on this\ncomputer comes to harm."},
            {First, "When this screen is here for the first time, log in again. When it\ncomes back, go through these steps:"},
            {Steps, "Think of what was installed or changed last, in Windows or in Linux.\nIf the desktop worked before that, undo it.\n\n"
                    "If that does not help, put the system files of this Windows in place\nagain. Your programs and documents stay. Log in to another desktop or\n"
                    "to a console (Ctrl+Alt+F2), and give this command:\n\n    " + install},
            {0x7b, "This Windows has to be set up once for every user. If it was, look\nwhether the disk with your home folder is there and has free space.\n"
                   "To set it up again, log in to another desktop or to a console\n(Ctrl+Alt+F2), and give this command:\n\n    " + install + (!strcmp(version.name, "reactos") ? "" : " FILE.iso")},
            {Technical, "Technical details:"}};
}

// FILE: "@" and a message's number in hexadecimal, then its lines.
Texts Read(const char *file)
{
    std::ifstream from(file);
    Texts texts;
    unsigned id = 0;
    for (std::string line; std::getline(from, line);)
        if (line[0] == '@') id = unsigned(strtoul(line.c_str() + 1, nullptr, 16));
        else texts[id] += line + "\n";
    for (auto &[number, text] : texts) text.erase(text.find_last_not_of("\n ") + 1);
    for (const unsigned needed : {Intro, First, Steps, Technical}) if (!texts.count(needed)) return {};
    return texts;
}

std::string Encoded(const std::string &text, const Version &version)
{
    gchar *plain = g_convert_with_fallback(text.c_str(), gssize(text.size()), version.codes, "UTF-8", "?", nullptr, nullptr, nullptr);
    std::string result = plain ? plain : "?";
    g_free(plain);
    return result;
}

// Lines of whole words, `room` letters long at most; `first` starts the first, `next` the others.
std::string Wrapped(const std::string &text, size_t room, const std::string &first, const std::string &next)
{
    std::istringstream words(text);
    std::string result, row = first, word;
    bool empty = true;
    while (words >> word)
    {
        if (!empty && row.size() + 1 + word.size() > room) { result += row + "\n"; row = next; empty = true; }
        row += (empty ? "" : " ") + word;
        empty = false;
    }
    return result + row;
}

struct Options { const Version *version; std::vector<unsigned> stop; std::string exception, reason, log; Texts texts; bool repair = false; };

std::string Numbers(const Options &options)
{
    char text[160];
    const bool wide = !strcmp(options.version->name, "win7"); // the only one of 64 bits
    int at = snprintf(text, sizeof text, "*** STOP: 0x%08X (", options.stop[0]);
    for (size_t i = 1; i < 5; ++i)
        at += snprintf(text + at, sizeof text - size_t(at), wide ? "%s0x%016X" : "%s0x%08X", i > 1 ? "," : "", i < options.stop.size() ? options.stop[i] : 0);
    return std::string(text) + ")";
}

std::string Nt(const Options &options)
{
    Texts texts = options.texts.empty() ? Own(*options.version) : options.texts;
    for (auto &[id, text] : texts) text = Encoded(text, *options.version);
    const unsigned code = options.stop[0];
    const auto name = names.find(code);
    const std::string title = name == names.end() ? "" : name->second;
    // Only some codes have steps of their own; the message of the others is their name.
    const bool own = code == 0x7b && texts.count(code);
    std::string reason = Wrapped(options.reason, Columns, "***  ", "     ");
    if (!options.log.empty()) reason += "\n***  Messages: " + options.log;
    std::string keys = "Press any key to end this session.";
    if (options.repair) keys += "\nPress F8 to open a terminal for repairs first.";
    const std::string steps = texts[First] + "\n\n" + texts[own ? code : unsigned(Steps)] + "\n\n";
    if (!strcmp(options.version->name, "win2k"))
        return "\n" + Numbers(options) + "\n" + title + "\n\n" + reason + "\n\n" + steps + keys;
    return "\n" + texts[Intro] + "\n\n" + (own || title.empty() ? "" : title + "\n\n") + steps + texts[Technical] + "\n\n" + Numbers(options) + "\n\n\n" +
           reason + "\n\n" + keys;
}

std::string Windows98(const Options &options)
{
    const std::string fault = options.exception == "-" ? "" : "Fatal exception " + options.exception + " in NEO98-HOST. ";
    std::string text = Wrapped(fault + options.reason, 75, "     ", "     ") + "\n\n     *  Press any key to end this session.\n";
    if (!options.log.empty()) text += Wrapped("The messages are in " + options.log, 75, "     *  ", "        ") + "\n";
    return text + "\n" + std::string(27, ' ') + "Press any key to continue ";
}

class StopScreen
{
    const Version &version;
    struct Cell { unsigned char letter = ' '; bool title = false; };
    std::vector<std::vector<Cell>> cells;
    size_t cursor_line = 0, cursor_column = 0; // of Windows 98
    GdkWindow *window = nullptr;
    cairo_surface_t *surface;
    GdkRectangle at{};
    GMainLoop *loop = g_main_loop_new(nullptr, FALSE);
    MonitorMode monitor;
    const bool repair;
    int result = 0;

    void Paint()
    {
        // A VGA in text mode shows nine dots of the eight; 640 dots have letters of eight.
        const int dots = version.wide == 720 && at.width >= 720 ? 9 : 8, wide = dots * Columns;
        cairo_surface_flush(surface);
        unsigned char *bytes = cairo_image_surface_get_data(surface);
        const int stride = cairo_image_surface_get_stride(surface);
        const bool blink = g_get_monotonic_time() / 267000 % 2;
        for (int y = 0; y < version.high; ++y)
        {
            auto *row = reinterpret_cast<unsigned *>(bytes + y * stride);
            const size_t line = size_t(y / version.line);
            const int inside = y % version.line;
            for (int x = 0; x < wide; ++x)
            {
                const size_t column = size_t(x / dots);
                const Cell cell = line < cells.size() && column < cells[line].size() ? cells[line][column] : Cell{};
                bool on = inside < version.letter && x % dots < 8 && version.font[cell.letter * version.letter + inside] & (0x80 >> x % dots);
                if (cursor_line && line == cursor_line && column == cursor_column && (inside == 13 || inside == 14)) on = blink;
                row[x] = cell.title ? (on ? version.blue : 0xaaaaaa) : on ? 0xffffff : version.blue;
            }
        }
        cairo_surface_mark_dirty(surface);
        cairo_region_t *all = gdk_window_get_clip_region(window);
        GdkDrawingContext *drawing = gdk_window_begin_draw_frame(window, all);
        cairo_t *to = gdk_drawing_context_get_cairo_context(drawing);
        cairo_set_source_rgb(to, 0, 0, 0); cairo_paint(to);
        const int left = at.x + (at.width - wide) / 2, top = at.y + (at.height - version.high) / 2;
        cairo_rectangle(to, left, top, wide, version.high); cairo_clip(to);
        cairo_set_source_surface(to, surface, left, top); cairo_paint(to);
        gdk_window_end_draw_frame(window, drawing);
        cairo_region_destroy(all);
    }
    // The keyboard is its own, also when a program that is ending still has it.
    bool Grab()
    {
        GdkSeat *seat = gdk_display_get_default_seat(gdk_window_get_display(window));
        gdk_window_raise(window);
        return gdk_seat_grab(seat, window, GDK_SEAT_CAPABILITY_ALL, TRUE, gdk_window_get_cursor(window), nullptr, nullptr, nullptr) == GDK_GRAB_SUCCESS;
    }
    void Event(GdkEvent *event)
    {
        if (event->type == GDK_EXPOSE && !event->expose.count) Paint();
        if (event->type == GDK_VISIBILITY_NOTIFY && event->visibility.state != GDK_VISIBILITY_UNOBSCURED) gdk_window_raise(window);
        if (event->type != GDK_KEY_PRESS || event->key.is_modifier) return;
        if (repair && event->key.keyval == GDK_KEY_F8) result = 8;
        g_main_loop_quit(loop);
    }

public:
    StopScreen(const Options &options, const std::string &text)
        : version(*options.version), surface(cairo_image_surface_create(CAIRO_FORMAT_RGB24, version.wide, version.high)), repair(options.repair)
    {
        cells.emplace_back();
        for (const char letter : text)
        {
            if (letter == '\n' || cells.back().size() == size_t(Columns)) cells.emplace_back();
            if (letter != '\n') cells.back().push_back({static_cast<unsigned char>(letter), false});
        }
        if (version.wide == 720)
        {
            // The title, a line below it, and all in the middle of the 25 lines.
            const std::string title = " Windows ";
            std::vector<Cell> row((Columns - title.size() + 1) / 2);
            for (const char letter : title) row.push_back({static_cast<unsigned char>(letter), true});
            cells.insert(cells.begin(), {row, {}});
            cells.insert(cells.begin(), size_t(std::max(0, 14 - int(cells.size()) / 2)), {});
            cursor_line = cells.size() - 1; cursor_column = cells.back().size();
        }
        // What is too long moves up, as it does there.
        const size_t lines = size_t(version.high / version.line);
        if (cells.size() > lines) cells.erase(cells.begin(), cells.end() - long(lines));

        GdkDisplay *display = gdk_display_get_default();
        GdkMonitor *first = gdk_display_get_primary_monitor(display);
        gdk_monitor_get_geometry(first ? first : gdk_display_get_monitor(display, 0), &at);
        GdkWindow *root = gdk_get_default_root_window();
        GdkWindowAttr wanted{};
        wanted.event_mask = GDK_EXPOSURE_MASK | GDK_KEY_PRESS_MASK | GDK_VISIBILITY_NOTIFY_MASK;
        // Over the other monitors too, which stay black.
        wanted.width = gdk_window_get_width(root); wanted.height = gdk_window_get_height(root);
        wanted.wclass = GDK_INPUT_OUTPUT; wanted.window_type = GDK_WINDOW_TEMP;
        wanted.override_redirect = TRUE;
        wanted.cursor = gdk_cursor_new_for_display(display, GDK_BLANK_CURSOR);
        window = gdk_window_new(root, &wanted, GDK_WA_NOREDIR | GDK_WA_CURSOR);
        g_object_unref(wanted.cursor);
        gdk_window_set_title(window, version.title);
        gdk_event_handler_set(+[](GdkEvent *event, gpointer self) { static_cast<StopScreen *>(self)->Event(event); }, this, nullptr);
        gdk_window_show(window);
        int w = version.wide, h = version.high, x = at.x, y = at.y;
        if (monitor.Set(w, h, x, y, version.wide == 720)) at = {x, y, w, h};
        gdk_window_invalidate_rect(window, nullptr, FALSE);
    }
    StopScreen(const StopScreen &) = delete;
    int Run()
    {
        if (!Grab()) g_timeout_add(200, +[](gpointer self) -> gboolean { return static_cast<StopScreen *>(self)->Grab() ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE; }, this);
        if (cursor_line) g_timeout_add(267, +[](gpointer self) -> gboolean { static_cast<StopScreen *>(self)->Paint(); return G_SOURCE_CONTINUE; }, this);
        // The session ends: the monitor gets its usual mode back first.
        for (const int signal : {SIGTERM, SIGINT, SIGHUP})
            g_unix_signal_add(signal, +[](gpointer loop) -> gboolean { g_main_loop_quit(static_cast<GMainLoop *>(loop)); return G_SOURCE_REMOVE; }, loop);
        g_main_loop_run(loop);
        gdk_event_handler_set(+[](GdkEvent *, gpointer) {}, nullptr, nullptr);
        monitor.Restore();
        gdk_window_destroy(window);
        gdk_display_flush(gdk_display_get_default());
        return result;
    }
};
}

int main(int argc, char **argv)
{
    Options options{};
    std::vector<std::string> words;
    for (int i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--repair")) options.repair = true;
        else if (!strcmp(argv[i], "--text") && i + 1 < argc) options.texts = Read(argv[++i]);
        else words.push_back(argv[i]);
    for (const Version &one : versions) if (!words.empty() && words[0] == one.name) options.version = &one;
    if (!options.version || words.size() < 3) { fprintf(stderr, "usage: stop-screen VERSION STOP REASON [LOG] [--text FILE] [--repair]\n"); return 2; }
    options.exception = words[1];
    std::istringstream numbers(words[1]);
    for (std::string number; std::getline(numbers, number, ',');) options.stop.push_back(unsigned(strtoull(number.c_str(), nullptr, 16)));
    if (options.stop.empty()) options.stop.push_back(0);
    options.reason = Encoded(words[2], *options.version);
    if (words.size() > 3) options.log = Encoded(words[3], *options.version);

    prctl(PR_SET_PDEATHSIG, SIGTERM); // it goes with the session
    // It is never enlarged, and looks nothing up in the settings of the desktop.
    for (const char *name : {"GDK_SCALE", "GDK_DPI_SCALE"}) unsetenv(name);
    gdk_set_allowed_backends("x11");
    if (!gdk_init_check(nullptr, nullptr))
    {
        fprintf(stderr, "%s was stopped: %s\n", options.version->title, words[2].c_str());
        if (!options.log.empty()) fprintf(stderr, "Messages: %s\n", words[3].c_str());
        return 1;
    }
    return StopScreen(options, options.version->wide == 720 ? Windows98(options) : Nt(options)).Run();
}
