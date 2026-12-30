// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_gtk_linux.h"
#include "host_settings.h"
#include <fcntl.h>
#include <sys/wait.h>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <csignal>
#include <functional>
#include <sstream>
namespace LinuxSetup
{
inline std::string DataDirectory()
{
    const char *xdg = getenv("XDG_DATA_HOME");
    return (xdg && *xdg ? std::string(xdg) : HostSettings::Home() + "/.local/share") + "/neo98";
}
// Where Setup puts a new drive C:. An installed one stays where it is: the
// settings keep its path (FirstRun).
inline std::string DefaultMachine() { return HostSettings::Home() + "/.memphix/Windows98"; }
inline bool Valid(const std::string &root)
{
    for (const char *name : {"WINDOWS/EXPLORER.EXE", "WINDOWS/SYSTEM.DAT", "WINDOWS/USER.DAT", "WINDOWS/FONTS/VGAFIX.FON"})
        if (!std::filesystem::is_regular_file(std::filesystem::path(root) / name)) return false;
    return true;
}
// The file chooser portal of the desktop (XDG Desktop Portal) is there and can
// pick folders, which came with version 3. GTK itself asks before a folder
// only: for a file without a portal its chooser would never appear.
inline bool HasFileChooserPortal()
{
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
    if (!bus) return false;
    GVariant *reply = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
        "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", "org.freedesktop.portal.FileChooser", "version"),
        G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, 5000, nullptr, nullptr);
    g_object_unref(bus);
    if (!reply) return false;
    GVariant *version = nullptr; g_variant_get(reply, "(v)", &version);
    const bool usable = g_variant_is_of_type(version, G_VARIANT_TYPE_UINT32) && g_variant_get_uint32(version) >= 3;
    g_variant_unref(version); g_variant_unref(reply);
    return usable;
}
struct Picker
{
    GtkWindow *parent;
    GtkEntry *entry;
    bool directory;
    GtkFileChooserNative *chooser = nullptr;

