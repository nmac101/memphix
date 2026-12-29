// SPDX-License-Identifier: GPL-2.0-or-later
// The setup of the desktop session (docs/DESKTOP-SESSION.md): the questions of
// host_setup_linux.h on a full screen in the text mode of DOS, 80 columns by 25
// lines, as the first half of Windows 98's own Setup looks. While Windows
// installs itself, its real screen takes the place of the text.
#pragma once
#include "host_setup_linux.h"
#include "memphix/vga_font.h"
#include <gdk/gdkkeysyms.h>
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
    std::vector<std::string> steps;
    std::string partial, elapsed;
    bool asking = false, stop = false;

public:
    std::string error; // the last one of the installer

    DosScreen()
    {
        window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        gtk_window_set_title(GTK_WINDOW(window), "Windows 98 Setup");
        gtk_window_set_decorated(GTK_WINDOW(window), FALSE);
        area = gtk_drawing_area_new();
        gtk_container_add(GTK_CONTAINER(window), area);
        g_signal_connect(area, "draw", G_CALLBACK(+[](GtkWidget *, cairo_t *to, gpointer self) -> gboolean
            { static_cast<DosScreen *>(self)->Draw(to); return TRUE; }), this);
        g_signal_connect(window, "key-press-event", G_CALLBACK(+[](GtkWidget *, GdkEventKey *event, gpointer self) -> gboolean
            { static_cast<DosScreen *>(self)->keys.push_back(*event); return TRUE; }), this);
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
    }
    ~DosScreen()
    {
        gtk_widget_destroy(window);
        if (picture) g_object_unref(picture);
        cairo_surface_destroy(surface);
    }
    DosScreen(const DosScreen &) = delete;

private:
    void Draw(cairo_t *to)
    {
        static constexpr unsigned colors[16] = {0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
                                                0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff};
        cairo_surface_flush(surface);
        unsigned char *bytes = cairo_image_surface_get_data(surface);
        const int stride = cairo_image_surface_get_stride(surface);
        for (int y = 0; y < High; ++y)
        {
            auto *row = reinterpret_cast<unsigned *>(bytes + y * stride);
            for (int x = 0; x < Wide; ++x)
            {
                const Cell &cell = cells[y / 16][x / 9];
                // A VGA shows nine dots of the eight: the last one again in line graphics.
                const int dot = x % 9 < 8 ? x % 9 : cell.letter >= 0xc0 && cell.letter <= 0xdf ? 7 : 8;
                const bool on = dot < 8 && VgaFont[cell.letter * 16 + y % 16] & (0x80 >> dot);
                row[x] = colors[on ? cell.color & 15 : cell.color >> 4];
            }
        }
        cairo_surface_mark_dirty(surface);
        const double w = gtk_widget_get_allocated_width(area), h = gtk_widget_get_allocated_height(area);
        // The letters have the shape of a 4 by 3 monitor; the colors go on to the edges of a wider one.
        const double wide = std::min(w, h * 4 / 3), high = wide * 3 / 4;
        for (int line = 0; line < Lines; ++line)
        {
            const unsigned color = colors[cells[line][0].color >> 4];
            cairo_set_source_rgb(to, (color >> 16) / 255.0, (color >> 8 & 255) / 255.0, (color & 255) / 255.0);
            const double top = line ? (h - high) / 2 + high * line / Lines : 0;
            cairo_rectangle(to, 0, std::floor(top), w, h - std::floor(top)); cairo_fill(to);
        }
        cairo_translate(to, (w - wide) / 2, (h - high) / 2);
        cairo_save(to);
        cairo_scale(to, wide / Wide, high / High);
        cairo_set_source_surface(to, surface, 0, 0);
        cairo_paint(to);
        cairo_restore(to);
        if (!picture || asking) return;
        // Above the last line, which stays that of Setup.
        const double room = high * (Lines - 1) / Lines;
        const double scale = std::min(wide / gdk_pixbuf_get_width(picture), room / gdk_pixbuf_get_height(picture));
        cairo_rectangle(to, -(w - wide) / 2, -(h - high) / 2, w, (h - high) / 2 + room); cairo_set_source_rgb(to, 0, 0, 0); cairo_fill(to);
        cairo_translate(to, (wide - gdk_pixbuf_get_width(picture) * scale) / 2, 0);
        cairo_scale(to, scale, scale);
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
        Put(1, 1, "Microsoft Windows 98 Setup", Bright);
        std::string rule; for (int i = 0; i < 28; ++i) rule += "═";
        Put(2, 0, rule, Bright);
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
        while (keys.empty()) g_main_context_iteration(nullptr, TRUE);
        const GdkEventKey key = keys.front(); keys.pop_front();
        return key;
    }
    static bool Enter(const GdkEventKey &key) { return key.keyval == GDK_KEY_Return || key.keyval == GDK_KEY_KP_Enter; }
    // F3 on every page. True: leave Setup.
    bool Leave()
    {
        Page("F3=Exit   ENTER=Continue Setup");
        int line = Paragraph(4, "Windows 98 is not set up on this computer yet.", Bright);
        line = Paragraph(line, "If you exit now you return to the login screen. Setup starts again the next time you choose Memphix.");
        Put(line, 5, "• To continue Setup, press ENTER."); Put(line + 2, 5, "• To exit Setup, press F3.");
        while (true)
        {
            const auto key = Key();
            if (key.keyval == GDK_KEY_F3) return true;
            if (Enter(key) || key.keyval == GDK_KEY_Escape) return false;
        }
    }

