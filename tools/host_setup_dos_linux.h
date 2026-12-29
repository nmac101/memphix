// SPDX-License-Identifier: GPL-2.0-or-later
// The setup of the desktop session (docs/DESKTOP-SESSION.md): the questions of
// host_setup_linux.h on a full screen in the text mode of DOS, 80 columns by 25
// lines, as the first half of Windows 98's own Setup looks. While Windows
// installs itself, its real screen takes the place of the text: to look at
// only, so the pointer over it is the "unavailable" one and a click beeps.
// The monitor is in the mode of that time, where it has it: 720x400 for the
// text and the size of the picture, mostly 640x480, for Windows.
#pragma once
#include "host_setup_linux.h"
#include "memphix/vga_font.h"
#define Status int // Xlib's macro, which another header takes away again
#include <X11/extensions/Xrandr.h>
#undef Status
#include <linux/input.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <cmath>
#include <deque>
namespace LinuxSetup
{
class DosScreen final : public Progress
{
    static constexpr int Columns = 80, Lines = 25, Wide = 720, High = 400;
    enum : unsigned char { Text = 0x17, Bright = 0x1f, Bar = 0x70, Input = 0x70, Warn = 0x1e };
    struct Cell { unsigned char letter = ' ', color = Text; } cells[Lines][Columns];
    GtkWidget *window = nullptr, *area = nullptr;
    GdkPixbuf *picture = nullptr; // the screen of the machine that installs Windows
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, Wide, High);
    std::deque<GdkEventKey> keys;
    std::string partial, step; // the output of the installer, and what the bar says of it
    int percent = 0;
    bool asking = false, stop = false, refusing = false;
    int cursor_line = -1, cursor_column = 0; // of the blinking cursor
    double magnified = 1; // the picture, on the screen
    SDL_AudioDeviceID speaker = 0;
    int pc_speaker = -1; guint silence = 0; // its input device, and the timer that ends the tone
    RRCrtc screen = 0; RROutput output = 0; RRMode usual = 0, current = 0; // of the monitor
    int asked_w = 0, asked_h = 0;

public:
    std::string error; // the last one of the installer

