// SPDX-License-Identifier: GPL-2.0-or-later
// GTK 3 fills the window of a dragged picture with the colour of windows when no
// compositor runs. This leaves it see-through; tools/host_drag_picture_linux.h
// then cuts it out.
#include <gtk/gtk.h>

static gboolean shown(GSignalInvocationHint *hint, guint count, const GValue *values, gpointer data)
{
    GtkWidget *window = g_value_get_object(values);
    (void)hint; (void)count; (void)data;
    if (GTK_IS_WINDOW(window) && gtk_window_get_type_hint(GTK_WINDOW(window)) == GDK_WINDOW_TYPE_HINT_DND)
        gtk_widget_set_app_paintable(window, TRUE);
    return TRUE;
}
G_MODULE_EXPORT void gtk_module_init(gint *count, gchar ***words)
{
    gpointer kind = g_type_class_ref(GTK_TYPE_WIDGET); // which has the signal
    (void)count; (void)words;
    g_signal_add_emission_hook(g_signal_lookup("show", GTK_TYPE_WIDGET), 0, shown, NULL, NULL);
    g_type_class_unref(kind);
}
G_MODULE_EXPORT const gchar *g_module_check_init(GModule *module)
{
    g_module_make_resident(module);
    return NULL;
}
