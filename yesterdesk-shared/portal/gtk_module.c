// SPDX-License-Identifier: GPL-2.0-or-later
// A module of GTK 3 and 2 (environment.sh names it, gtk_module.sh builds it): a program that
// makes a GtkFileChooserDialog itself, which never asks the portal of its desktop, gets the
// file dialogs of Windows too.
//
// In place of the dialog, when it is to appear, the program behind dialogs.h is asked. The
// GtkFileChooserDialog stays as it is, only without a window: what was chosen is what the
// program reads from it, and then the button of the dialog is pressed, so gtk_dialog_run and
// every signal go their usual way. What the program added to it goes along as controls of
// Windows' dialog (see carry). GTK's own dialog appears after all when one of them cannot,
// and when nothing answers.
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <string.h>

// The first methods of GtkFileChooserIface and GtkFileChooserEmbedIface. They are private,
// but GTK 3.24 and 2.24 are the last of their kind (gtk_module_init looks for no other).
struct chooser
{
    GTypeInterface base;
    gboolean (*set_current_folder)(GtkFileChooser *, GFile *, GError **);
    GFile *(*get_current_folder)(GtkFileChooser *);
    void (*set_current_name)(GtkFileChooser *, const gchar *);
#if GTK_MAJOR_VERSION > 2
    gchar *(*get_current_name)(GtkFileChooser *);
#endif
    gboolean (*select_file)(GtkFileChooser *, GFile *, GError **);
    void (*unselect_file)(GtkFileChooser *, GFile *);
    void (*select_all)(GtkFileChooser *), (*unselect_all)(GtkFileChooser *);
    GSList *(*get_files)(GtkFileChooser *);
};
struct embed
{
    GTypeInterface base;
    void (*get_default_size)(gpointer, gint *, gint *);
    gboolean (*should_respond)(gpointer);
};
static struct chooser gtk;                // GTK's own
static gboolean (*gtk_should_respond)(gpointer);
static void (*gtk_map)(GtkWidget *), (*gtk_unmap)(GtkWidget *), (*gtk_hide)(GtkWidget *);
static GtkWidget *answering;              // whose button is being pressed

// What the program set, which GTK's dialog itself knows only after a while, and what was chosen.
struct state
{
    GFile *folder, *file;
    gchar *name;
    GSList *files;
    guint asked;                          // counts the questions
    gboolean own;                         // GTK's dialog is the one that is shown
};
static void forget(struct state *s)
{
    g_clear_object(&s->folder);
    g_clear_object(&s->file);
    g_clear_pointer(&s->name, g_free);
    g_slist_free_full(s->files, g_object_unref);
    s->files = NULL;
}
static void state_free(gpointer s) { forget(s); g_free(s); }
static struct state *state_of(gpointer dialog)
{
    struct state *s = g_object_get_data(dialog, "yesterdesk-dialog");
    if (!s) g_object_set_data_full(dialog, "yesterdesk-dialog", s = g_new0(struct state, 1), state_free);
    return s;
}
static void chosen_no_more(struct state *s) { g_slist_free_full(s->files, g_object_unref); s->files = NULL; }

static gboolean set_current_folder(GtkFileChooser *dialog, GFile *folder, GError **error)
{
    struct state *s = state_of(dialog);
    chosen_no_more(s);
    g_set_object(&s->folder, folder);
    g_clear_object(&s->file);
    return gtk.set_current_folder(dialog, folder, error);
}
static GFile *get_current_folder(GtkFileChooser *dialog)
{
    struct state *s = state_of(dialog);
    return s->folder && !s->own ? g_object_ref(s->folder) : gtk.get_current_folder(dialog);
}
static void set_current_name(GtkFileChooser *dialog, const gchar *name)
{
    struct state *s = state_of(dialog);
    chosen_no_more(s);
    g_free(s->name);
    s->name = g_strdup(name);
    gtk.set_current_name(dialog, name);
}
#if GTK_MAJOR_VERSION > 2
static gchar *get_current_name(GtkFileChooser *dialog)
{
    struct state *s = state_of(dialog);
    return s->name && !s->own ? g_strdup(s->name) : gtk.get_current_name(dialog);
}
#endif
static gboolean select_file(GtkFileChooser *dialog, GFile *file, GError **error)
{
    struct state *s = state_of(dialog);
    GFile *folder = g_file_get_parent(file);
    chosen_no_more(s);
    g_set_object(&s->file, file);
    if (folder) g_set_object(&s->folder, folder);
    g_clear_object(&folder);
    g_clear_pointer(&s->name, g_free);
    if (gtk_file_chooser_get_action(dialog) == GTK_FILE_CHOOSER_ACTION_SAVE) s->name = g_file_get_basename(file);
    return gtk.select_file(dialog, file, error);
}
static GSList *get_files(GtkFileChooser *dialog)
{
    struct state *s = state_of(dialog);
    return s->files && !s->own ? g_slist_copy_deep(s->files, (GCopyFunc)(void *)g_object_ref, NULL) : gtk.get_files(dialog);
}
// Whether the button may close the dialog: GTK looks at the list in it.
static gboolean should_respond(gpointer widget)
{
    if (!answering || gtk_widget_get_toplevel(widget) != answering) return gtk_should_respond(widget);
    answering = NULL;
    return TRUE;
}

