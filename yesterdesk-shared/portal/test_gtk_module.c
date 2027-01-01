// SPDX-License-Identifier: GPL-2.0-or-later
// A program of GTK 3 or 2 that makes its file dialogs itself, and in Windows' place the one
// that answers them (test_gtk_module.py).
#include <gtk/gtk.h>
#include <string.h>

static struct { guint code; const gchar *uris, *filter, *choices; guint wait; } next; // the answer, as texts of GVariant
static GVariant *asked;     // the options of the last question
static gchar *method, *owner;
static guint questions;

static gboolean answer(gpointer call)
{
    GVariantBuilder results;
    g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&results, "{sv}", "uris", g_variant_new_parsed(next.uris ? next.uris : "@as []"));
    if (next.filter) g_variant_builder_add(&results, "{sv}", "current_filter", g_variant_new_parsed(next.filter));
    if (next.choices) g_variant_builder_add(&results, "{sv}", "choices", g_variant_new_parsed(next.choices));
    g_dbus_method_invocation_return_value(call, g_variant_new("(ua{sv})", next.code, &results));
    return FALSE;
}
static void called(GDBusConnection *bus, const gchar *sender, const gchar *path, const gchar *interface, const gchar *name, GVariant *arguments,
                   GDBusMethodInvocation *call, gpointer data)
{
    (void)bus; (void)sender; (void)path; (void)interface; (void)data;
    g_clear_pointer(&asked, g_variant_unref);
    g_free(method); g_free(owner);
    method = g_strdup(name);
    g_variant_get(arguments, "(osssa{sv})", NULL, NULL, &owner, NULL, NULL);
    asked = g_variant_get_child_value(arguments, 4);
    ++questions;
    // The second answer to a program that made the first useless.
    if (next.wait) g_timeout_add(next.wait, answer, call);
    else answer(call);
    if (next.choices && strstr(next.choices, "'2'")) next.choices = "[('0', '1')]";
}
static gchar *option(const gchar *key)
{
    GVariant *value = g_variant_lookup_value(asked, key, NULL);
    gchar *text = !value ? g_strdup("") : g_variant_is_of_type(value, G_VARIANT_TYPE_BYTESTRING) ? g_strdup(g_variant_get_bytestring(value)) : g_variant_print(value, FALSE);
    if (value) g_variant_unref(value);
    return text;
}
#define SAME(text, wanted) do { gchar *is = (text); g_assert_cmpstr(is, ==, wanted); g_free(is); } while (0)

static GtkWidget *window;
static GtkWidget *dialog_of(GtkFileChooserAction action, gboolean cancel)
{
    GtkWidget *dialog = gtk_file_chooser_dialog_new("Ação", GTK_WINDOW(window), action, "_Go", GTK_RESPONSE_ACCEPT, NULL, NULL);
    if (cancel) gtk_dialog_add_button(GTK_DIALOG(dialog), "_Cancel", GTK_RESPONSE_CANCEL);
    return dialog;
}
static void filter(GtkWidget *dialog, const gchar *name, const gchar *pattern)
{
    GtkFileFilter *one = gtk_file_filter_new();
    gtk_file_filter_set_name(one, name);
    gtk_file_filter_add_pattern(one, pattern);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), one);
}
static gboolean destroy(gpointer dialog) { gtk_widget_destroy(dialog); return FALSE; }
static gboolean quit(gpointer data) { (void)data; gtk_main_quit(); return FALSE; }
static void pass(guint time) { g_timeout_add(time, quit, NULL); gtk_main(); }
static gboolean own_shown;
static gboolean close_own(gpointer dialog)
{
    own_shown = gtk_widget_get_mapped(dialog);
    gtk_dialog_response(dialog, GTK_RESPONSE_CANCEL);
    return FALSE;
}
// Runs a dialog that is to be GTK's own.
static void is_own(GtkWidget *dialog)
{
    g_timeout_add(700, close_own, dialog);
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_CANCEL);
    g_assert_true(own_shown);
    gtk_widget_destroy(dialog);
}
static void other(GtkComboBox *combo, gpointer data)
{
    (void)data;
    if (gtk_combo_box_get_active(combo) == 2) gtk_combo_box_set_active(combo, 0); // "Other..." asked for one
}
static gchar *taken;
static void response(GtkDialog *dialog, gint id, gpointer data)
{
    (void)data;
    if (id == GTK_RESPONSE_ACCEPT) taken = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
    gtk_widget_destroy(GTK_WIDGET(dialog));
}