    DosScreen()
    {
        window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        gtk_window_set_title(GTK_WINDOW(window), "Windows 98 Setup");
        gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
        area = gtk_drawing_area_new();
        gtk_container_add(GTK_CONTAINER(window), area);
        gtk_widget_add_events(area, GDK_BUTTON_PRESS_MASK);
        g_signal_connect(area, "button-press-event", G_CALLBACK(+[](GtkWidget *, GdkEventButton *event, gpointer self) -> gboolean
            { if (event->type == GDK_BUTTON_PRESS && static_cast<DosScreen *>(self)->refusing) static_cast<DosScreen *>(self)->Beep(); return TRUE; }), this);
        g_signal_connect(area, "draw", G_CALLBACK(+[](GtkWidget *, cairo_t *to, gpointer self) -> gboolean
            { static_cast<DosScreen *>(self)->Draw(to); return TRUE; }), this);
        g_signal_connect(window, "key-press-event", G_CALLBACK(+[](GtkWidget *, GdkEventKey *event, gpointer self) -> gboolean
            { if (!event->is_modifier) static_cast<DosScreen *>(self)->keys.push_back(*event); return TRUE; }), this);
        g_signal_connect(window, "delete-event", G_CALLBACK(+[](GtkWidget *, GdkEvent *, gpointer) -> gboolean { return TRUE; }), nullptr);
        // Nothing manages windows yet, so it takes the screen and the keyboard itself.
        GdkDisplay *display = gdk_display_get_default();
        GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
        GdkRectangle at{};
        gdk_monitor_get_geometry(monitor ? monitor : gdk_display_get_monitor(display, 0), &at);
        gtk_window_move(GTK_WINDOW(window), at.x, at.y);
        gtk_window_set_default_size(GTK_WINDOW(window), at.width, at.height);
        gtk_widget_show_all(window);
        GdkCursor *none = gdk_cursor_new_for_display(display, GDK_BLANK_CURSOR);
        gdk_window_set_cursor(gtk_widget_get_window(window), none);
        g_object_unref(none);
        gdk_window_focus(gtk_widget_get_window(window), GDK_CURRENT_TIME);
        Mode(720, 400);
    }
    ~DosScreen()
    {
        gtk_widget_destroy(window);
        if (current != usual) Switch(usual);
        if (silence) { g_source_remove(silence); Tone(0); }
        if (pc_speaker >= 0) close(pc_speaker);
        if (speaker) SDL_CloseAudioDevice(speaker);
        if (SDL_WasInit(SDL_INIT_AUDIO)) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        if (picture) g_object_unref(picture);
        cairo_surface_destroy(surface);
    }
    DosScreen(const DosScreen &) = delete;

private:
    // Windows gets the usual mode back with the destructor.
    // shortcut: a crash in Setup leaves the monitor in this mode until the X
    // server ends, a watching process if that ever happens.
    bool Switch(RRMode mode)
    {
        Display *display = gdk_x11_get_default_xdisplay();
        gdk_x11_display_error_trap_push(gdk_display_get_default());
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        XRRCrtcInfo *now = all ? XRRGetCrtcInfo(display, all, screen) : nullptr;
        const bool done = now && XRRSetCrtcConfig(display, all, screen, CurrentTime, now->x, now->y, mode, now->rotation, now->outputs, now->noutput) == RRSetConfigSuccess;
        if (now) XRRFreeCrtcInfo(now);
        if (all) XRRFreeScreenResources(all);
        XSync(display, False);
        if (gdk_x11_display_error_trap_pop(gdk_display_get_default()) || !done) return false;
        current = mode;
        return true;
    }
    void Mode(int w, int h)
    {
        if (w == asked_w && h == asked_h) return;
        asked_w = w; asked_h = h;
        Display *display = gdk_x11_get_default_xdisplay();
        gdk_x11_display_error_trap_push(gdk_display_get_default());
        XRRScreenResources *all = XRRGetScreenResourcesCurrent(display, DefaultRootWindow(display));
        for (int i = 0; all && !screen && i < all->noutput; ++i)
        {
            // The first monitor, or the primary one: that is where Windows will be.
            const RROutput primary = XRRGetOutputPrimary(display, DefaultRootWindow(display)), candidate = primary ? primary : all->outputs[i];
            XRROutputInfo *info = XRRGetOutputInfo(display, all, candidate);
            if (info && info->crtc) { screen = info->crtc; output = candidate; }
            if (info) XRRFreeOutputInfo(info);
        }
        XRRCrtcInfo *now = screen ? XRRGetCrtcInfo(display, all, screen) : nullptr;
        XRROutputInfo *info = screen ? XRRGetOutputInfo(display, all, output) : nullptr;
        // The one nearest to 60 Hz of the size, else of 640x480.
        RRMode found = 0; int found_w = 0, found_h = 0; double off = 1e9;
        for (const auto &[wide, high] : {std::pair{w, h}, {640, 480}})
            for (int i = 0; !(found && found_w != wide) && now && info && now->noutput == 1 && i < info->nmode; ++i)
                for (int k = 0; k < all->nmode; ++k)
                {
                    const XRRModeInfo &mode = all->modes[k];
                    if (mode.id != info->modes[i] || int(mode.width) != wide || int(mode.height) != high) continue;
                    const double hertz = mode.hTotal && mode.vTotal ? double(mode.dotClock) / mode.hTotal / mode.vTotal : 60;
                    if (std::abs(hertz - 60) < off) { found = mode.id; found_w = wide; found_h = high; off = std::abs(hertz - 60); }
                }
        const int x = now ? now->x : 0, y = now ? now->y : 0;
        if (now && !usual) usual = current = now->mode;
        if (now) XRRFreeCrtcInfo(now);
        if (info) XRRFreeOutputInfo(info);
        if (all) XRRFreeScreenResources(all);
        gdk_x11_display_error_trap_pop_ignored(gdk_display_get_default());
        if (found && (found == current || Switch(found)))
        {
            printf("NEO98 WIZARD mode %dx%d\n", found_w, found_h); fflush(stdout);
            gdk_window_move_resize(gtk_widget_get_window(window), x, y, found_w, found_h);
        }
    }
    // The "unavailable" pointer of Windows 98: a black ring with a stroke from
    // the upper left, 20 dots wide, with a white edge.
    static GdkCursor *Unavailable(GdkDisplay *display, int scale)
    {
        constexpr int Size = 20;
        const auto black = [](int x, int y) {
            const double dx = x - 9.5, dy = y - 9.5, r = std::sqrt(dx * dx + dy * dy);
            return r < 9 && (r > 6.4 || std::abs(x - y) <= 1);
        };
        GdkPixbuf *small = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, Size, Size);
        gdk_pixbuf_fill(small, 0);
        for (int y = 0; y < Size; ++y)
            for (int x = 0; x < Size; ++x)
            {
                const bool ink = black(x, y);
                if (!ink && !black(x - 1, y) && !black(x + 1, y) && !black(x, y - 1) && !black(x, y + 1)) continue;
                guchar *dot = gdk_pixbuf_get_pixels(small) + y * gdk_pixbuf_get_rowstride(small) + x * 4;
                dot[0] = dot[1] = dot[2] = ink ? 0 : 255; dot[3] = 255;
            }
        GdkPixbuf *large = gdk_pixbuf_scale_simple(small, Size * scale, Size * scale, GDK_INTERP_NEAREST);
        GdkCursor *cursor = gdk_cursor_new_from_pixbuf(display, large, Size * scale / 2, Size * scale / 2);
        g_object_unref(small); g_object_unref(large);
        return cursor;
    }
    void Pointer()
    {
        const bool now = picture && !asking;
        if (now) Mode(gdk_pixbuf_get_width(picture), gdk_pixbuf_get_height(picture));
        else Mode(720, 400);
        if (now == refusing) return;
        refusing = now;
        GdkDisplay *display = gdk_display_get_default();
        GdkCursor *cursor = now ? Unavailable(display, std::max(1, int(std::lround(magnified)))) : gdk_cursor_new_for_display(display, GDK_BLANK_CURSOR);
        gdk_window_set_cursor(gtk_widget_get_window(window), cursor);
        g_object_unref(cursor);
    }
    bool Tone(int hertz)
    {
        input_event event{};
        event.type = EV_SND; event.code = SND_TONE; event.value = hertz;
        return write(pc_speaker, &event, sizeof event) == ssize_t(sizeof event);
    }
    // From the PC speaker, if there is one and this user may sound it
    // (memphix/70-memphix-speaker.rules), else the same from the sound card.
    void Beep()
    {
        constexpr int Rate = 22050, Hertz = 800;
        if (pc_speaker < 0)
        {
            std::error_code none;
            for (const auto &device : std::filesystem::directory_iterator("/sys/class/input", none))
            {
                std::ifstream file(device.path() / "device/name"); std::string name;
                if (device.path().filename().string().rfind("event", 0) == 0 && std::getline(file, name) && name == "PC Speaker")
                    pc_speaker = open(("/dev/input/" + device.path().filename().string()).c_str(), O_WRONLY | O_CLOEXEC);
            }
        }
        if (pc_speaker >= 0 && Tone(Hertz))
        {
            if (silence) g_source_remove(silence);
            silence = g_timeout_add(125, +[](gpointer self) -> gboolean
                { static_cast<DosScreen *>(self)->silence = 0; static_cast<DosScreen *>(self)->Tone(0); return G_SOURCE_REMOVE; }, this);
            return;
        }
        if (!speaker && !SDL_InitSubSystem(SDL_INIT_AUDIO))
        {
            SDL_AudioSpec want{};
            want.freq = Rate; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512;
            if ((speaker = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0))) SDL_PauseAudioDevice(speaker, 0);
        }
        if (!speaker) { gdk_display_beep(gdk_display_get_default()); return; }
        std::vector<Sint16> wave(Rate / 8);
        for (size_t i = 0; i < wave.size(); ++i) wave[i] = i * Hertz * 2 / Rate % 2 ? 5000 : -5000;
        SDL_ClearQueuedAudio(speaker);
        SDL_QueueAudio(speaker, wave.data(), Uint32(wave.size() * sizeof wave[0]));
    }
    void Draw(cairo_t *to)
    {
        static constexpr unsigned colors[16] = {0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
                                                0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff};
        const double w = gtk_widget_get_allocated_width(area), h = gtk_widget_get_allocated_height(area);
        // In a mode of that time all of it, as its monitors did; 640 dots have letters of eight.
        const bool exact = (w == 720 && h == 400) || (w == 640 && h == 480);
        const int dots = exact && w == 640 ? 8 : 9;
        cairo_surface_flush(surface);
        unsigned char *bytes = cairo_image_surface_get_data(surface);
        const int stride = cairo_image_surface_get_stride(surface);
        for (int y = 0; y < High; ++y)
        {
            auto *row = reinterpret_cast<unsigned *>(bytes + y * stride);
            for (int x = 0; x < dots * Columns; ++x)
            {
                const Cell &cell = cells[y / 16][x / dots];
                // A VGA shows nine dots of the eight: the last one again in line graphics.
                const int dot = x % dots < 8 ? x % dots : cell.letter >= 0xc0 && cell.letter <= 0xdf ? 7 : 8;
                const bool on = dot < 8 && VgaFont[cell.letter * 16 + y % 16] & (0x80 >> dot);
                row[x] = colors[on ? cell.color & 15 : cell.color >> 4];
            }
        }
        // The cursor of a VGA: two lines of the cell, about twice a second.
        if (cursor_line >= 0 && g_get_monotonic_time() / 267000 % 2)
            for (int y = 13; y < 15; ++y)
                for (int x = 0; x < dots; ++x)
                    reinterpret_cast<unsigned *>(bytes + (cursor_line * 16 + y) * stride)[cursor_column * dots + x] = colors[cells[cursor_line][cursor_column].color & 15];
        cairo_surface_mark_dirty(surface);
        // The letters have the shape of a 4 by 3 monitor; the colors go on to the edges of a wider one.
        const double wide = exact ? w : std::min(w, h * 4 / 3), high = exact ? h : wide * 3 / 4;
        for (int line = 0; line < Lines; ++line)
        {
            const unsigned color = colors[cells[line][0].color >> 4];
            cairo_set_source_rgb(to, (color >> 16) / 255.0, (color >> 8 & 255) / 255.0, (color & 255) / 255.0);
            const double top = line ? (h - high) + high * line / Lines : 0;
            cairo_rectangle(to, 0, std::floor(top), w, h - std::floor(top)); cairo_fill(to);
        }
        cairo_translate(to, (w - wide) / 2, (h - high));
        cairo_save(to);
        cairo_scale(to, wide / (dots * Columns), high / High);
        cairo_set_source_surface(to, surface, 0, 0);
        cairo_paint(to);
        cairo_restore(to);
        if (!picture || asking) return;
        // All of the monitor in its mode, else above the last line, which stays
        // that of Setup. 4 by 3 as well, whatever the dots.
        const bool all = current != usual;
        const double tall = all ? h : high * (Lines - 1) / Lines, broad = all ? w : tall * 4 / 3;
        cairo_identity_matrix(to);
        cairo_rectangle(to, 0, 0, w, all ? h : (h - high) + tall); cairo_set_source_rgb(to, 0, 0, 0); cairo_fill(to);
        cairo_translate(to, (w - broad) / 2, all ? 0 : (h - high));
        cairo_scale(to, broad / gdk_pixbuf_get_width(picture), tall / gdk_pixbuf_get_height(picture));
        gdk_cairo_set_source_pixbuf(to, picture, 0, 0);
        cairo_paint(to);
    }
    void Put(int line, int column, const std::string &text, unsigned char color = Text)
    {
        // Paths are UTF-8, the screen is code page 437, whose signs below the
        // space iconv takes for control characters.
        static const std::pair<const char *, unsigned char> signs[] = {{"•", 7}, {"►", 16}, {"↑", 24}, {"↓", 25}};
        for (const char *at = text.c_str(); *at && column < Columns; at = g_utf8_next_char(at), ++column)
        {
            const std::string letter(at, size_t(g_utf8_next_char(at) - at));
            unsigned char code = '?';
            if (gchar *plain = g_convert(letter.c_str(), -1, "CP437", "UTF-8", nullptr, nullptr, nullptr)) { code = static_cast<unsigned char>(*plain); g_free(plain); }
            for (const auto &[sign, value] : signs) if (letter == sign) code = value;
            cells[line][column] = {code, color};
        }
    }
    static size_t Length(const std::string &text) { return size_t(g_utf8_strlen(text.c_str(), gssize(text.size()))); }
    // The end of a text that is too long: of a path that is what matters.
    static std::string Fit(const std::string &text, size_t room)
    {
        if (!g_utf8_validate(text.c_str(), gssize(text.size()), nullptr)) return "?";
        const size_t length = Length(text);
        return length <= room ? text : "..." + std::string(g_utf8_offset_to_pointer(text.c_str(), glong(length - room + 3)));
    }
    // Lines of at most 70 columns; returns the line after them.
    int Paragraph(int line, const std::string &text, unsigned char color = Text, int column = 5)
    {
        std::istringstream words(text); std::string word, row;
        while (words >> word)
        {
            if (!row.empty() && Length(row) + 1 + Length(word) > size_t(75 - column)) { Put(line++, column, row, color); row.clear(); }
            row += (row.empty() ? "" : " ") + Fit(word, size_t(75 - column));
        }
        Put(line++, column, row, color);
        return line + 1;
    }
    void Page(const std::string &bar)
    {
        for (auto &line : cells) for (Cell &cell : line) cell = {};
        cursor_line = -1;
        Put(1, 1, "Microsoft Windows 98 Setup");
        std::string rule; for (int i = 0; i < 27; ++i) rule += "═";
        Put(2, 0, rule);
        Put(24, 0, std::string(Columns, ' '), Bar);
        Put(24, 2, bar, Bar);
    }
    void Frame(int top, int left, int bottom, int right)
    {
        std::string rule; for (int i = left + 1; i < right; ++i) rule += "─";
        Put(top, left, "┌" + rule + "┐"); Put(bottom, left, "└" + rule + "┘");
        for (int line = top + 1; line < bottom; ++line) { Put(line, left, "│"); Put(line, right, "│"); }
    }
    GdkEventKey Key()
    {
        gtk_widget_queue_draw(area);
        const guint blink = cursor_line < 0 ? 0 : g_timeout_add(89, +[](gpointer area) -> gboolean { gtk_widget_queue_draw(GTK_WIDGET(area)); return G_SOURCE_CONTINUE; }, area);
        while (keys.empty()) g_main_context_iteration(nullptr, TRUE);
        if (blink) g_source_remove(blink);
        const GdkEventKey key = keys.front(); keys.pop_front();
        return key;
    }
    static bool Enter(const GdkEventKey &key) { return key.keyval == GDK_KEY_Return || key.keyval == GDK_KEY_KP_Enter; }
    // F3 on every page. True: leave Setup.
    bool Leave()
    {
        Page("F3=Exit  ENTER=Continue Setup");
        int line = Paragraph(4, "Windows 98 is not set up on this computer yet.", Bright);
        line = Paragraph(line, "If you exit now you return to the login screen. Setup starts again the next time you choose Memphix.");
        Put(line, 5, "• To continue Setup, press ENTER."); Put(line + 2, 5, "• To exit Setup, press F3.");
        while (true)
        {
            const auto key = Key();
            if (key.keyval == GDK_KEY_F3) return true;
            if (Enter(key) || key.keyval == GDK_KEY_Escape) return false;
            Beep();
        }
    }

