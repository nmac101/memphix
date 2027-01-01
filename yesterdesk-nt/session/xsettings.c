/* An XSETTINGS manager for the session's cursor theme, font and controls.
 *
 * GTK takes its cursor theme from XSETTINGS, then from the user's settings.ini
 * (gtk-cursor-theme-name, which desktops such as KDE Plasma write there), and
 * only then from XCURSOR_THEME. The session owns the XSETTINGS selection with
 * the shell's cursor theme, so that GTK applications show the shell's cursors
 * as the other Linux applications do. Settings it does not name, such as
 * Xft/DPI, fall back to the X resources (session/supervisor.c), as without a
 * manager. See https://specifications.freedesktop.org/xsettings-spec/ for the
 * format. */
#include "xsettings.h"

#include <glib.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static xcb_atom_t atom(xcb_connection_t *c, const char *name)
{
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, strlen(name), name), NULL);
    xcb_atom_t a = r ? r->atom : XCB_NONE;
    free(r);
    return a;
}

static xcb_window_t owner(xcb_connection_t *c, xcb_atom_t selection)
{
    xcb_get_selection_owner_reply_t *r = xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, selection), NULL);
    xcb_window_t w = r ? r->owner : XCB_NONE;
    free(r);
    return w;
}

static void padded(GByteArray *out, const char *data, size_t length)
{
    static const guint8 zero[4] = { 0 };
    g_byte_array_append(out, (const guint8 *)data, length);
    g_byte_array_append(out, zero, (4 - length % 4) % 4);
}

static void put32(GByteArray *out, uint32_t value)
{
    g_byte_array_append(out, (const guint8 *)&value, 4);
}

static struct {
    xcb_window_t window;
    uint32_t serial;
    char *theme, *font, *cursor;
    char *said; /* by look-theme */
    int cursor_size, twice, caret; /* ms; 0: not known, and no blinking */
} S;

static void head(GByteArray *out, guint8 kind, const char *name)
{
    guint8 bytes[2] = { kind, 0 };
    uint16_t length = strlen(name);
    g_byte_array_append(out, bytes, 2);
    g_byte_array_append(out, (const guint8 *)&length, 2);
    padded(out, name, length);
    put32(out, S.serial);
}

/* The value, in this machine's byte order, which its first byte names. */
static void publish(xcb_connection_t *c)
{
    const struct {
        const char *name, *text;
        int number;
    } all[] = {
        { "Gtk/CursorThemeName", S.cursor, -1 },
        { "Gtk/FontName", S.font, -1 },
        { "Gtk/CursorThemeSize", NULL, S.cursor_size },
        /* The sounds of Windows (session/linux-desktop.cpp). */
        { "Net/SoundThemeName", "YesterDesk-NT", -1 },
        { "Net/DoubleClickTime", NULL, S.twice ? S.twice : -1 },
        { "Net/CursorBlink", NULL, S.twice ? S.caret > 0 : -1 },
        { "Net/CursorBlinkTime", NULL, S.twice && S.caret ? 2 * S.caret : -1 },
        /* With a theme of Windows' controls (session/look-theme.cpp), what it does not say. */
        { "Net/ThemeName", S.theme, -1 },
        { "Gtk/DecorationLayout", S.theme ? "icon:minimize,maximize,close" : NULL, -1 },
        { "Gtk/EnableAnimations", NULL, S.theme ? 0 : -1 },
        { "Gtk/OverlayScrolling", NULL, S.theme ? 0 : -1 },
        { "Gtk/PrimaryButtonWarpsSlider", NULL, S.theme ? 0 : -1 },
        { "Gtk/DialogsUseHeader", NULL, S.theme ? 0 : -1 },
    };
    GByteArray *data = g_byte_array_new();
    uint16_t one = 1;
    guint8 order[4] = { *(guint8 *)&one ? 0 : 1, 0, 0, 0 };
    uint32_t count = 0;
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++)
        count += all[i].text || all[i].number >= 0;
    g_byte_array_append(data, order, 4);
    put32(data, S.serial);
    put32(data, count);
    for (size_t i = 0; i < G_N_ELEMENTS(all); i++)
        if (all[i].text) {
            head(data, 1, all[i].name);
            put32(data, strlen(all[i].text));
            padded(data, all[i].text, strlen(all[i].text));
        } else if (all[i].number >= 0) {
            head(data, 0, all[i].name);
            put32(data, (uint32_t)all[i].number);
        }
    xcb_atom_t settings = atom(c, "_XSETTINGS_SETTINGS");
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, S.window, settings, settings, 8, data->len, data->data);
    g_byte_array_free(data, TRUE);
}