// A control that the program added: a check box, or a list with what it says.
struct control
{
    GtkWidget *widget;
    gchar *label, **rows;
    gint column, active;
};
struct question
{
    GtkWidget *dialog;
    GPtrArray *controls, *filters;
    gint accept, cancel;
    guint number;
};
static void control_free(gpointer data)
{
    struct control *c = data;
    g_object_unref(c->widget);
    g_free(c->label);
    g_strfreev(c->rows);
    g_free(c);
}
static void question_free(struct question *q)
{
    g_ptr_array_unref(q->controls);
    g_ptr_array_unref(q->filters);
    g_object_unref(q->dialog);
    g_free(q);
}
// "_Name" without the underline of its key.
static gchar *plain(const gchar *text, gboolean underlined)
{
    GString *out = g_string_new(NULL);
    for (; text && *text; ++text)
        if (!underlined || *text != '_' || *++text) g_string_append_c(out, *text);
        else break;
    return g_string_free(out, FALSE);
}
// The column with the text of a list, -1 when it is something else.
static gint text_column(GtkComboBox *combo)
{
    GtkTreeModel *model = gtk_combo_box_get_model(combo);
    GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(combo));
    gint column = -1;
    for (GList *at = cells; at; at = at->next)
        if (GTK_IS_CELL_RENDERER_TEXT(at->data))
        {
#if GTK_MAJOR_VERSION > 2
            column = column < 0 ? gtk_cell_area_attribute_get_column(gtk_cell_layout_get_area(GTK_CELL_LAYOUT(combo)), at->data, "text") : -1;
            if (column < 0) break;
#else
            column = at == cells && !at->next ? 0 : -1;
#endif
        }
    g_list_free(cells);
    if (!model || column < 0 || column >= gtk_tree_model_get_n_columns(model) || gtk_tree_model_get_column_type(model, column) != G_TYPE_STRING) return -1;
    return column;
}
static gchar *row_text(GtkTreeModel *model, GtkTreeIter *row, gint column)
{
    gchar *text = NULL;
    gtk_tree_model_get(model, row, column, &text, -1);
    return text;
}
// Adds what is in `widget` to the controls; `label` is the text before the next of them.
// FALSE: Windows' dialog cannot have it.
static gboolean carry(GtkWidget *widget, GPtrArray *controls, gchar **label)
{
    if (!gtk_widget_get_visible(widget)) return TRUE;
    if (GTK_IS_LABEL(widget))
    {
        if (*label) return FALSE;
        *label = g_strdup(gtk_label_get_text(GTK_LABEL(widget)));
        return TRUE;
    }
    if (GTK_IS_COMBO_BOX(widget) || (GTK_IS_CHECK_BUTTON(widget) && !GTK_IS_RADIO_BUTTON(widget)))
    {
        struct control *c;
        if (!gtk_widget_is_sensitive(widget) || controls->len == 8) return FALSE;
        g_ptr_array_add(controls, c = g_new0(struct control, 1));
        c->widget = g_object_ref(widget);
        if (GTK_IS_CHECK_BUTTON(widget))
        {
            const gchar *text = gtk_button_get_label(GTK_BUTTON(widget));
            c->label = plain(text, gtk_button_get_use_underline(GTK_BUTTON(widget)));
            c->active = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget));
            return text && !*label && !gtk_toggle_button_get_inconsistent(GTK_TOGGLE_BUTTON(widget));
        }
        GtkTreeModel *model = gtk_combo_box_get_model(GTK_COMBO_BOX(widget));
        GPtrArray *rows = g_ptr_array_new();
        GtkTreeIter row, active;
        gboolean flat = TRUE;
        c->label = *label ? *label : g_strdup("");
        *label = NULL;
        c->active = -1;
        c->column = text_column(GTK_COMBO_BOX(widget));
        gtk_combo_box_get_active_iter(GTK_COMBO_BOX(widget), &active);
        GtkTreePath *on = gtk_combo_box_get_active(GTK_COMBO_BOX(widget)) < 0 ? NULL : gtk_tree_model_get_path(model, &active);
        for (gboolean more = c->column >= 0 && gtk_tree_model_get_iter_first(model, &row); more; more = gtk_tree_model_iter_next(model, &row))
        {
            GtkTreePath *path = gtk_tree_model_get_path(model, &row);
            gchar *text = row_text(model, &row, c->column);
            flat &= !gtk_tree_model_iter_has_child(model, &row);
            if (on && !gtk_tree_path_compare(path, on)) c->active = (gint)rows->len;
            gtk_tree_path_free(path);
            if (text && *text) g_ptr_array_add(rows, text); // else a line between them
            else g_free(text);
        }
        if (on) gtk_tree_path_free(on);
        g_ptr_array_add(rows, NULL);
        c->rows = (gchar **)g_ptr_array_free(rows, FALSE);
        return flat && c->column >= 0 && *c->rows && !gtk_combo_box_get_has_entry(GTK_COMBO_BOX(widget));
    }
    // A box of GTK, or of the program's own kind.
    GType kind = G_OBJECT_TYPE(widget);
    while (strncmp(g_type_name(kind), "Gtk", 3)) kind = g_type_parent(kind);
    static const gchar *const boxes[] = {"GtkBox", "GtkHBox", "GtkVBox", "GtkGrid", "GtkTable", "GtkAlignment"};
    guint i = 0;
    while (i < G_N_ELEMENTS(boxes) && strcmp(boxes[i], g_type_name(kind))) ++i;
    if (i == G_N_ELEMENTS(boxes)) return FALSE;
    GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
    gboolean all = TRUE;
    // A table has the last one first.
    const gboolean backwards = !strcmp(boxes[i], "GtkGrid") || !strcmp(boxes[i], "GtkTable");
    for (GList *at = backwards ? g_list_last(children) : children; at && all; at = backwards ? at->prev : at->next) all = carry(at->data, controls, label);
    g_list_free(children);
    return all;
}
// The one button that accepts, and the one that cancels if there is one. FALSE with others.
static gboolean buttons(GtkWidget *dialog, GtkWidget *box, struct question *q)
{
    GList *children = box ? gtk_container_get_children(GTK_CONTAINER(box)) : NULL;
    gboolean all = TRUE;
    for (GList *at = children; at && all; at = at->next)
    {
        if (!gtk_widget_get_visible(at->data)) continue;
        const gint id = gtk_dialog_get_response_for_widget(GTK_DIALOG(dialog), at->data);
        if (id == GTK_RESPONSE_ACCEPT || id == GTK_RESPONSE_OK || id == GTK_RESPONSE_YES || id == GTK_RESPONSE_APPLY)
        {
            all = q->accept == GTK_RESPONSE_NONE;
            q->accept = id;
        }
        else if (id == GTK_RESPONSE_CANCEL || id == GTK_RESPONSE_CLOSE || id == GTK_RESPONSE_REJECT || id == GTK_RESPONSE_NO || id == GTK_RESPONSE_DELETE_EVENT)
        {
            all = q->cancel == GTK_RESPONSE_NONE;
            q->cancel = id;
        }
        else all = FALSE;
    }
    g_list_free(children);
    return all;
}
static gboolean carried(GtkWidget *dialog, struct question *q)
{
    GtkWidget *extra = gtk_file_chooser_get_extra_widget(GTK_FILE_CHOOSER(dialog)), *area = gtk_dialog_get_action_area(GTK_DIALOG(dialog));
    GList *children = gtk_container_get_children(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dialog))));
    gchar *label = NULL;
    gboolean all = !gtk_file_chooser_get_preview_widget(GTK_FILE_CHOOSER(dialog)) && buttons(dialog, area, q);