public:
    enum class Answer { Next, Back, Exit };

    Answer Welcome()
    {
        while (true)
        {
            Page("ENTER=Continue  F3=Exit");
            int line = Paragraph(4, "Welcome to Setup.", Bright);
            line = Paragraph(line, "The Setup program prepares Windows 98 to run as the desktop of this computer.");
            line = Paragraph(line, "You need one of these:");
            Put(line, 7, "• a CD image of Windows 98 Second Edition (ISO) and its product key,");
            Put(line + 1, 7, "• a ZIP or 7z archive with that image, or");
            Put(line + 2, 7, "• a folder or ZIP archive with an installed Windows 98.");
            Put(line + 5, 5, "• To set up Windows 98 now, press ENTER.");
            Put(line + 7, 5, "• To quit Setup without installing Windows 98, press F3.");
            const auto key = Key();
            if (Enter(key)) return Answer::Next;
            if (key.keyval != GDK_KEY_F3) Beep();
            else if (Leave()) return Answer::Exit;
        }
    }
    // The CD image, archive or folder. `at` is where it looks, kept for the next time.
    Answer Choose(std::filesystem::path &at, std::string &chosen)
    {
        namespace fs = std::filesystem;
        struct Row { std::string text; fs::path path; bool folder, use; };
        constexpr int Top = 9, Rows = 12;
        std::string from; // the folder just left stays selected
        while (true)
        {
            std::vector<Row> rows;
            if (Valid(at.string())) rows.push_back({"<Use the Windows 98 in this folder>", at, true, true});
            if (at.has_relative_path()) rows.push_back({"..", at.parent_path(), true, false});
            const size_t fixed = rows.size();
            std::error_code problem;
            for (fs::directory_iterator entry(at, fs::directory_options::skip_permission_denied, problem), end; !problem && entry != end; entry.increment(problem))
            {
                const std::string name = entry->path().filename().string();
                if (name.empty() || name[0] == '.') continue;
                std::error_code unknown;
                const bool folder = entry->is_directory(unknown);
                gchar *lower = g_ascii_strdown(entry->path().extension().c_str(), -1);
                const std::string kind = lower; g_free(lower);
                if (folder || kind == ".iso" || kind == ".zip" || kind == ".7z") rows.push_back({name, entry->path(), folder, false});
            }
            std::sort(rows.begin() + long(fixed), rows.end(), [](const Row &a, const Row &b)
                { return a.folder != b.folder ? a.folder : strcasecmp(a.text.c_str(), b.text.c_str()) < 0; });
            int selected = 0;
            for (size_t i = 0; i < rows.size(); ++i) if (rows[i].text == from) selected = int(i);
            while (true)
            {
                Page("ENTER=Select  ESC=Back  F3=Exit   ↑↓=Move   F2=Home   F4=Drives");
                Paragraph(4, "Choose the CD image, the archive or the folder with Windows 98.", Bright);
                Put(6, 5, "Folder: " + Fit(at.string(), 62));
                Frame(Top - 1, 4, Top + Rows, 75);
                const int last = int(rows.size()) - 1;
                selected = std::clamp(selected, 0, std::max(last, 0));
                const int first = std::max(0, selected - Rows + 1);
                for (int i = 0; i < Rows && first + i <= last; ++i)
                {
                    const Row &row = rows[size_t(first + i)];
                    const auto color = first + i == selected ? Bar : Text;
                    Put(Top + i, 5, std::string(70, ' '), color);
                    Put(Top + i, 6, Fit(row.text, 58), color);
                    if (row.folder && !row.use) Put(Top + i, 68, "<DIR>", color);
                }
                if (first) Put(Top, 75, "↑"); if (first + Rows <= last) Put(Top + Rows - 1, 75, "↓");
                if (problem) Put(22, 5, "This folder cannot be read.", Warn);
                else if (last < 1) Put(22, 5, "There is no folder, ISO, ZIP or 7z file here.");
                const auto key = Key();
                if (key.keyval == GDK_KEY_Up) --selected;
                else if (key.keyval == GDK_KEY_Down) ++selected;
                else if (key.keyval == GDK_KEY_Page_Up) selected -= Rows;
                else if (key.keyval == GDK_KEY_Page_Down) selected += Rows;
                else if (key.keyval == GDK_KEY_Home) selected = 0;
                else if (key.keyval == GDK_KEY_End) selected = last;
                else if (key.keyval == GDK_KEY_F3) { if (Leave()) return Answer::Exit; }
                else if (key.keyval == GDK_KEY_Escape) return Answer::Back;
                else if (key.keyval == GDK_KEY_F2) { at = g_get_home_dir(); from.clear(); break; }
                else if (key.keyval == GDK_KEY_F4)
                {
                    // Where sticks and disks are mounted: Fedora and Arch, then Debian.
                    const fs::path user = g_get_user_name();
                    for (const fs::path &place : {"/run/media" / user, "/media" / user, fs::path("/mnt"), fs::path("/")})
                        if (std::error_code none; fs::is_directory(place, none)) { at = place; break; }
                    from.clear(); break;
                }
                else if ((key.keyval == GDK_KEY_BackSpace || key.keyval == GDK_KEY_Left) && at.has_relative_path())
                { from = at.filename().string(); at = at.parent_path(); break; }
                else if (Enter(key) && last >= 0)
                {
                    const Row row = rows[size_t(selected)];
                    if (row.use || !row.folder) { chosen = row.path.string(); return Answer::Next; }
                    from = row.text == ".." ? at.filename().string() : "";
                    at = row.path; break;
                }
                else if (const gunichar letter = gdk_keyval_to_unicode(key.keyval); letter > ' ')
                {
                    // The next name with this letter.
                    int i = 1;
                    for (; i <= last + 1; ++i)
                    {
                        const int next = (selected + i) % (last + 1);
                        if (g_unichar_tolower(g_utf8_get_char_validated(rows[size_t(next)].text.c_str(), -1)) == g_unichar_tolower(letter)) { selected = next; break; }
                    }
                    if (i > last + 1) Beep();
                }
                else Beep();
            }
        }
    }
    // One line of input in a box, as the setup of Windows 3.1 has it. A key is
    // shown in its five groups.
    Answer Ask(const std::string &title, const std::vector<std::string> &help, const std::string &last, std::string &value, bool key_groups, bool may_be_empty)
    {
        std::string note;
        while (true)
        {
            Page("ENTER=Continue  F3=Exit  ESC=Back");
            int line = Paragraph(4, title);
            for (const std::string &text : help) { Put(line, 7, "•"); line = Paragraph(line, text, Text, 9) - 1; }
            Frame(line + 1, 5, line + 3, 74);
            line += 2;
            if (key_groups)
            {
                Put(line, 7, "Product key:");
                for (int i = 0; i < 25; ++i)
                {
                    if (i && i % 5 == 0) Put(line, 20 + i / 5 * 6 - 1, "-");
                    Put(line, 20 + i / 5 * 6 + i % 5, size_t(i) < value.size() ? std::string(1, value[size_t(i)]) : " ", Input);
                }
                const int at = std::min(int(value.size()), 24);
                cursor_column = 20 + at / 5 * 6 + at % 5;
            }
            else
            {
                const std::string shown = Fit(value, 65);
                Put(line, 7, std::string(66, ' '), Input); Put(line, 7, shown, Input);
                cursor_column = 7 + int(Length(shown));
            }
            cursor_line = line;
            line = Paragraph(line + 3, last);
            if (!note.empty()) Paragraph(line, note, Warn);
            const auto key = Key();
            note.clear();
            const gunichar letter = gdk_keyval_to_unicode(key.keyval);
            if (key.keyval == GDK_KEY_F3) { if (Leave()) return Answer::Exit; }
            else if (key.keyval == GDK_KEY_Escape) return Answer::Back;
            else if (key.keyval == GDK_KEY_BackSpace && !value.empty())
                value.resize(size_t(g_utf8_find_prev_char(value.c_str(), value.c_str() + value.size()) - value.c_str()));
            else if (Enter(key))
            {
                if (key_groups ? value.size() == 25 || (value.empty() && may_be_empty) : value.size() > 1 && value[0] == '/') return Answer::Next;
                note = key_groups ? "The product key has 25 letters and numbers." : "Type a folder that starts with /.";
                Beep();
            }
            else if (key.state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) Beep();
            else if (key_groups && letter < 128 && g_ascii_isalnum(char(letter)) && value.size() < 25) value += g_ascii_toupper(char(letter));
            else if (key_groups && letter == '-') {} // they are there already
            else if (!key_groups && letter >= ' ' && letter != 127) { char bytes[7] = {}; bytes[g_unichar_to_utf8(letter, bytes)] = 0; value += bytes; }
            else Beep();
        }
    }
    Answer Failed(const std::string &message)
    {
        while (true)
        {
            Page("ENTER=Try again  F3=Exit");
            int line = Paragraph(4, "Setup cannot continue.", Bright);
            line = Paragraph(line, message, Warn);
            Put(line, 5, "• To choose again, press ENTER."); Put(line + 2, 5, "• To exit Setup, press F3.");
            const auto key = Key();
            if (Enter(key)) return Answer::Next;
            if (key.keyval != GDK_KEY_F3) Beep();
            else if (Leave()) return Answer::Exit;
        }
    }
    void Begin()
    {
        partial.clear(); step.clear(); percent = 0; error.clear(); keys.clear();
        asking = stop = false;
        Working();
    }

    // --- Progress: while the installer runs ---------------------------------
    void Working()
    {
        if (asking)
        {
            Page("F3=Exit  ENTER=Continue Setup");
            const int line = Paragraph(4, "Windows 98 is being set up.", Bright);
            Paragraph(line, "If you exit now, what was installed so far is removed. To exit, press F3. To continue, press ENTER.");
        }
        else
        {
            // As the text mode of Windows NT shows it: no keys in the bar, but what it copies.
            Page("");
            int line = Paragraph(4, "Please wait while Setup copies files to your hard disk.");
            line = Paragraph(line, "This takes a few minutes, on an old computer longer. Windows starts when Setup is complete. To exit Setup, press F3.");
            Frame(12, 9, 19, 70);
            Put(13, 11, "Setup is copying files...");
            Put(15, percent < 10 ? 39 : 38, std::to_string(percent) + "%");
            Frame(16, 13, 18, 66);
            for (int i = 0; i < 52 * percent / 100; ++i) Put(17, 14 + i, "█", Warn);
            if (!step.empty()) Put(24, 48, "│" + Fit(step, 30), Bar);
        }
        Pointer();
        gtk_widget_queue_draw(area);
    }
    void Output(const std::string &text) override
    {
        partial += text;
        for (size_t end; (end = partial.find('\n')) != std::string::npos; partial.erase(0, end + 1))
        {
            std::string line = partial.substr(0, end);
            if (line.rfind("setup: ", 0)) continue;
            line.erase(0, 7);
            if (!line.rfind("ERROR: ", 0)) error = line.substr(7);
            else if (!line.rfind("file ", 0)) step = "Copying: " + line.substr(5);
            else if (line.empty() || line.find(" min elapsed") != std::string::npos) continue;
            else
            {
                // How far a step begins. shortcut: shares of the time guessed from one
                // installation, so it goes in jumps; count the files when that is too coarse.
                static const struct { const char *text; int percent; const char *shown; } known[] = {
                    {"checking the ISO", 0, "Checking the CD image"}, {"unpacking the cabinets", 4, "Copying files"},
                    {"laying out the files", 12, "Copying files"}, {"checking the product key", 24, "Checking the product key"},
                    {"installing the device classes", 28, "Installing device classes"}, {"installing Windows 98", 36, "Installing Windows 98"},
                    {"installing the devices", 60, "Installing devices"}, {"running the jobs", 72, "Running first start jobs"},
                    {"finishing drive C:", 92, "Finishing drive C:"}, {"Windows 98 installed", 96, "Finishing drive C:"},
                    {"copying Windows 98", 4, "Copying files"}, {"checking and extracting", 4, "Extracting files"},
                    {"preparing Windows 98", 70, "Preparing Windows 98"}, {"recording checksums", 97, "Checking files"},
                    {"Windows 98 ready", 100, "Finishing drive C:"}};
                line[0] = g_ascii_toupper(line[0]); step = line;
                for (const auto &one : known)
                    if (!g_ascii_strncasecmp(line.c_str(), one.text, strlen(one.text))) { step = one.shown; percent = std::max(percent, one.percent); }
            }
        }
        Working();
    }
    void Picture(const std::string &path) override
    {
        if (picture) g_object_unref(picture);
        picture = gdk_pixbuf_new_from_file(path.c_str(), nullptr);
        if (picture) magnified = current != usual ? 1 : gtk_widget_get_allocated_height(area) / 480.0;
        Pointer();
        gtk_widget_queue_draw(area);
    }
    bool Stopped() override
    {
        for (; !keys.empty(); keys.pop_front())
        {
            const guint key = keys.front().keyval;
            if (key == GDK_KEY_F3) { if (asking) stop = true; asking = true; }
            else if (asking && (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter || key == GDK_KEY_Escape)) asking = false;
            else { Beep(); continue; }
            Working();
        }
        return stop;
    }
};