public:
    enum class Answer { Next, Back, Exit };

    Answer Welcome()
    {
        while (true)
        {
            Page("ENTER=Continue   F3=Exit");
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
            if (key.keyval == GDK_KEY_F3 && Leave()) return Answer::Exit;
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
                Page("ENTER=Select   ESC=Back   F3=Exit   ↑↓=Move   F2=Home   F4=Drives");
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
                    // The next name with this letter.
                    for (int i = 1; i <= last + 1; ++i)
                    {
                        const int next = (selected + i) % (last + 1);
                        if (g_unichar_tolower(g_utf8_get_char_validated(rows[size_t(next)].text.c_str(), -1)) == g_unichar_tolower(letter)) { selected = next; break; }
                    }
            }
        }
    }
    // One line of input. A key is shown in its five groups.
    Answer Ask(const std::string &title, const std::string &help, std::string &value, bool key_groups, bool may_be_empty)
    {
        std::string note;
        while (true)
        {
            Page("ENTER=Continue   ESC=Back   F3=Exit");
            int line = Paragraph(4, title, Bright);
            line = Paragraph(line, help);
            std::string shown = value;
            if (key_groups) { shown.clear(); for (size_t i = 0; i < value.size(); ++i) shown += (i && i % 5 == 0 ? "-" : "") + std::string(1, value[i]); }
            const int room = key_groups ? 30 : 68;
            shown = Fit(shown, size_t(room - 1));
            Put(line, 5, std::string(size_t(room), ' '), Input); Put(line, 5, shown + "_", Input);
            if (!note.empty()) Paragraph(line + 2, note, Warn);
            const auto key = Key();
            note.clear();
            const gunichar letter = gdk_keyval_to_unicode(key.keyval);
            if (key.keyval == GDK_KEY_F3) { if (Leave()) return Answer::Exit; }
            else if (key.keyval == GDK_KEY_Escape) return Answer::Back;
            else if (key.keyval == GDK_KEY_BackSpace)
            { if (!value.empty()) value.resize(size_t(g_utf8_find_prev_char(value.c_str(), value.c_str() + value.size()) - value.c_str())); }
            else if (Enter(key))
            {
                if (key_groups ? value.size() == 25 || (value.empty() && may_be_empty) : value.size() > 1 && value[0] == '/') return Answer::Next;
                note = key_groups ? "The product key has 25 letters and numbers." : "Type a folder that starts with /.";
            }
            else if (key.state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) {}
            else if (key_groups) { if (letter < 128 && g_ascii_isalnum(char(letter)) && value.size() < 25) value += g_ascii_toupper(char(letter)); }
            else if (letter >= ' ') { char bytes[7] = {}; bytes[g_unichar_to_utf8(letter, bytes)] = 0; value += bytes; }
        }
    }
    Answer Failed(const std::string &message)
    {
        while (true)
        {
            Page("ENTER=Try again   F3=Exit");
            int line = Paragraph(4, "Setup cannot continue.", Bright);
            line = Paragraph(line, message, Warn);
            Put(line, 5, "• To choose again, press ENTER."); Put(line + 2, 5, "• To exit Setup, press F3.");
            const auto key = Key();
            if (Enter(key)) return Answer::Next;
            if (key.keyval == GDK_KEY_F3 && Leave()) return Answer::Exit;
        }
    }
    void Begin()
    {
        steps.clear(); partial.clear(); elapsed.clear(); error.clear(); keys.clear();
        asking = stop = false;
        Working();
    }

    // --- Progress: while the installer runs ---------------------------------
    void Working()
    {
        if (asking)
        {
            Page("F3=Exit   ENTER=Continue Setup");
            const int line = Paragraph(4, "Windows 98 is being set up.", Bright);
            Paragraph(line, "If you exit now, what was installed so far is removed. To exit, press F3. To continue, press ENTER.");
        }
        else
        {
            Page("Please wait" + (elapsed.empty() ? "" : " (" + elapsed + ")") + "   F3=Exit");
            int line = Paragraph(4, "Setup is preparing your computer.", Bright);
            line = Paragraph(line, "This can take up to an hour with a CD image. You do not have to do anything; Windows starts when it is done.");
            const size_t from = steps.size() > 11 ? steps.size() - 11 : 0;
            for (size_t i = from; i < steps.size(); ++i, ++line)
                Put(line, 7, (i + 1 < steps.size() ? "√ " : "► ") + Fit(steps[i], 64), i + 1 < steps.size() ? Text : Bright);
        }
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
            else if (const size_t minutes = line.find(" min elapsed"); minutes != std::string::npos) elapsed = line.substr(0, minutes) + " minutes";
            else { line[0] = g_ascii_toupper(line[0]); steps.push_back(line); }
        }
        Working();
    }
    void Picture(const std::string &path) override
    {
        if (picture) g_object_unref(picture);
        picture = gdk_pixbuf_new_from_file(path.c_str(), nullptr);
        gtk_widget_queue_draw(area);
    }
    bool Stopped() override
    {
        for (; !keys.empty(); keys.pop_front())
        {
            const guint key = keys.front().keyval;
            if (key == GDK_KEY_F3) { if (asking) stop = true; asking = true; }
            else if (asking && (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter || key == GDK_KEY_Escape)) asking = false;
            else continue;
            Working();
        }
        return stop;
    }
};

inline bool DosForm(std::string &chosen)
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
            answer = screen.Ask("Type the product key of your Windows 98.", std::string("It has 25 letters and numbers and is on the back of the CD case or on the certificate.") +
                (zip ? " Leave it empty if the archive holds an installed Windows 98." : ""), key, true, zip);
        else if (page == 3)
            answer = screen.Ask("Setup will put Windows 98 in this folder:", "It becomes drive C: of Windows. The file or folder you chose is not changed.", to, false, false);
        else if (page == 4)
        {
            screen.Begin();
            std::string secret = key;
            const int result = Install(from, to, secret, screen);
            if (result == Cancelled) return false;
            if (!result && Valid(to)) { chosen = to; return true; }
            answer = screen.Failed(result == 3 ? "Windows Setup did not accept the product key. " + screen.error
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