int main(int count, char **words)
{
    gtk_init(&count, &words);
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    static const GDBusInterfaceVTable table = {called, NULL, NULL, {0}};
#define METHOD(name) "<method name='" name "'><arg type='o' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='in'/><arg type='s' direction='in'/>" \
                     "<arg type='a{sv}' direction='in'/><arg type='u' direction='out'/><arg type='a{sv}' direction='out'/></method>"
    GDBusNodeInfo *node = g_dbus_node_info_new_for_xml("<node><interface name='org.freedesktop.impl.portal.FileChooser'>" METHOD("OpenFile") METHOD("SaveFile") "</interface></node>", NULL);
    g_dbus_connection_register_object(bus, "/org/freedesktop/portal/desktop", node->interfaces[0], &table, NULL, NULL, NULL);
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_show_all(window);

    // Nobody answers: GTK's own, with what the program set.
    GtkWidget *dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_SAVE, TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "own.txt");
    is_own(dialog);
    g_assert_cmpuint(questions, ==, 0);
    g_bus_own_name_on_connection(bus, "org.freedesktop.impl.portal.desktop.yesterdesk", 0, NULL, NULL, NULL, NULL);
    pass(200);

    // Cancel, with a button for it and without one.
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, TRUE);
    next.code = 1;
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_CANCEL);
    g_assert_cmpstr(method, ==, "OpenFile");
    g_assert_true(g_str_has_prefix(owner, "x11:"));
    gtk_widget_destroy(dialog);
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, FALSE);
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_DELETE_EVENT);
    gtk_widget_destroy(dialog);

    // Several files, filters and a folder; then the same dialog again.
    next.code = 0;
    next.uris = "['file:///tmp/a%20b.txt', 'file:///tmp/c.txt']";
    next.filter = "('Text', [(uint32 0, '*.txt')])";
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, TRUE);
    filter(dialog, "All", "*");
    filter(dialog, "Text", "*.txt");
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(dialog), TRUE);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), "/usr");
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_ACCEPT);
    SAME(option("current_folder"), "/usr");
    SAME(option("multiple"), "true");
    SAME(option("filters"), "[('All', [(0, '*')]), ('Text', [(0, '*.txt')])]");
    GSList *files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(dialog));
    g_assert_cmpuint(g_slist_length(files), ==, 2);
    g_assert_cmpstr(files->data, ==, "/tmp/a b.txt");
    g_assert_cmpstr(files->next->data, ==, "/tmp/c.txt");
    g_slist_free_full(files, g_free);
    g_assert_cmpstr(gtk_file_filter_get_name(gtk_file_chooser_get_filter(GTK_FILE_CHOOSER(dialog))), ==, "Text");
    SAME(gtk_file_chooser_get_current_folder(GTK_FILE_CHOOSER(dialog)), "/tmp");
    next.uris = "['file:///etc/passwd']";
    next.filter = NULL;
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_ACCEPT);
    SAME(option("current_folder"), "/tmp");
    SAME(option("current_filter"), "('Text', [(0, '*.txt')])");
    SAME(gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog)), "/etc/passwd");
    gtk_widget_destroy(dialog);

    // Save under the name that a file has; then with a name and a folder.
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_SAVE, TRUE);
    gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(dialog), "/etc/passwd");
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_ACCEPT);
    g_assert_cmpstr(method, ==, "SaveFile");
    SAME(option("current_folder"), "/etc");
    SAME(option("current_name"), "'passwd'");
    SAME(gtk_file_chooser_get_uri(GTK_FILE_CHOOSER(dialog)), "file:///etc/passwd");
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), "/usr");
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "ação.txt");
    next.uris = "['file:///usr/other.txt']";
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_ACCEPT);
    SAME(option("current_folder"), "/usr");
    SAME(option("current_name"), "'ação.txt'");
    SAME(gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog)), "/usr/other.txt");
    gtk_widget_destroy(dialog);

    // A folder.
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, TRUE);
    next.uris = "['file:///usr/share']";
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_ACCEPT);
    SAME(option("directory"), "true");
    SAME(gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog)), "/usr/share");
    gtk_widget_destroy(dialog);

    // Shown without gtk_dialog_run, in the ways there are.
    for (int way = 0; way < 3; ++way)
    {
        dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, TRUE);
        g_signal_connect(dialog, "response", G_CALLBACK(response), NULL);
        next.wait = 100;
        if (way == 1) gtk_widget_show_now(dialog);
        else gtk_widget_show_all(dialog);
        if (way == 2) gtk_window_present(GTK_WINDOW(dialog));
        pass(300);
        g_assert_cmpstr(taken, ==, "/usr/share");
        g_clear_pointer(&taken, g_free);
    }

    // Destroyed while the dialog of Windows is there.
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, TRUE);
    next.wait = 300;
    g_timeout_add(100, destroy, dialog);
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_NONE);
    pass(400);
    next.wait = 0;

    // Controls of the program; its "Other..." changes the list, and the question comes again.
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_SAVE, TRUE);
#if GTK_MAJOR_VERSION > 2
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
#else
    GtkWidget *box = gtk_hbox_new(FALSE, 6);
