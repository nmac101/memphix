// SPDX-License-Identifier: GPL-2.0-or-later
// The menu bar of the host as the menu of a tray icon, where no bar is on the
// screen: the desktop session and the seamless view (docs/DESKTOP-SESSION.md).
// An org.kde.StatusNotifierItem with a com.canonical.dbusmenu: the tray of the
// session shows it as that of any Linux program, and so do other desktops.
#pragma once
#include "host_gtk_linux.h"
#include <gio/gio.h>
namespace LinuxTray
{
inline GDBusConnection *bus = nullptr;
inline bool shown = false;
inline constexpr const char *ItemPath = "/StatusNotifierItem", *ItemInterface = "org.kde.StatusNotifierItem", *MenuPath = "/MenuBar";
// Windows 98 with a penguin in it, in its 16 colours.
inline constexpr const char *Art[16] = {
    "LLLLLLLLLLLLLLLK",
    "LBBBBBBBBBBLLLDK",
    "LBBBBBBBBBBLKLDK",
    "LTTTTTKKKTTTTTDK",
    "LTTTTKKKKKTTTTDK",
    "LTTTTKWKWKTTTTDK",
    "LTTTTKYYYKTTTTDK",
    "LTTTKKWYWKKTTTDK",
    "LTTTKWWWWWKTTTDK",
    "LTTKKWWWWWKKTTDK",
    "LTTKKWWWWWKKTTDK",
    "LTTKKWWWWWKKTTDK",
    "LTTTYYKWKYYTTTDK",
    "LTTYYYYTYYYYTTDK",
    "LDDDDDDDDDDDDDDK",
    "KKKKKKKKKKKKKKKK"};
// While a program drives the session (host_automation_linux.h), over its corner.
inline constexpr const char *Dot[8] = {"  KKKK  ", " KRRRRK ", "KRWWRRRK", "KRWRRRRK", "KRRRRRRK", "KRRRRRRK", " KRRRRK ", "  KKKK  "};
inline bool busy = false, dot = false;
inline GVariant *Icon()
{
    GVariantBuilder sizes; g_variant_builder_init(&sizes, G_VARIANT_TYPE("a(iiay)"));
    for (int scale : {1, 2, 3})
    {
        std::string bytes;
        for (int i = 0; i < 256 * scale * scale; ++i)
        {
            const int x = i % (16 * scale) / scale, y = i / (16 * scale) / scale;
            const char over = dot && x > 7 && y > 7 ? Dot[y - 8][x - 8] : ' ';
            unsigned colour = 0;
            switch (over == ' ' ? Art[y][x] : over)
            {
            case 'W': colour = 0xffffff; break;
            case 'L': colour = 0xc0c0c0; break;
            case 'D': colour = 0x808080; break;
            case 'B': colour = 0x000080; break;
            case 'T': colour = 0x008080; break;
            case 'Y': colour = 0xffff00; break;
            case 'R': colour = 0xff0000; break;
            }
            for (int shift : {16, 8, 0}) { if (shift == 16) bytes += '\xff'; bytes += char(colour >> shift); }
        }
        g_variant_builder_add(&sizes, "(ii@ay)", 16 * scale, 16 * scale, g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, bytes.data(), bytes.size(), 1));
    }
    return g_variant_builder_end(&sizes);
}
inline int Id(GtkWidget *item)
{
    static int last = 0;
    int id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "tray-id"));
    if (!id) g_object_set_data(G_OBJECT(item), "tray-id", GINT_TO_POINTER(id = ++last));
    return id;
}
// The items below one, or of the bar.
inline std::vector<GtkWidget *> Below(GtkWidget *item)
{
    GtkWidget *menu = GTK_IS_MENU_ITEM(item) ? gtk_menu_item_get_submenu(GTK_MENU_ITEM(item)) : item;
    GList *children = menu ? gtk_container_get_children(GTK_CONTAINER(menu)) : nullptr;
    std::vector<GtkWidget *> found;
    for (GList *at = children; at; at = at->next) found.push_back(GTK_WIDGET(at->data));
    g_list_free(children);
    return found;
}
inline GtkWidget *Find(GtkWidget *from, int id)
{
    if (!id) return from;
    for (GtkWidget *item : Below(from))
        if (Id(item) == id) return item;
        else if (GtkWidget *found = Find(item, id); found && found != item) return found;
    return nullptr;
}
inline GVariant *Properties(GtkWidget *item)
{
    GVariantBuilder all; g_variant_builder_init(&all, G_VARIANT_TYPE("a{sv}"));
    const auto add = [&](const char *name, GVariant *value) { g_variant_builder_add(&all, "{sv}", name, value); };
    if (!GTK_IS_MENU_ITEM(item) || gtk_menu_item_get_submenu(GTK_MENU_ITEM(item))) add("children-display", g_variant_new_string("submenu"));
    if (!GTK_IS_MENU_ITEM(item)) return g_variant_builder_end(&all);
    if (GTK_IS_SEPARATOR_MENU_ITEM(item)) add("type", g_variant_new_string("separator"));
    else if (const char *label = gtk_menu_item_get_label(GTK_MENU_ITEM(item))) add("label", g_variant_new_string(label));
    add("visible", g_variant_new_boolean(gtk_widget_get_visible(item)));
    add("enabled", g_variant_new_boolean(gtk_widget_get_sensitive(item)));
    if (GTK_IS_CHECK_MENU_ITEM(item))
    {
        add("toggle-type", g_variant_new_string("checkmark"));
        add("toggle-state", g_variant_new_int32(gtk_check_menu_item_get_active(GTK_CHECK_MENU_ITEM(item))));
    }
    return g_variant_builder_end(&all);
}
inline GVariant *Layout(GtkWidget *item, int depth)
{
    GVariantBuilder below; g_variant_builder_init(&below, G_VARIANT_TYPE("av"));
    if (depth) for (GtkWidget *child : Below(item)) g_variant_builder_add(&below, "v", Layout(child, depth - 1));
    return g_variant_new("(i@a{sv}av)", GTK_IS_MENU_ITEM(item) ? Id(item) : 0, Properties(item), &below);
}
inline void Event(int id, const char *what)
{
    GtkWidget *item = Find(LinuxGtk::menu_bar, id);
    if (id && item && !strcmp(what, "clicked") && gtk_widget_get_visible(item) && gtk_widget_get_sensitive(item)) gtk_menu_item_activate(GTK_MENU_ITEM(item));
}
inline void Method(GDBusConnection *, const char *, const char *, const char *, const char *name, GVariant *in, GDBusMethodInvocation *call, gpointer)
{
    const std::string method = name;
    GtkWidget *bar = LinuxGtk::menu_bar;
    GVariant *out = nullptr;
    if (method == "GetLayout")
    {
        int id = 0, depth = 0; g_variant_get(in, "(iias)", &id, &depth, nullptr);
        GtkWidget *item = Find(bar, id);
        if (!item) { g_dbus_method_invocation_return_error_literal(call, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "no such item"); return; }
        out = g_variant_new("(u@(ia{sv}av))", 1u, Layout(item, depth));
    }
    else if (method == "GetGroupProperties")
    {
        GVariantBuilder all; g_variant_builder_init(&all, G_VARIANT_TYPE("a(ia{sv})"));
        GVariantIter *ids = nullptr; int id = 0; g_variant_get(in, "(aias)", &ids, nullptr);
        while (g_variant_iter_next(ids, "i", &id)) if (GtkWidget *item = Find(bar, id)) g_variant_builder_add(&all, "(i@a{sv})", id, Properties(item));
        g_variant_iter_free(ids);
        out = g_variant_new("(a(ia{sv}))", &all);
    }
    else if (method == "GetProperty")
    {
        int id = 0; const char *wanted = nullptr; g_variant_get(in, "(i&s)", &id, &wanted);
        GtkWidget *item = Find(bar, id);
        GVariant *all = item ? g_variant_ref_sink(Properties(item)) : nullptr, *value = all ? g_variant_lookup_value(all, wanted, nullptr) : nullptr;
        out = g_variant_new("(v)", value ? value : g_variant_new_string(""));
        if (value) g_variant_unref(value);
        if (all) g_variant_unref(all);
    }
    else if (method == "Event")
    {
        int id = 0; const char *what = nullptr; g_variant_get(in, "(i&svu)", &id, &what, nullptr, nullptr);
        Event(id, what);
    }
    else if (method == "EventGroup")
    {
        GVariantIter *events = nullptr; int id = 0; const char *what = nullptr; g_variant_get(in, "(a(isvu))", &events);
        while (g_variant_iter_next(events, "(i&svu)", &id, &what, nullptr, nullptr)) Event(id, what);
        g_variant_iter_free(events);
        out = g_variant_new("(ai)", nullptr);
    }
    // Always another menu than before: the check marks may have changed.
    else if (method == "AboutToShow") out = g_variant_new("(b)", TRUE);
    else if (method == "AboutToShowGroup") out = g_variant_new("(aiai)", nullptr, nullptr);
    g_dbus_method_invocation_return_value(call, out);
}
inline GVariant *Property(GDBusConnection *, const char *, const char *, const char *interface, const char *name, GError **, gpointer)
{
    const std::string property = name;
    if (strcmp(interface, ItemInterface)) return property == "Version" ? g_variant_new_uint32(3) : g_variant_new_string(property == "Status" ? "normal" : "ltr");
    if (property == "Menu") return g_variant_new_object_path(MenuPath);
    if (property == "ItemIsMenu") return g_variant_new_boolean(TRUE);
    if (property == "IconPixmap") return Icon();
    return g_variant_new_string(property == "Category" ? "SystemServices" : property == "Id" ? "memphix" : property == "Title" ? (busy ? "Memphix: a large language model is using this computer" : "Memphix")
                                : property == "Status" ? (shown ? "Active" : "Passive") : "");
}
inline void Start()
{
    if (bus || !(bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr))) return;
    static const char xml[] = "<node><interface name='org.kde.StatusNotifierItem'>"
        "<property name='Category' type='s' access='read'/><property name='Id' type='s' access='read'/>"
        "<property name='Title' type='s' access='read'/><property name='Status' type='s' access='read'/>"
        "<property name='IconName' type='s' access='read'/><property name='IconPixmap' type='a(iiay)' access='read'/><property name='ItemIsMenu' type='b' access='read'/>"
        "<property name='Menu' type='o' access='read'/><signal name='NewStatus'><arg type='s'/></signal><signal name='NewIcon'/></interface>"
        "<interface name='com.canonical.dbusmenu'>"
        "<property name='Version' type='u' access='read'/><property name='Status' type='s' access='read'/><property name='TextDirection' type='s' access='read'/>"
        "<method name='GetLayout'><arg type='i' direction='in'/><arg type='i' direction='in'/><arg type='as' direction='in'/>"
        "<arg type='u' direction='out'/><arg type='(ia{sv}av)' direction='out'/></method>"
        "<method name='GetGroupProperties'><arg type='ai' direction='in'/><arg type='as' direction='in'/><arg type='a(ia{sv})' direction='out'/></method>"
        "<method name='GetProperty'><arg type='i' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='out'/></method>"
        "<method name='Event'><arg type='i' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='in'/><arg type='u' direction='in'/></method>"
        "<method name='EventGroup'><arg type='a(isvu)' direction='in'/><arg type='ai' direction='out'/></method>"
        "<method name='AboutToShow'><arg type='i' direction='in'/><arg type='b' direction='out'/></method>"
        "<method name='AboutToShowGroup'><arg type='ai' direction='in'/><arg type='ai' direction='out'/><arg type='ai' direction='out'/></method>"
        "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal></interface></node>";
    static GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(xml, nullptr);
    static const GDBusInterfaceVTable table = {Method, Property, nullptr, {}};
    g_dbus_connection_register_object(bus, ItemPath, node->interfaces[0], &table, nullptr, nullptr, nullptr);
    g_dbus_connection_register_object(bus, MenuPath, node->interfaces[1], &table, nullptr, nullptr, nullptr);
    // Also a tray that comes later, or again.
    g_bus_watch_name_on_connection(bus, "org.kde.StatusNotifierWatcher", G_BUS_NAME_WATCHER_FLAGS_NONE,
        [](GDBusConnection *on, const char *watcher, const char *, gpointer) {
            g_dbus_connection_call(on, watcher, "/StatusNotifierWatcher", watcher, "RegisterStatusNotifierItem",
                                   g_variant_new("(s)", g_dbus_connection_get_unique_name(on)), nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr, nullptr);
        }, nullptr, nullptr, nullptr);
}
// The dot, a second on and a second off.
inline void Busy(bool now)
{
    static guint timer = 0;
    static const auto draw = [] { if (bus) g_dbus_connection_emit_signal(bus, nullptr, ItemPath, ItemInterface, "NewIcon", nullptr, nullptr); };
    if (now == busy) return;
    busy = dot = now;
    if (timer) g_source_remove(timer);
    timer = now ? g_timeout_add_seconds(1, [](gpointer) -> gboolean { dot = !dot; draw(); return G_SOURCE_CONTINUE; }, nullptr) : 0;
    draw();
}
inline void Show(bool now)
{
    shown = now;
    if (now) Start();
    if (bus) g_dbus_connection_emit_signal(bus, nullptr, ItemPath, ItemInterface, "NewStatus", g_variant_new("(s)", now ? "Active" : "Passive"), nullptr);
}
}