#if GTK_MAJOR_VERSION > 2
    all = all && buttons(dialog, gtk_dialog_get_header_bar(GTK_DIALOG(dialog)), q);
#endif
    for (GList *at = children; at && all; at = at->next)
        all = !gtk_widget_get_visible(at->data) || GTK_IS_FILE_CHOOSER(at->data) || at->data == area || gtk_widget_is_ancestor(area, at->data);
    g_list_free(children);
    all = all && q->accept != GTK_RESPONSE_NONE && (!extra || carry(extra, q->controls, &label)) && !label;
    g_free(label);
    return all;
}

static GVariant *filter_variant(GtkFileFilter *filter)
{
#if GTK_MAJOR_VERSION > 2
    return g_variant_ref_sink(gtk_file_filter_to_gvariant(filter));
#else
    // GTK 2 tells nobody what is in one: these are its GtkFileFilter and FilterRule.
    struct rule { gint type, needed; gpointer what; };
    const struct { GtkObject parent; gchar *name; GSList *rules; } *in = (gpointer)filter;
    GVariantBuilder rules;
    g_variant_builder_init(&rules, G_VARIANT_TYPE("a(us)"));
    for (GSList *at = in->rules; at; at = at->next)
    {
        const struct rule *rule = at->data;
        if (rule->type < 2) g_variant_builder_add(&rules, "(us)", rule->type, rule->what);
        for (GSList *format = rule->type == 2 ? rule->what : NULL; format; format = format->next)
        {
            gchar **types = gdk_pixbuf_format_get_mime_types(format->data);
            for (gchar **type = types; *type; ++type) g_variant_builder_add(&rules, "(us)", 1, *type);
            g_strfreev(types);
        }
    }
    return g_variant_ref_sink(g_variant_new("(sa(us))", in->name ? in->name : "", &rules));
#endif
}
static void put_path(GVariantBuilder *options, const gchar *key, GFile *file)
{
    gchar *path = file ? g_file_get_path(file) : NULL;
    if (path) g_variant_builder_add(options, "{sv}", key, g_variant_new_bytestring(path));
    g_free(path);
}
static void answered(GObject *bus, GAsyncResult *result, gpointer data);