inline bool DosForm(std::string &chosen, bool qemu)
{
    using Answer = DosScreen::Answer;
    DosScreen screen;
    std::filesystem::path at = g_get_home_dir();
    if (const char *downloads = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD); downloads && std::filesystem::is_directory(downloads)) at = downloads;
    std::string from, key, to = DataDirectory() + "/Machines/Windows98";
    int page = 0;
    while (true)
    {
        Answer answer = Answer::Next;
        const bool folder = std::filesystem::is_directory(from), zip = g_str_has_suffix(from.c_str(), ".zip") || g_str_has_suffix(from.c_str(), ".ZIP");
        if (page == 0) answer = screen.Welcome();
        else if (page == 1)
        {
            answer = screen.Choose(at, from);
            if (answer == Answer::Next && Installed(from)) { chosen = from; return true; }
        }
        else if (page == 2 && !folder)
        {
            std::vector<std::string> help{"The product key has 25 letters and numbers. It is on the back of the CD case or on the Certificate of Authenticity.",
                                          "To correct a mistake, press the BACKSPACE key. Then type the right letter or number."};
            if (zip) help.push_back("If the archive holds an installed Windows 98, leave the key empty.");
            answer = screen.Ask("Type the product key for your copy of Windows 98:", help, "When the product key shown above is correct, press ENTER to continue Setup.", key, true, zip);
        }
        else if (page == 3)
            answer = screen.Ask("Setup is ready to set up Windows 98 in the following folder, which becomes drive C: of Windows:",
                                {"To use another folder, press the BACKSPACE key to erase the name shown. Then type the name of the folder.",
                                 "The file or folder you chose before is not changed."},
                                "When the folder shown above is where you want to set up Windows, press ENTER to continue Setup.", to, false, false);
        else if (page == 4)
        {
            screen.Begin();
            std::string secret = key;
            setenv("NEO98_SETUP_FILES", "1", 1); // the name of each file as well
            const int result = Install(from, to, secret, qemu, screen);
            unsetenv("NEO98_SETUP_FILES");
            if (result == Cancelled) return false;
            if (!result && Valid(to)) { chosen = to; return true; }
            answer = screen.Failed(result == 3 && screen.error.empty() ? "Windows Setup did not accept the product key."
                                               : screen.error.empty() ? "The installer stopped without a message." : screen.error);
            // To the question whose answer was wrong.
            if (answer == Answer::Next) { page = result == 3 ? 2 : 1; continue; }
        }
        if (answer == Answer::Exit) return false;
        page += answer == Answer::Next ? 1 : -1;
        if (page == 2 && std::filesystem::is_directory(from) && answer == Answer::Back) page = 1;
    }
}
}