void xsettings_look(xcb_connection_t *c, const char *theme, const char *font)
{
    if (!S.window)
        return;
    g_free(S.theme);
    S.theme = g_strdup(theme);
    if (font) {
        g_free(S.font);
        S.font = g_strdup(font);
    }
    S.serial++;
    publish(c);
    xcb_flush(c);
}

void xsettings_event(xcb_connection_t *c, const xcb_generic_event_t *e)
{
    const xcb_property_notify_event_t *change = (const xcb_property_notify_event_t *)e;
    if ((e->response_type & 0x7f) != XCB_PROPERTY_NOTIFY || !S.window || change->window != S.window ||
        change->state != XCB_PROPERTY_NEW_VALUE || change->atom != atom(c, "_YESTERDESK_NT_LOOK"))
        return;
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        c, xcb_get_property(c, 0, S.window, change->atom, XCB_GET_PROPERTY_TYPE_ANY, 0, 256), NULL);
    if (r && r->format == 8) {
        char *text = g_strndup(xcb_get_property_value(r), xcb_get_property_value_length(r));
        char **words = g_strsplit(text, "\n", 4);
        /* The same again must not make every program draw itself anew. */
        if (words[0] && *words[0] && g_strcmp0(S.said, text) && g_utf8_validate(text, -1, NULL)) {
            g_free(S.said);
            S.said = g_strdup(text);
            const guint count = g_strv_length(words);
            S.twice = count > 2 ? atoi(words[2]) : 0;
            S.caret = count > 3 ? atoi(words[3]) : 0;
            xsettings_look(c, words[0], count > 1 && *words[1] ? words[1] : NULL);
        }
        g_strfreev(words);
        g_free(text);
    }
    free(r);
}

xcb_window_t xsettings_serve(xcb_connection_t *c, int screen, const char *theme, int size, const char *font)
{
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < screen; i++)
        xcb_screen_next(&it);
    xcb_window_t root = it.data->root;
    char *name = g_strdup_printf("_XSETTINGS_S%d", screen);
    xcb_atom_t selection = atom(c, name);
    g_free(name);
    if (owner(c, selection) != XCB_NONE)
        return XCB_NONE;
    xcb_window_t w = xcb_generate_id(c);
    uint32_t values[] = { 1, XCB_EVENT_MASK_PROPERTY_CHANGE };
    xcb_create_window(c, XCB_COPY_FROM_PARENT, w, root, -1, -1, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      XCB_COPY_FROM_PARENT, XCB_CW_OVERRIDE_REDIRECT | XCB_CW_EVENT_MASK, values);
    S.window = w;
    S.cursor = g_strdup(theme);
    S.cursor_size = size;
    S.font = g_strdup(font);
    publish(c);
    xcb_set_selection_owner(c, w, selection, XCB_CURRENT_TIME);
    if (owner(c, selection) != w) {
        xcb_destroy_window(c, w);
        S.window = XCB_NONE;
        xcb_flush(c);
        return XCB_NONE;
    }
    /* The specification's MANAGER message tells running clients. */
    xcb_client_message_event_t message = { 0 };
    message.response_type = XCB_CLIENT_MESSAGE;
    message.format = 32;
    message.window = root;
    message.type = atom(c, "MANAGER");
    message.data.data32[0] = XCB_CURRENT_TIME;
    message.data.data32[1] = selection;
    message.data.data32[2] = w;
    xcb_send_event(c, 0, root, XCB_EVENT_MASK_STRUCTURE_NOTIFY, (const char *)&message);
    xcb_flush(c);
    return w;
}
