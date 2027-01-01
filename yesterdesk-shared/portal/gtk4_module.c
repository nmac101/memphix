// SPDX-License-Identifier: GPL-2.0-or-later
// A module of GTK 4, which looks for input methods in GTK_PATH (environment.sh, gtk_module.sh)
// and so loads this. Menus of Windows have no arrow: without it GTK leaves no empty strip
// between a button and its menu. And each popup says what it is before it is shown: GTK
// gives menus and tips the same window type (see yesterdesk-nt/bridge-wm/tips.c).
#include <gio/gio.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <string.h>

// The program is linked with GTK. Declared here, its headers are not needed.
GType gtk_popover_get_type(void), gtk_widget_get_type(void);
gpointer gtk_native_get_surface(gpointer), gdk_surface_get_display(gpointer);
extern Display *gdk_x11_display_get_xdisplay(gpointer) __attribute__((weak));
extern Window gdk_x11_surface_get_xid(gpointer) __attribute__((weak));

static void (*gtk_constructed)(GObject *);

// Of every widget
static gboolean realized(GSignalInvocationHint *hint, guint count, const GValue *values, gpointer data)
{
    (void)hint; (void)count; (void)data;
    gpointer widget = g_value_get_object(values);
    const char *type = g_type_is_a(G_OBJECT_TYPE(widget), gtk_popover_get_type()) ? "_NET_WM_WINDOW_TYPE_POPUP_MENU"
        : !strcmp(G_OBJECT_TYPE_NAME(widget), "GtkTooltipWindow") ? "_NET_WM_WINDOW_TYPE_TOOLTIP" : NULL;
    gpointer surface = type ? gtk_native_get_surface(widget) : NULL, display = surface ? gdk_surface_get_display(surface) : NULL;
    if (!display || strcmp(G_OBJECT_TYPE_NAME(display), "GdkX11Display") || !gdk_x11_display_get_xdisplay || !gdk_x11_surface_get_xid) return TRUE;
    Display *x = gdk_x11_display_get_xdisplay(display);
    Atom kind = XInternAtom(x, type, False);
    XChangeProperty(x, gdk_x11_surface_get_xid(surface), XInternAtom(x, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32, PropModeReplace, (unsigned char *)&kind, 1);
    return TRUE;
}

static void constructed(GObject *popover)
{
    gtk_constructed(popover);
    g_object_set(popover, "has-arrow", FALSE, NULL);
}

G_MODULE_EXPORT void g_io_module_load(GIOModule *module)
{
    (void)module;
    if (gtk_constructed) return;
    // Before any class is made from it. It stays, so that the change does.
    GObjectClass *popover = g_type_class_ref(gtk_popover_get_type());
    gtk_constructed = popover->constructed;
    popover->constructed = constructed;
    g_signal_add_emission_hook(g_signal_lookup("realize", gtk_widget_get_type()), 0, realized, NULL, NULL);
}
G_MODULE_EXPORT void g_io_module_unload(GIOModule *module) { (void)module; }
G_MODULE_EXPORT char **g_io_module_query(void) { return g_new0(char *, 1); }
G_MODULE_EXPORT const gchar *g_module_check_init(GModule *module)
{
    g_module_make_resident(module);
    return NULL;
}