#endif
    GtkWidget *combo = gtk_combo_box_text_new(), *check = gtk_check_button_new_with_mnemonic("_Keep");
    for (const gchar *const *row = (const gchar *const[]){"UTF-8", "Latin", "Other...", NULL}; *row; ++row) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), *row);
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
    g_signal_connect(combo, "changed", G_CALLBACK(other), NULL);
    gtk_container_add(GTK_CONTAINER(box), gtk_label_new_with_mnemonic("_Encoding:"));
    gtk_container_add(GTK_CONTAINER(box), combo);
    gtk_container_add(GTK_CONTAINER(box), check);
    gtk_widget_show_all(box);
    gtk_file_chooser_set_extra_widget(GTK_FILE_CHOOSER(dialog), box);
    next.choices = "[('0', '2'), ('1', 'true')]";
    questions = 0;
    g_assert_cmpint(gtk_dialog_run(GTK_DIALOG(dialog)), ==, GTK_RESPONSE_ACCEPT);
    g_assert_cmpuint(questions, ==, 2);
    SAME(option("choices"), "[('0', 'Encoding:', [('0', 'UTF-8'), ('1', 'Latin'), ('2', 'Other...')], '0'), ('1', 'Keep', [], 'true')]");
    g_assert_cmpint(gtk_combo_box_get_active(GTK_COMBO_BOX(combo)), ==, 1);
    g_assert_true(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check)));
    next.choices = NULL;

    // What Windows' dialog cannot have, and a backend that cannot show one.
    gtk_container_add(GTK_CONTAINER(box), gtk_entry_new());
    gtk_widget_show_all(box);
    is_own(dialog);
    dialog = dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, TRUE);
    gtk_dialog_add_button(GTK_DIALOG(dialog), "_Other", 7);
    is_own(dialog);
    g_assert_cmpuint(questions, ==, 2);
    next.code = 2;
    is_own(dialog_of(GTK_FILE_CHOOSER_ACTION_OPEN, TRUE));
    g_assert_cmpuint(questions, ==, 3);

    gtk_widget_destroy(window);
    return 0;
}