static gboolean ask(GtkWidget *dialog)
{
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
    struct state *s = state_of(dialog);
    const GtkFileChooserAction action = gtk_file_chooser_get_action(chooser);
    const gboolean save = action == GTK_FILE_CHOOSER_ACTION_SAVE, folders = action == GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
                   several = gtk_file_chooser_get_select_multiple(chooser);
    GtkWindow *parent = gtk_window_get_transient_for(GTK_WINDOW(dialog));
    GDBusConnection *bus;
#ifdef GDK_IS_X11_DISPLAY
    if (!GDK_IS_X11_DISPLAY(gtk_widget_get_display(dialog))) return FALSE;
#endif
    // Browse for Folder makes none and gives one.
    if (action == GTK_FILE_CHOOSER_ACTION_CREATE_FOLDER || (folders && several)) return FALSE;
    struct question *q = g_new0(struct question, 1);
    q->dialog = g_object_ref(dialog);
    q->controls = g_ptr_array_new_with_free_func(control_free);
    q->filters = g_ptr_array_new_with_free_func(g_object_unref);
    q->accept = q->cancel = GTK_RESPONSE_NONE;
    if (!carried(dialog, q) || (folders && q->controls->len) || !(bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL)))
    {
        question_free(q);
        return FALSE;
    }

    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&options, "{sv}", "multiple", g_variant_new_boolean(several));
    g_variant_builder_add(&options, "{sv}", "directory", g_variant_new_boolean(folders));
    GtkFileFilter *current = gtk_file_chooser_get_filter(chooser);
    GSList *filters = gtk_file_chooser_list_filters(chooser);
    if (!filters && current) filters = g_slist_prepend(NULL, current);
    if (filters)
    {
        GVariantBuilder all;
        g_variant_builder_init(&all, G_VARIANT_TYPE("a(sa(us))"));
        for (GSList *at = filters; at; at = at->next)
        {
            GVariant *one = filter_variant(at->data);
            g_ptr_array_add(q->filters, g_object_ref(at->data));
            g_variant_builder_add_value(&all, one);
            if (at->data == current) g_variant_builder_add(&options, "{sv}", "current_filter", one);
            g_variant_unref(one);
        }
        g_variant_builder_add(&options, "{sv}", "filters", g_variant_builder_end(&all));
        g_slist_free(filters);
    }
    if (q->controls->len)
    {
        GVariantBuilder all;
        g_variant_builder_init(&all, G_VARIANT_TYPE("a(ssa(ss)s)"));
        for (guint i = 0; i < q->controls->len; ++i)
        {
            const struct control *c = q->controls->pdata[i];
            gchar id[16], active[16];
            GVariantBuilder rows;
            g_variant_builder_init(&rows, G_VARIANT_TYPE("a(ss)"));
            for (guint n = 0; c->rows && c->rows[n]; ++n)
            {
                g_snprintf(id, sizeof id, "%u", n);
                g_variant_builder_add(&rows, "(ss)", id, c->rows[n]);
            }
            g_snprintf(id, sizeof id, "%u", i);
            g_snprintf(active, sizeof active, "%d", c->active);
            g_variant_builder_add(&all, "(ssa(ss)s)", id, c->label, &rows, c->rows ? active : c->active ? "true" : "false");
        }
        g_variant_builder_add(&options, "{sv}", "choices", g_variant_builder_end(&all));
    }
    // A folder is the one to start in, in Browse for Folder.
    GFile *folder = folders && s->file ? g_object_ref(s->file) : get_current_folder(chooser);
    put_path(&options, "current_folder", folder);
    g_clear_object(&folder);
    if (save && s->name) g_variant_builder_add(&options, "{sv}", "current_name", g_variant_new_string(s->name));
    else if (!save && !folders) put_path(&options, "current_file", s->file);

    GdkWindow *window = parent ? gtk_widget_get_window(GTK_WIDGET(parent)) : NULL;
    gchar *owner = window ? g_strdup_printf("x11:%lx", (gulong)GDK_WINDOW_XID(window)) : g_strdup("");
    const gchar *title = gtk_window_get_title(GTK_WINDOW(dialog));
    chosen_no_more(s);
    q->number = ++s->asked;
    g_dbus_connection_call(bus, "org.freedesktop.impl.portal.desktop.yesterdesk", "/org/freedesktop/portal/desktop", "org.freedesktop.impl.portal.FileChooser",
                           save ? "SaveFile" : "OpenFile", g_variant_new("(osssa{sv})", "/", "", owner, title ? title : "", &options),
                           G_VARIANT_TYPE("(ua{sv})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, G_MAXINT, NULL, answered, q);
    g_free(owner);
    g_object_unref(bus);
    return TRUE;
}
// gtk_widget_show_now waits for the window, which does not come.
static gboolean no_window(gpointer dialog)
{
    if (gtk_widget_get_visible(dialog) && !gtk_widget_get_mapped(dialog) && gtk_widget_get_realized(dialog))
    {
        GdkEvent *event = gdk_event_new(GDK_MAP);
        event->any.window = g_object_ref(gtk_widget_get_window(dialog));
        gtk_widget_event(dialog, event);
        gdk_event_free(event);
    }
    g_object_unref(dialog);
    return FALSE;
}
static void own(GtkWidget *dialog)
{
    struct state *s = state_of(dialog);
    s->own = TRUE;
    forget(s);
    gtk_map(dialog);
}
static void map(GtkWidget *dialog)
{
    struct state *s = state_of(dialog);
    s->own = FALSE;
    if (!ask(dialog)) own(dialog);
    else gdk_threads_add_idle(no_window, g_object_ref(dialog));
}
// gtk_dialog_run ends with "unmap" when the program hides or destroys the dialog, and only then.
static void hide(GtkWidget *dialog)
{
    const gboolean shown = gtk_widget_get_mapped(dialog);
    gtk_hide(dialog);
    if (!shown) g_signal_emit_by_name(dialog, "unmap");
}
// The program's windows pass their keys on to it while it holds the grab.
static gboolean (*gtk_key_press)(GtkWidget *, GdkEventKey *), (*gtk_key_release)(GtkWidget *, GdkEventKey *);
static gboolean key_press(GtkWidget *dialog, GdkEventKey *event) { return !gtk_widget_get_mapped(dialog) || gtk_key_press(dialog, event); }
static gboolean key_release(GtkWidget *dialog, GdkEventKey *event) { return !gtk_widget_get_mapped(dialog) || gtk_key_release(dialog, event); }
static void unmap(GtkWidget *dialog)
{
    if (gtk_widget_get_mapped(dialog)) gtk_unmap(dialog);
}

// Sets what was chosen in a control. FALSE when the program answers by changing it, as with
// a row "Other...": then it is to be asked again.
static gboolean set_control(struct control *c, const gchar *value)
{
    if (!c->rows)
    {
        const gboolean on = !strcmp(value, "true");
        if (on != c->active) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c->widget), on);
        return on == c->active || gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c->widget)) == on;
    }
    const gint64 row = g_ascii_strtoll(value, NULL, 10);
    if (row == c->active || row < 0 || row >= g_strv_length(c->rows)) return TRUE;
    // By its text, as the program may have added a row meanwhile.
    GtkComboBox *combo = GTK_COMBO_BOX(c->widget);
    GtkTreeModel *model = gtk_combo_box_get_model(combo);
    GtkTreeIter at;
    gboolean found = FALSE;
    for (gboolean more = model && gtk_tree_model_get_iter_first(model, &at); more && !found; more = !found && gtk_tree_model_iter_next(model, &at))
    {
        gchar *text = row_text(model, &at, c->column);
        found = !g_strcmp0(text, c->rows[row]);
        g_free(text);
        if (found) break;
    }
    if (!found) return FALSE;
    gtk_combo_box_set_active_iter(combo, &at);
    if (gtk_combo_box_get_model(combo) != model || !gtk_combo_box_get_active_iter(combo, &at)) return FALSE;
    gchar *text = row_text(model, &at, c->column);
    found = !g_strcmp0(text, c->rows[row]);
    g_free(text);
    return found;
}
static void press(GtkWidget *dialog, gint response)
{
    GtkWidget *button = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog), response);
    // Hidden first: a program that shows it again, or runs it again, asks again.
    gtk_widget_hide(dialog);
    if (GTK_IS_BUTTON(button)) gtk_button_clicked(GTK_BUTTON(button));
    else gtk_dialog_response(GTK_DIALOG(dialog), response);
}
static void chosen(struct question *q, GVariant *results)
{
    GtkFileChooser *chooser = GTK_FILE_CHOOSER(q->dialog);
    struct state *s = state_of(q->dialog);
    GVariant *filter = g_variant_lookup_value(results, "current_filter", G_VARIANT_TYPE("(sa(us))"));
    const gchar **uris = NULL;
    for (guint i = 0; filter && i < q->filters->len; ++i)
    {
        GVariant *one = filter_variant(q->filters->pdata[i]);
        const gboolean same = g_variant_equal(one, filter);
        g_variant_unref(one);
        if (!same) continue;
        if (gtk_file_chooser_get_filter(chooser) != q->filters->pdata[i]) gtk_file_chooser_set_filter(chooser, q->filters->pdata[i]);
        break;
    }
    if (filter) g_variant_unref(filter);

    forget(s);
    g_variant_lookup(results, "uris", "^a&s", &uris);
    for (guint i = 0; uris && uris[i]; ++i) s->files = g_slist_append(s->files, g_file_new_for_uri(uris[i]));
    g_free(uris);
    const GtkFileChooserAction action = gtk_file_chooser_get_action(chooser);
    if (s->files)
    {
        s->folder = action == GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER ? g_object_ref(s->files->data) : g_file_get_parent(s->files->data);
        if (action == GTK_FILE_CHOOSER_ACTION_SAVE) s->name = g_file_get_basename(s->files->data);
    }
    // Before the controls: a program may set one that the user left alone for this file.
    g_signal_emit_by_name(chooser, "selection-changed");

    gboolean again = FALSE;
    GVariant *choices = g_variant_lookup_value(results, "choices", G_VARIANT_TYPE("a(ss)"));
    for (gsize i = 0; choices && gtk_widget_get_visible(q->dialog) && i < g_variant_n_children(choices); ++i)
    {
        const gchar *id, *value;
        g_variant_get_child(choices, i, "(&s&s)", &id, &value);
        const guint64 n = g_ascii_strtoull(id, NULL, 10);
        if (n < q->controls->len && !set_control(q->controls->pdata[n], value)) again = TRUE;
    }
    if (choices) g_variant_unref(choices);
    if (!gtk_widget_get_visible(q->dialog) || s->asked != q->number) return; // the program took it away
    if (again)
    {
        if (action == GTK_FILE_CHOOSER_ACTION_OPEN && s->files) s->file = g_object_ref(s->files->data);
        return map(q->dialog);
    }
    answering = q->dialog;
    press(q->dialog, q->accept);
    answering = NULL;
}
static void answered(GObject *bus, GAsyncResult *result, gpointer data)
{
    struct question *q = data;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), result, NULL), *results = NULL;
    guint code = 2;
    if (reply) g_variant_get(reply, "(u@a{sv})", &code, &results);
    gdk_threads_enter();
    // Hidden, destroyed or shown anew since: nobody waits for this.
    if (gtk_widget_get_visible(q->dialog) && state_of(q->dialog)->asked == q->number)
    {
        if (!code) chosen(q, results);
        else if (code > 1) own(q->dialog); // nobody could show it
        else if (q->cancel != GTK_RESPONSE_NONE) press(q->dialog, q->cancel);
        else
        {
            // As the X of its title bar.
            GdkEvent *event = gdk_event_new(GDK_DELETE);
            event->any.window = g_object_ref(gtk_widget_get_window(q->dialog));
            event->any.send_event = TRUE;
            gtk_widget_hide(q->dialog);
            gtk_main_do_event(event);
            gdk_event_free(event);
        }
    }
    question_free(q);
    gdk_threads_leave();
    if (results) g_variant_unref(results);
    if (reply) g_variant_unref(reply);
}