    void Close()
    {
        if (!chooser) return;
        g_signal_handlers_disconnect_by_data(chooser, this);
        gtk_native_dialog_destroy(GTK_NATIVE_DIALOG(chooser));
        g_object_unref(chooser); chooser = nullptr;
    }
    void Show()
    {
        if (chooser) return;
        chooser = gtk_file_chooser_native_new(directory ? "Choose a Windows 98 folder" : "Choose an ISO, ZIP or 7z file",
            parent, directory ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN, "Choose", "Cancel");
        // The setup window is modal. Its input grab must pass to this child.
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser), TRUE);
        const char *source = gtk_entry_get_text(entry);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(chooser),
            g_file_test(source, G_FILE_TEST_IS_DIR) ? source : g_get_home_dir());
        g_signal_connect(chooser, "response", G_CALLBACK(+[](GtkNativeDialog *dialog, gint response, gpointer data) {
            auto &picker = *static_cast<Picker *>(data);
            if (response == GTK_RESPONSE_ACCEPT)
            {
                char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
                if (path) { gtk_entry_set_text(picker.entry, path); g_free(path); }
            }
            picker.Close();
        }), this);
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
    }
    ~Picker() { Close(); }
};
inline std::string Script()
{
    if (const char *path = getenv("NEO98_SETUP_SCRIPT"); path && *path) return path;
    const auto exe = std::filesystem::path(HostSettings::Executable());
    const auto packaged = exe.parent_path() / "../share/neo98/setup/tools/linux_setup.py";
    if (std::filesystem::is_regular_file(packaged)) return packaged.string();
    return (exe.parent_path() / "../../tools/linux_setup.py").string();
}
// The drive C: has been through a setup of Neo98 already.
inline bool Installed(const std::string &root)
{
    return Valid(root) && std::filesystem::is_regular_file(LegacyData::ReadPath(root + "/.neo98-setup.json"));
}
// What a form shows while the installer runs.
struct Progress
{
    virtual ~Progress() = default;
    virtual void Output(const std::string &text) = 0;
    // The screen of the machine that installs Windows, twice a second. No file: none.
    virtual void Picture(const std::string &path) = 0;
    // The person wants to stop.
    virtual bool Stopped() = 0;
};
constexpr int Cancelled = -1;
// Runs tools/linux_setup.py to its end: its exit code, 3 for a refused key.
inline int Install(const std::string &from, const std::string &to, std::string &secret, bool qemu, Progress &progress)
{
    const std::string mode = std::filesystem::is_directory(from) ? "import" : "auto";
    gchar *preview_directory = g_dir_make_tmp("neo98-preview-XXXXXX", nullptr);
    if (!preview_directory) { progress.Output("setup: ERROR: Could not create the temporary preview folder.\n"); return 1; }
    const std::string preview_path = std::string(preview_directory) + "/live.png";
    std::vector<std::string> args{"python3", "-u", Script(), mode, from, "--target", to, "--work", DataDirectory() + "/setup", "--preview", preview_path};
    if (qemu) args.push_back("--qemu");
    std::vector<char *> command; for (auto &argument : args) command.push_back(argument.data()); command.push_back(nullptr);
    GPid pid = 0; int input = -1, output = -1, errors = -1; GError *error = nullptr;
    if (!g_spawn_async_with_pipes(nullptr, command.data(), nullptr, GSpawnFlags(G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD), nullptr, nullptr,
        &pid, &input, &output, &errors, &error))
    { progress.Output(std::string("setup: ERROR: Could not start setup: ") + error->message + "\n"); g_error_free(error); rmdir(preview_directory); g_free(preview_directory); return 1; }
    secret += '\n';
    if (mode == "auto")
    {
        struct sigaction ignore = {}, previous = {};
        ignore.sa_handler = SIG_IGN; sigemptyset(&ignore.sa_mask);
        sigaction(SIGPIPE, &ignore, &previous);
        const ssize_t sent = write(input, secret.data(), secret.size()); (void)sent;
        sigaction(SIGPIPE, &previous, nullptr);
    }
    std::fill(secret.begin(), secret.end(), '\0'); secret.clear(); close(input);
    fcntl(output, F_SETFL, O_NONBLOCK); fcntl(errors, F_SETFL, O_NONBLOCK);
    bool cancelled = false, child_done = false; int result = 0;
    auto killed = std::chrono::steady_clock::time_point{};
    auto next_frame = std::chrono::steady_clock::now();
    const auto drain = [&] {
        for (int fd : {output, errors}) { char bytes[4096]; ssize_t count; while ((count = read(fd, bytes, sizeof bytes)) > 0) progress.Output(std::string(bytes, size_t(count))); }
    };
    while (!child_done)
    {
        if (std::chrono::steady_clock::now() >= next_frame)
        {
            progress.Picture(preview_path);
            next_frame = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        }
        LinuxGtk::Pump();
        if (progress.Stopped() && !cancelled) { cancelled = true; kill(pid, SIGTERM); killed = std::chrono::steady_clock::now(); }
        if (cancelled && std::chrono::steady_clock::now() - killed > std::chrono::seconds(5)) kill(pid, SIGKILL);
        drain();
        const pid_t waited = waitpid(pid, &result, WNOHANG);
        child_done = waited == pid || (waited < 0 && errno != EINTR);
        if (!child_done) g_usleep(20000);
    }
    drain(); close(output); close(errors);
    g_spawn_close_pid(pid);
    unlink(preview_path.c_str()); unlink((preview_path + ".tmp").c_str());
    rmdir(preview_directory); g_free(preview_directory);
    return cancelled ? Cancelled : WIFEXITED(result) ? WEXITSTATUS(result) : 1;
}
inline bool Form(std::string &chosen, bool qemu)
{
    GtkWidget *window = gtk_dialog_new_with_buttons("Set up Neo98", nullptr, GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL, "Start", GTK_RESPONSE_OK, nullptr);
    gtk_window_set_default_size(GTK_WINDOW(window), 650, 510);
    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(window)); gtk_container_set_border_width(GTK_CONTAINER(box), 20);
    GtkWidget *intro = gtk_label_new("Choose your Windows 98 installation folder or import it from a ZIP archive.\n"
        "Neo98 can install a new machine from a Windows 98 SE ISO, including one inside a ZIP or 7z archive.");
    gtk_label_set_line_wrap(GTK_LABEL(intro), TRUE); gtk_box_pack_start(GTK_BOX(box), intro, FALSE, FALSE, 8);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8); gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 8);
    GtkWidget *folder = gtk_button_new_with_label("Choose an existing folder…"), *image = gtk_button_new_with_label("Choose an ISO, ZIP or 7z file…");
    gtk_box_pack_start(GTK_BOX(row), folder, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(row), image, TRUE, TRUE, 0);
    GtkWidget *source = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(source), "Windows 98 folder, ISO, ZIP or 7z");
    gtk_box_pack_start(GTK_BOX(box), source, FALSE, FALSE, 4);
    GtkWidget *target = gtk_entry_new(); const std::string destination = DefaultMachine();
    gtk_entry_set_text(GTK_ENTRY(target), destination.c_str());
    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("Destination folder for an import or new installation"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), target, FALSE, FALSE, 4);
    // Readable, as on the Mac and in Windows Setup: 25 characters typed from
    // a sticker need to be compared with it.
    GtkWidget *key = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(key), 64);
    gtk_entry_set_placeholder_text(GTK_ENTRY(key), "Windows 98 product key, required only for ISO installation");
    gtk_box_pack_start(GTK_BOX(box), key, FALSE, FALSE, 8);
    GtkWidget *preview = gtk_image_new();
    gtk_box_pack_start(GTK_BOX(box), preview, FALSE, FALSE, 4);
    GtkWidget *progress = gtk_progress_bar_new(); gtk_box_pack_start(GTK_BOX(box), progress, FALSE, FALSE, 4);
    GtkWidget *scroll = gtk_scrolled_window_new(nullptr, nullptr), *text = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(text), FALSE); gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(text), GTK_WRAP_WORD_CHAR);
    gtk_container_add(GTK_CONTAINER(scroll), text); gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 8);
    GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text));
    Picker pick_folder{GTK_WINDOW(window), GTK_ENTRY(source), true}, pick_image{GTK_WINDOW(window), GTK_ENTRY(source), false};
    auto pick = +[](GtkButton *, gpointer data) { static_cast<Picker *>(data)->Show(); };
    g_signal_connect(folder, "clicked", G_CALLBACK(pick), &pick_folder); g_signal_connect(image, "clicked", G_CALLBACK(pick), &pick_image);
    int response = 0; g_signal_connect(window, "response", G_CALLBACK(+[](GtkDialog *, gint value, gpointer data) { *static_cast<int *>(data) = value; }), &response);
    // Escape and the close button: GTK would destroy the window after the answer, and the loops below still use it.
    g_signal_connect(window, "delete-event", G_CALLBACK(+[](GtkWidget *, GdkEvent *, gpointer data) -> gboolean {
        *static_cast<int *>(data) = GTK_RESPONSE_DELETE_EVENT; return TRUE; }), &response);
    gtk_widget_show_all(window);
    // Test input follows the same form and response path as the buttons.
    if (const char *test = getenv("NEO98_LINUX_SETUP_SOURCE"))
    { gtk_entry_set_text(GTK_ENTRY(source), test); if (const char *to = getenv("NEO98_LINUX_SETUP_TARGET")) gtk_entry_set_text(GTK_ENTRY(target), to); response = GTK_RESPONSE_OK; }
    auto append = [&](const std::string &message) {
        GtkTextIter end; gtk_text_buffer_get_end_iter(buffer, &end); gtk_text_buffer_insert(buffer, &end, message.c_str(), int(message.size()));
        if (gtk_text_buffer_get_char_count(buffer) > 100000)
        { GtkTextIter start, until; gtk_text_buffer_get_start_iter(buffer, &start); gtk_text_buffer_get_iter_at_offset(buffer, &until, 20000); gtk_text_buffer_delete(buffer, &start, &until); }
        // The newest line stays in view: the log is what shows that setup goes on.
        gtk_text_buffer_get_end_iter(buffer, &end); gtk_text_buffer_place_cursor(buffer, &end);
        gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(text), gtk_text_buffer_get_insert(buffer));
        printf("%s", message.c_str()); fflush(stdout);
    };
    // The output of setup, line by line: "progress: 42" moves the bar ("progress: none": the setup goes on in a QEMU
    // machine, and nobody knows how far it is), a "setup: ..." line names the step in it, and all but the first go into the log.
    struct Shown final : Progress
    {
        std::function<void(const std::string &)> append; GtkWidget *preview, *progress; int *response;
        int percent = -1; std::string step, rest;
        void Show()
        {
            std::string label = step; if (percent >= 0) label += (label.empty() ? "" : " – ") + std::to_string(percent) + " %";
            gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(progress), !label.empty()); gtk_progress_bar_set_text(GTK_PROGRESS_BAR(progress), label.c_str());
            if (percent >= 0) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(progress), percent / 100.0);
        }
        void Output(const std::string &bytes) override
        {
            rest += bytes; std::string log;
            for (size_t end; (end = rest.find('\n')) != std::string::npos; rest.erase(0, end + 1))
            {
                const std::string line = rest.substr(0, end);
                if (!line.compare(0, 10, "progress: ")) { percent = isdigit((unsigned char)line[10]) ? atoi(line.c_str() + 10) : -1; printf("%s\n", line.c_str()); continue; }
                if (!line.compare(0, 7, "setup: ") && line.compare(0, 13, "setup: ERROR:")) { step = line.substr(7); if (!step.empty()) step[0] = char(toupper((unsigned char)step[0])); }
                log += line + "\n";
            }
            if (!log.empty()) append(log);
            Show();
        }
        void Done()
        {
            if (!rest.empty()) Output("\n");
            percent = -1; step.clear(); Show(); gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(progress), 0);
        }
        void Picture(const std::string &path) override
        {
            GdkPixbuf *frame = gdk_pixbuf_new_from_file_at_scale(path.c_str(), 560, 320, TRUE, nullptr);
            if (frame) { gtk_image_set_from_pixbuf(GTK_IMAGE(preview), frame); g_object_unref(frame); }
        }
        bool Stopped() override { if (percent < 0) gtk_progress_bar_pulse(GTK_PROGRESS_BAR(progress)); return *response; }
    } shown;
    shown.append = append; shown.preview = preview; shown.progress = progress; shown.response = &response;
    bool success = false;
    while (true)
    {
        while (!response) g_main_context_iteration(nullptr, TRUE);
        if (response != GTK_RESPONSE_OK) break;
        response = 0;
        const std::string from = gtk_entry_get_text(GTK_ENTRY(source)), to = gtk_entry_get_text(GTK_ENTRY(target));
        if (Installed(from))
        { chosen = from; success = true; break; }
        gtk_widget_set_sensitive(folder, FALSE); gtk_widget_set_sensitive(image, FALSE); gtk_widget_set_sensitive(source, FALSE);
        gtk_widget_set_sensitive(target, FALSE); gtk_dialog_set_response_sensitive(GTK_DIALOG(window), GTK_RESPONSE_OK, FALSE);
        std::string secret = gtk_entry_get_text(GTK_ENTRY(key)); gtk_entry_set_text(GTK_ENTRY(key), "");
        const int result = Install(from, to, secret, qemu, shown);
        shown.Done();
        gtk_image_clear(GTK_IMAGE(preview));
        if (result == Cancelled) break;
        if (result == 0 && Valid(to)) { chosen = to; success = true; break; }
        if (result == 3)
        {
            // The key: refused by Windows, or malformed. The setup without QEMU keeps what it
            // made before the key, and the next Start goes on there; the one with QEMU starts again.
            append("Windows Setup did not accept the product key. Check it and click Start again.\n");
            gtk_widget_grab_focus(key);
        }
        else
            append("Setup failed. See the message above for details.\n");
        gtk_widget_set_sensitive(folder, TRUE); gtk_widget_set_sensitive(image, TRUE); gtk_widget_set_sensitive(source, TRUE);
        gtk_widget_set_sensitive(target, TRUE); gtk_dialog_set_response_sensitive(GTK_DIALOG(window), GTK_RESPONSE_OK, TRUE);
        if (getenv("NEO98_LINUX_SETUP_SOURCE")) break;
    }
    pick_folder.Close(); pick_image.Close();
    gtk_widget_destroy(window); LinuxGtk::Pump();
    return success;
}
bool DosForm(std::string &chosen, bool qemu); // host_setup_dos_linux.h
inline bool FirstRun(int argc, char **argv)
{
    bool app_mode = getenv("NEO98_APP_MODE") && !strcmp(getenv("NEO98_APP_MODE"), "1"), force = false, explicit_root = false, session = false, qemu = false;
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) return true;
        if (!strcmp(argv[i], "--setup-linux")) force = app_mode = true;
        // The setup of before, in a QEMU machine; without the flag Windows' Setup engine runs in Neo98 itself (tools/direct_setup.py).
        if (!strcmp(argv[i], "--setup-qemu")) force = app_mode = qemu = true;
        if (!strcmp(argv[i], "--desktop-session")) session = true;
        if (!strcmp(argv[i], "--drive-c") || !strcmp(argv[i], "--system-tree") || !strcmp(argv[i], "--game-machine")) explicit_root = true;
    }
    if (!app_mode || (!force && (explicit_root || (getenv("NEO98_WIN98_ROOT") && Valid(getenv("NEO98_WIN98_ROOT")))))) return true;
    const std::string config = HostSettings::Directory() + "/machine-path";
    if (!force)
    {
        std::ifstream file(config); std::string root; std::getline(file, root);
        if (Valid(root)) { setenv("NEO98_WIN98_ROOT", root.c_str(), 1); return true; }
    }
    if (getenv("DISPLAY") && (!getenv("SDL_VIDEODRIVER") || !strcmp(getenv("SDL_VIDEODRIVER"), "x11")))
    { setenv("GDK_BACKEND", "x11", 1); gdk_set_allowed_backends("x11"); }
    // GTK reads this once, so before Init. A value of the user's stays.
    if (!getenv("GTK_USE_PORTAL") && HasFileChooserPortal()) setenv("GTK_USE_PORTAL", "1", 1);
    if (!LinuxGtk::Init()) { fprintf(stderr, "Setup requires a graphical desktop.\n"); return false; }
    std::string chosen;
    const bool success = session ? DosForm(chosen, qemu) : Form(chosen, qemu);
    LinuxGtk::Pump();
    if (!success && session) exit(0); // F3: the session ends, anything else would open it again
    if (!success) return false;
    chosen = std::filesystem::canonical(chosen).string();
    if (!HostSettings::MakeDirectories(HostSettings::Directory())) return false;
    const std::string temporary = config + "." + std::to_string(getpid());
    { std::ofstream file(temporary); file << chosen << '\n'; file.close(); if (!file) return false; }
    if (rename(temporary.c_str(), config.c_str())) { unlink(temporary.c_str()); return false; }
    setenv("NEO98_WIN98_ROOT", chosen.c_str(), 1); return true;
}
}
#include "host_setup_dos_linux.h"