#if defined DRAGGED_PICTURES && GTK_MAJOR_VERSION > 2
// GTK 3 fills the window of a dragged picture with the colour of windows when no
// compositor runs. This leaves it see-through; yesterdesk-9x/tools/host_drag_picture_linux.h
// then cuts it out.
static gboolean shown(GSignalInvocationHint *hint, guint count, const GValue *values, gpointer data)
{
    GtkWidget *window = g_value_get_object(values);
    (void)hint; (void)count; (void)data;
    if (GTK_IS_WINDOW(window) && gtk_window_get_type_hint(GTK_WINDOW(window)) == GDK_WINDOW_TYPE_HINT_DND)
        gtk_widget_set_app_paintable(window, TRUE);
    return TRUE;
}
#endif
G_MODULE_EXPORT void gtk_module_init(gint *count, gchar ***words)
{
    (void)count; (void)words;
    if (gtk_check_version(GTK_MAJOR_VERSION, 24, 0)) return;
    // They stay, so that the classes do.
    GtkWidgetClass *dialog = g_type_class_ref(GTK_TYPE_FILE_CHOOSER_DIALOG);
    struct chooser *chooser = g_type_interface_peek(dialog, GTK_TYPE_FILE_CHOOSER);
    gpointer widget = g_type_class_ref(GTK_TYPE_FILE_CHOOSER_WIDGET); // which makes the type that is asked for
    struct embed *embed = g_type_interface_peek(widget, g_type_from_name("GtkFileChooserEmbed"));
    if (!chooser || !embed) return;
    gtk = *chooser;
    chooser->set_current_folder = set_current_folder;
    chooser->get_current_folder = get_current_folder;
    chooser->set_current_name = set_current_name;
#if GTK_MAJOR_VERSION > 2
    chooser->get_current_name = get_current_name;
#endif
    chooser->select_file = select_file;
    chooser->get_files = get_files;
    gtk_should_respond = embed->should_respond;
    embed->should_respond = should_respond;
    gtk_map = dialog->map;
    gtk_unmap = dialog->unmap;
    gtk_hide = dialog->hide;
    gtk_key_press = dialog->key_press_event;
    gtk_key_release = dialog->key_release_event;
    dialog->key_press_event = key_press;
    dialog->key_release_event = key_release;
    dialog->map = map;
    dialog->unmap = unmap;
    dialog->hide = hide;
#if defined DRAGGED_PICTURES && GTK_MAJOR_VERSION > 2
    g_signal_add_emission_hook(g_signal_lookup("show", GTK_TYPE_WIDGET), 0, shown, NULL, NULL);
#endif
}
G_MODULE_EXPORT const gchar *g_module_check_init(GModule *module)
{
    g_module_make_resident(module);
    return NULL;
}
