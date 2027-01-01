/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* See engine.h. From the window managers of both parts: the one of win4wine,
 * by its authors, and the one of the Windows 98 session. */
#define _GNU_SOURCE
#include "engine.h"
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <xcb/xcbext.h>

#define MAX_SIDE 256
/* Firefox, VS Code and other Electron applications offer one icon only, of
 * 512 or 1024 pixels. */
#define MAX_OFFERED_SIDE 1024
#define MAX_WORDS 2097152
#define ICON_PIXMAP_HINT 4
#define ICON_MASK_HINT 32

struct wm_atoms wm_atom;
xcb_connection_t *wm_conn;
xcb_screen_t *wm_screen;
xcb_window_t wm_root, wm_support;
unsigned wm_sent;
int wm_failed;

/* A reply, or NULL after an error: windows of others go away at any time. */
#define REPLY(name, cookie) ({ \
        xcb_generic_error_t *error_ = NULL; \
        xcb_##name##_reply_t *reply_ = xcb_##name##_reply(wm_conn, cookie, &error_); \
        if (error_) { wm_failed = 1; free(error_); } \
        reply_; })
#define SENT(request) ((void)(request), (void)++wm_sent)

static void *more_memory(void *p, size_t size)
{
    p = realloc(p, size ? size : 1);
    if (!p)
    {
        perror("window manager");
        exit(1);
    }
    return p;
}
static void *wanted_memory(size_t size) { return more_memory(NULL, size); }
#define GROW(array, count, capacity) \
    do { \
        if ((count) >= (capacity)) \
        { \
            (capacity) = (capacity) ? (capacity) * 2 : 16; \
            (array) = more_memory((array), sizeof(*(array)) * (capacity)); \
        } \
    } while (0)

/* Appends code point CP to OUT as UTF-8; the place after it. */
static char *put_utf8(char *out, uint32_t cp)
{
    if (cp < 0x80) *out++ = cp;
    else if (cp < 0x800) *out++ = 0xc0 | cp >> 6, *out++ = 0x80 | (cp & 0x3f);
    else if (cp < 0x10000) *out++ = 0xe0 | cp >> 12, *out++ = 0x80 | (cp >> 6 & 0x3f), *out++ = 0x80 | (cp & 0x3f);
    else
        *out++ = 0xf0 | cp >> 18, *out++ = 0x80 | (cp >> 12 & 0x3f), *out++ = 0x80 | (cp >> 6 & 0x3f),
        *out++ = 0x80 | (cp & 0x3f);
    return out;
}

/* The next code point of UTF-8 DATA. An invalid sequence, up to where it
 * stops being valid, gives U+FFFD. */
static uint32_t next_utf8(const uint8_t *data, size_t length, size_t *i)
{
    uint8_t lead = data[*i];
    int need;
    uint32_t cp;
    uint8_t low = 0x80, high = 0xbf;
    (*i)++;
    if (lead < 0x80) return lead;
    if (lead >= 0xc2 && lead <= 0xdf) need = 1, cp = lead & 0x1f;
    else if (lead >= 0xe0 && lead <= 0xef)
    {
        need = 2, cp = lead & 0x0f;
        if (lead == 0xe0) low = 0xa0;
        if (lead == 0xed) high = 0x9f;
    }
    else if (lead >= 0xf0 && lead <= 0xf4)
    {
        need = 3, cp = lead & 0x07;
        if (lead == 0xf0) low = 0x90;
        if (lead == 0xf4) high = 0x8f;
    }
    else return 0xfffd;
    for (int k = 0; k < need; k++)
    {
        if (*i >= length || data[*i] < low || data[*i] > high) return 0xfffd;
        cp = cp << 6 | (data[*i] & 0x3f);
        (*i)++;
        low = 0x80, high = 0xbf;
    }
    return cp;
}

/* DATA decoded (UTF-8 with replacement, or Latin-1), the characters in
 * REPLACE turned into spaces, at most LIMIT characters. */
static char *decoded(const uint8_t *data, size_t length, int utf8, const char *replace, int limit)
{
    /* Every byte gives three at most. */
    char *text = wanted_memory(3 * length + 1), *end = text;
    size_t i = 0;
    for (int count = 0; i < length && count < limit;)
    {
        uint32_t cp = utf8 ? next_utf8(data, length, &i) : data[i++];
        if (!cp) continue;
        if (cp < 0x80 && strchr(replace, (int)cp)) cp = ' ';
        end = put_utf8(end, cp);
        count++;
    }
    *end = 0;
    return text;
}

/* --- Becoming the window manager ------------------------------------------ */
int wm_open(xcb_connection_t *connection, int number)
{
    static const char *names[] = {
#define WM_NAME_OF(name) #name,
        WM_ATOMS(WM_NAME_OF)
#undef WM_NAME_OF
    };
    enum { COUNT = sizeof(names) / sizeof(*names) };
    xcb_intern_atom_cookie_t cookies[COUNT];
    xcb_atom_t *out = (xcb_atom_t *)&wm_atom;
    xcb_screen_iterator_t screens = xcb_setup_roots_iterator(xcb_get_setup(connection));
    while (number-- > 0 && screens.rem) xcb_screen_next(&screens);
    if (!screens.rem) return 0;
    wm_conn = connection;
    wm_screen = screens.data;
    wm_root = wm_screen->root;
    for (int i = 0; i < COUNT; i++) cookies[i] = xcb_intern_atom(wm_conn, 0, strlen(names[i]), names[i]);
    for (int i = 0; i < COUNT; i++)
    {
        xcb_intern_atom_reply_t *r = REPLY(intern_atom, cookies[i]);
        out[i] = r ? r->atom : XCB_ATOM_NONE;
        free(r);
    }
    return 1;
}

int wm_take(const char *name, int struts)
{
    const uint32_t mask = XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY |
                          XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE;
    /* After a restart, the one before may not be gone from the server yet. */
    for (int i = 0;; i++)
    {
        static const struct timespec pause = {0, 50000000};
        xcb_generic_error_t *error =
            xcb_request_check(wm_conn, xcb_change_window_attributes_checked(wm_conn, wm_root, XCB_CW_EVENT_MASK, &mask));
        if (!error) break;
        free(error);
        if (i == 40) return 0;
        nanosleep(&pause, NULL);
    }
    wm_support = xcb_generate_id(wm_conn);
    SENT(xcb_create_window(wm_conn, XCB_COPY_FROM_PARENT, wm_support, wm_root, -1, -1, 1, 1, 0,
                           XCB_WINDOW_CLASS_COPY_FROM_PARENT, XCB_COPY_FROM_PARENT, 0, NULL));
    {
        xcb_intern_atom_reply_t *r = REPLY(intern_atom, xcb_intern_atom(wm_conn, 0, 5, "WM_S0"));
        if (r) SENT(xcb_set_selection_owner(wm_conn, wm_support, r->atom, XCB_CURRENT_TIME));
        free(r);
    }
    wm_set(wm_root, wm_atom._NET_SUPPORTING_WM_CHECK, XCB_ATOM_WINDOW, &wm_support, 1);
    wm_set(wm_support, wm_atom._NET_SUPPORTING_WM_CHECK, XCB_ATOM_WINDOW, &wm_support, 1);
    SENT(xcb_change_property(wm_conn, XCB_PROP_MODE_REPLACE, wm_support, wm_atom._NET_WM_NAME, wm_atom.UTF8_STRING, 8,
                             strlen(name), name));
    const uint32_t supported[] = {
        wm_atom._NET_SUPPORTED, wm_atom._NET_SUPPORTING_WM_CHECK, wm_atom._NET_CLIENT_LIST,
        wm_atom._NET_CLIENT_LIST_STACKING, wm_atom._NET_ACTIVE_WINDOW, wm_atom._NET_WORKAREA,
        wm_atom._NET_NUMBER_OF_DESKTOPS, wm_atom._NET_CURRENT_DESKTOP, wm_atom._NET_DESKTOP_GEOMETRY,
        wm_atom._NET_DESKTOP_VIEWPORT, wm_atom._NET_WM_NAME, wm_atom._NET_WM_ICON, wm_atom._NET_WM_PID, wm_atom._NET_WM_DESKTOP,
        wm_atom._NET_WM_STATE, wm_atom._NET_WM_STATE_HIDDEN, wm_atom._NET_WM_STATE_MAXIMIZED_VERT,
        wm_atom._NET_WM_STATE_MAXIMIZED_HORZ, wm_atom._NET_WM_STATE_ABOVE, wm_atom._NET_WM_STATE_FULLSCREEN,
        wm_atom._NET_WM_STATE_MODAL, wm_atom._NET_WM_STATE_FOCUSED, wm_atom._NET_WM_STATE_SKIP_TASKBAR,
        wm_atom._NET_WM_WINDOW_TYPE, wm_atom._NET_WM_WINDOW_TYPE_NORMAL, wm_atom._NET_WM_WINDOW_TYPE_DESKTOP,
        wm_atom._NET_WM_WINDOW_TYPE_DOCK, wm_atom._NET_WM_WINDOW_TYPE_DIALOG, wm_atom._NET_WM_WINDOW_TYPE_UTILITY,
        wm_atom._NET_WM_WINDOW_TYPE_SPLASH, wm_atom._NET_WM_WINDOW_TYPE_NOTIFICATION, wm_atom._NET_FRAME_EXTENTS,
        wm_atom._NET_CLOSE_WINDOW, wm_atom._NET_WM_PING, wm_atom._NET_WM_MOVERESIZE, wm_atom._NET_MOVERESIZE_WINDOW,
        wm_atom._NET_WM_STRUT, wm_atom._NET_WM_STRUT_PARTIAL, /* last: only with STRUTS */
    };
    const uint32_t one = 1, zero = 0;
    wm_set(wm_root, wm_atom._NET_SUPPORTED, XCB_ATOM_ATOM, supported,
           (int)(sizeof(supported) / sizeof(*supported)) - (struts ? 0 : 2));
    wm_set(wm_root, wm_atom._NET_NUMBER_OF_DESKTOPS, XCB_ATOM_CARDINAL, &one, 1);
    wm_set(wm_root, wm_atom._NET_CURRENT_DESKTOP, XCB_ATOM_CARDINAL, &zero, 1);
    return 1;
}

/* --- Properties ------------------------------------------------------------ */
/* Properties asked for ahead of wm_property, which then takes the answer.
 *
 * Each request that waits for its own answer costs a round trip to the X
 * server; asked together, any number of them costs one. */
static struct asked
{
    xcb_window_t window;
    xcb_atom_t atom, type;
    uint32_t length;
    xcb_get_property_cookie_t cookie;
} *asked;
static int asked_count, asked_capacity;

void wm_ask(xcb_window_t w, xcb_atom_t atom, xcb_atom_t type, uint32_t length)
{
    for (int i = 0; i < asked_count; i++)
        if (asked[i].window == w && asked[i].atom == atom && asked[i].type == type && asked[i].length == length) return;
    GROW(asked, asked_count, asked_capacity);
    asked[asked_count++] = (struct asked){w, atom, type, length, xcb_get_property(wm_conn, 0, w, atom, type, 0, length)};
}

/* Drop the answers not taken: those for ATOM of W, which is about to change, or all (W 0). */
static void forget_asked(xcb_window_t w, xcb_atom_t atom)
{
    int kept = 0;
    for (int i = 0; i < asked_count; i++)
        if (!w || (asked[i].window == w && asked[i].atom == atom)) xcb_discard_reply(wm_conn, asked[i].cookie.sequence);
        else asked[kept++] = asked[i];
    asked_count = kept;
}

xcb_get_property_reply_t *wm_property(xcb_window_t w, xcb_atom_t atom, xcb_atom_t type, uint32_t length)
{
    for (int i = 0; i < asked_count; i++)
        if (asked[i].window == w && asked[i].atom == atom && asked[i].type == type && asked[i].length == length)
        {
            xcb_get_property_cookie_t cookie = asked[i].cookie;
            asked[i] = asked[--asked_count];
            return REPLY(get_property, cookie);
        }
    return REPLY(get_property, xcb_get_property(wm_conn, 0, w, atom, type, 0, length));
}

/* Ask ahead for what wm_values and wm_has read. */
void wm_ask32(xcb_window_t w, xcb_atom_t atom)
{
    wm_ask(w, atom, XCB_GET_PROPERTY_TYPE_ANY, 1 << 20);
}

/* A property's 32-bit values; *COUNT is 0 for
 * none or for another format. Free the returned reply. */
xcb_get_property_reply_t *wm_values(xcb_window_t w, xcb_atom_t atom, uint32_t **values, int *count)
{
    xcb_get_property_reply_t *r = wm_property(w, atom, XCB_GET_PROPERTY_TYPE_ANY, 1 << 20);
    *values = NULL;
    *count = 0;
    if (r && r->format == 32 && r->type != XCB_ATOM_NONE)
    {
        *values = xcb_get_property_value(r);
        *count = xcb_get_property_value_length(r) / 4;
    }
    return r;
}

void wm_forget(void)
{
    forget_asked(0, 0);
}

int wm_has(xcb_window_t w, xcb_atom_t property, xcb_atom_t wanted)
{
    uint32_t *values;
    int count, found = 0;
    xcb_get_property_reply_t *r = wm_values(w, property, &values, &count);
    for (int i = 0; i < count; i++) found |= values[i] == wanted;
    free(r);
    return found;
}

void wm_set(xcb_window_t w, xcb_atom_t property, xcb_atom_t type, const uint32_t *data, int count)
{
    forget_asked(w, property);
    SENT(xcb_change_property(wm_conn, XCB_PROP_MODE_REPLACE, w, property, type, 32, count, data));
}

/* --- What the program says about its window -------------------------------- */
void wm_ask_wish(xcb_window_t w)
{
    wm_ask(w, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 100);
    wm_ask32(w, wm_atom.WM_PROTOCOLS);
    wm_ask(w, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 100);
    wm_ask(w, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 1);
    wm_ask32(w, wm_atom._NET_WM_WINDOW_TYPE);
    wm_ask32(w, wm_atom._NET_WM_STATE);
    wm_ask32(w, wm_atom._MOTIF_WM_HINTS);
}

int wm_in_wish(xcb_atom_t atom)
{
    return atom == XCB_ATOM_WM_HINTS || atom == XCB_ATOM_WM_NORMAL_HINTS || atom == XCB_ATOM_WM_TRANSIENT_FOR ||
           atom == wm_atom._NET_WM_WINDOW_TYPE || atom == wm_atom._NET_WM_STATE || atom == wm_atom._MOTIF_WM_HINTS ||
           atom == wm_atom.WM_PROTOCOLS;
}

/* How it takes the keyboard (WM_HINTS, WM_PROTOCOLS). */
static unsigned keys(xcb_window_t w)
{
    uint32_t *values;
    int count;
    unsigned flags = 0;
    xcb_get_property_reply_t *r = wm_property(w, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 100);
    if (r && r->format == 32 && xcb_get_property_value_length(r) >= 8)
    {
        const uint32_t *hints = xcb_get_property_value(r);
        if (hints[0] & 1 && !hints[1]) flags |= WM_NO_KEYS;
    }
    free(r);
    r = wm_values(w, wm_atom.WM_PROTOCOLS, &values, &count);
    for (int i = 0; i < count; i++)
    {
        if (values[i] == wm_atom.WM_TAKE_FOCUS) flags |= WM_TAKES_KEYS;
    }
    free(r);
    return flags;
}

void wm_read(xcb_window_t w, int x, int y, struct wm_wish *wish)
{
    enum { US_POSITION = 1, P_POSITION = 4, P_MIN_SIZE = 16, P_MAX_SIZE = 32, P_STEPS = 64, P_BASE_SIZE = 256 };
    enum { LENGTH = 18, OLD_LENGTH = 15 }; /* of the property; the old one has no base size */
    uint32_t *values;
    int count;
    xcb_get_property_reply_t *r;
    memset(wish, 0, sizeof(*wish));
    wm_ask_wish(w);
    wish->flags = keys(w);
    r = wm_property(w, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 100);
    if (r && r->format == 32 && xcb_get_property_value_length(r) >= 9 * 4)
    {
        const int32_t *hints = xcb_get_property_value(r);
        const int length = xcb_get_property_value_length(r) / 4;
        for (int i = 0; i < 2; i++)
        {
            if (hints[0] & P_STEPS && length >= OLD_LENGTH && hints[9 + i] > 1) wish->step[i] = hints[9 + i];
            if (hints[0] & P_BASE_SIZE && length >= LENGTH && hints[15 + i] > 0) wish->base[i] = hints[15 + i];
            if (hints[0] & P_MIN_SIZE && hints[5 + i] > 0) wish->least[i] = hints[5 + i];
            if (hints[0] & P_MAX_SIZE && hints[7 + i] > 0) wish->most[i] = hints[7 + i];
            /* Each stands for the other where that is not given (ICCCM). */
            if (!(hints[0] & P_BASE_SIZE)) wish->base[i] = wish->least[i];
            if (!(hints[0] & P_MIN_SIZE)) wish->least[i] = wish->base[i];
        }
        if (wish->least[0] && wish->least[1] && !memcmp(wish->least, wish->most, sizeof(wish->least))) wish->flags |= WM_FIXED;
        if (hints[0] & US_POSITION || (hints[0] & P_POSITION && (x || y))) wish->flags |= WM_PLACED;
    }
    free(r);
    r = wm_property(w, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 1);
    if (r && r->format == 32 && xcb_get_property_value_length(r) >= 4)
    {
        const xcb_window_t owner = *(const uint32_t *)xcb_get_property_value(r);
        /* A dialog of the root window belongs to no window, but is one. */
        wish->flags |= WM_UNLISTED;
        if (owner != wm_root && owner != w) wish->owner = owner;
    }
    free(r);
    r = wm_values(w, wm_atom._NET_WM_WINDOW_TYPE, &values, &count);
    for (int i = 0; i < count; i++)
    {
        if (values[i] == wm_atom._NET_WM_WINDOW_TYPE_DIALOG || values[i] == wm_atom._NET_WM_WINDOW_TYPE_UTILITY) wish->flags |= WM_UNLISTED;
        if (values[i] == wm_atom._NET_WM_WINDOW_TYPE_SPLASH || values[i] == wm_atom._NET_WM_WINDOW_TYPE_NOTIFICATION) wish->flags |= WM_BARE;
    }
    free(r);
    r = wm_values(w, wm_atom._NET_WM_STATE, &values, &count);
    for (int i = 0; i < count; i++)
    {
        if (values[i] == wm_atom._NET_WM_STATE_SKIP_TASKBAR) wish->flags |= WM_UNLISTED;
        if (values[i] == wm_atom._NET_WM_STATE_MODAL) wish->flags |= WM_MODAL;
    }
    free(r);
    /* The decorations it names are those it wants, and with ALL (1) those it
     * does not want; 8 is the title. Firefox and GNOME's programs want none. */
    r = wm_values(w, wm_atom._MOTIF_WM_HINTS, &values, &count);
    if (count >= 3 && values[0] & 2 && !(values[2] & 1) == !(values[2] & 8)) wish->flags |= WM_PLAIN;
    free(r);
}

char *wm_title(xcb_window_t w, const char *blank)
{
    char *title = NULL;
    xcb_get_property_reply_t *r = wm_property(w, wm_atom._NET_WM_NAME, XCB_GET_PROPERTY_TYPE_ANY, 1 << 20);
    if (r && r->type != XCB_ATOM_NONE && xcb_get_property_value_length(r) > 0)
        title = decoded(xcb_get_property_value(r), xcb_get_property_value_length(r), 1, blank, 500);
    free(r);
    if (title) return title;
    r = wm_property(w, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 1 << 20);
    if (r && r->type == XCB_ATOM_STRING && r->format == 8)
        title = decoded(xcb_get_property_value(r), xcb_get_property_value_length(r), 0, blank, 500);
    free(r);
    return title ? title : decoded(NULL, 0, 0, "", 0);
}

char *wm_class(xcb_window_t w)
{
    char *name = NULL;
    xcb_get_property_reply_t *r = wm_property(w, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 1 << 16);
    if (r && r->type == XCB_ATOM_STRING && r->format == 8)
    {
        /* The name of the program and, after a 0, its class. */
        const uint8_t *value = xcb_get_property_value(r);
        const int length = xcb_get_property_value_length(r);
        const uint8_t *nul = length ? memchr(value, 0, length) : NULL;
        if (nul)
        {
            const uint8_t *second = nul + 1, *end = memchr(second, 0, value + length - second);
            name = decoded(second, (end ? end : value + length) - second, 0, "\t\n", 100);
        }
    }
    free(r);
    return name ? name : decoded(NULL, 0, 0, "", 0);
}

int wm_is_tray_icon(xcb_window_t w, int width, int height)
{
    uint32_t *values;
    int embeds, types;
    wm_ask32(w, wm_atom._XEMBED_INFO);
    wm_ask32(w, wm_atom._NET_WM_WINDOW_TYPE);
    free(wm_values(w, wm_atom._XEMBED_INFO, &values, &embeds));
    free(wm_values(w, wm_atom._NET_WM_WINDOW_TYPE, &values, &types));
    return embeds && (!types || (width <= 48 && height <= 48));
}

/* --- Icons ------------------------------------------------------------------ */
static void free_image(struct wm_image *image)
{
    free(image->pixels);
    image->pixels = NULL;
}

static int net_icon(xcb_window_t w, int side, struct wm_image *out)
{
    xcb_get_property_reply_t *r = wm_property(w, wm_atom._NET_WM_ICON, XCB_ATOM_CARDINAL, MAX_WORDS);
    const uint32_t *values;
    long count, offset = 0;
    long best_distance = 0, best_area = 0, best_offset = -1, best_width = 0, best_height = 0;
    if (!r || r->format != 32 || r->bytes_after || r->type == XCB_ATOM_NONE)
    {
        free(r);
        return 0;
    }
    values = xcb_get_property_value(r);
    count = xcb_get_property_value_length(r) / 4;
    while (offset < count)
    {
        uint32_t width, height;
        if (count - offset < 2) goto fail;
        width = values[offset];
        height = values[offset + 1];
        offset += 2;
        if (!width || !height || (uint64_t)width * height > (uint64_t)(count - offset)) goto fail;
        if (width <= MAX_OFFERED_SIDE && height <= MAX_OFFERED_SIDE)
        {
            long distance = labs((long)(width > height ? width : height) - side), size = (long)width * height;
            if (best_offset < 0 || distance < best_distance ||
                (distance == best_distance && (size > best_area || (size == best_area && offset < best_offset))))
            {
                best_distance = distance, best_area = size, best_offset = offset;
                best_width = width, best_height = height;
            }
        }
        offset += (long)width * height;
    }
    if (best_offset < 0) goto fail;
    out->width = best_width;
    out->height = best_height;
    out->depth = 32;
    out->pixels = wanted_memory(sizeof(uint32_t) * best_width * best_height);
    memcpy(out->pixels, values + best_offset, sizeof(uint32_t) * best_width * best_height);
    free(r);
    return 1;
fail:
    free(r);
    return 0;
}

static int pixmap_pixels(xcb_pixmap_t pixmap, struct wm_image *out)
{
    xcb_get_geometry_reply_t *g = REPLY(get_geometry, xcb_get_geometry(wm_conn, pixmap));
    const xcb_format_t *format = NULL;
    xcb_get_image_reply_t *image;
    int width, height, depth, bpp, pad, stride;
    const uint8_t *data;
    if (!g) return 0;
    width = g->width, height = g->height, depth = g->depth;
    free(g);
    if (width <= 0 || width > MAX_SIDE || height <= 0 || height > MAX_SIDE) return 0;
    for (xcb_format_iterator_t i = xcb_setup_pixmap_formats_iterator(xcb_get_setup(wm_conn)); i.rem; xcb_format_next(&i))
        if (i.data->depth == depth)
        {
            format = i.data;
            break;
        }
    if (!format) return 0;
    bpp = format->bits_per_pixel;
    pad = format->scanline_pad;
    if (bpp != 1 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) return 0;
    stride = ((width * bpp + pad - 1) / pad) * (pad / 8);
    image = REPLY(get_image, xcb_get_image(wm_conn, XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, 0, 0, width, height, 0xffffffff));
    if (!image) return 0;
    if (xcb_get_image_data_length(image) < stride * height)
    {
        free(image);
        return 0;
    }
    data = xcb_get_image_data(image);
    out->width = width;
    out->height = height;
    out->depth = depth;
    out->pixels = wanted_memory(sizeof(uint32_t) * width * height);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            int offset = y * stride + (x * bpp / 8);
            uint32_t pixel = 0;
            if (bpp == 1)
            {
                int shift = xcb_get_setup(wm_conn)->bitmap_format_bit_order == XCB_IMAGE_ORDER_LSB_FIRST ? x % 8 : 7 - x % 8;
                pixel = data[offset] >> shift & 1;
            }
            else
            {
                int bytes = bpp / 8;
                for (int k = 0; k < bytes; k++)
                {
                    int index = xcb_get_setup(wm_conn)->image_byte_order == XCB_IMAGE_ORDER_LSB_FIRST ? bytes - 1 - k : k;
                    pixel = pixel << 8 | data[offset + index];
                }
            }
            out->pixels[y * width + x] = pixel;
        }
    free(image);
    return 1;
}

/* WM_HINTS, or NULL */
static xcb_get_property_reply_t *wm_hints(xcb_window_t w, const uint32_t **hints)
{
    xcb_get_property_reply_t *r = wm_property(w, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 100);
    if (r && r->format == 32 && xcb_get_property_value_length(r) >= 8 * 4)
    {
        *hints = xcb_get_property_value(r);
        return r;
    }
    free(r);
    *hints = NULL;
    return NULL;
}

static int hints_icon(xcb_window_t w, struct wm_image *out)
{
    const uint32_t *hints;
    xcb_get_property_reply_t *r = wm_hints(w, &hints);
    struct wm_image image = {0}, mask = {0};
    uint32_t icon_mask, flags;
    int ok = 0;
    if (!hints || !(hints[0] & ICON_PIXMAP_HINT))
    {
        free(r);
        return 0;
    }
    flags = hints[0];
    icon_mask = hints[7];
    ok = pixmap_pixels(hints[3], &image);
    free(r);
    if (!ok) return 0;
    if (flags & ICON_MASK_HINT)
    {
        if (!pixmap_pixels(icon_mask, &mask) || mask.width != image.width || mask.height != image.height ||
            mask.depth != 1)
            goto fail;
    }
    int count = image.width * image.height;
    if (image.depth == 1)
    {
        for (int i = 0; i < count; i++) image.pixels[i] = image.pixels[i] ? 0xffffffff : 0xff000000;
    }
    else
    {
        const xcb_visualtype_t *visual = NULL;
        for (xcb_depth_iterator_t d = xcb_screen_allowed_depths_iterator(wm_screen); d.rem; xcb_depth_next(&d))
        {
            if (d.data->depth != image.depth) continue;
            for (xcb_visualtype_iterator_t v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v))
                if (v.data->_class == XCB_VISUAL_CLASS_TRUE_COLOR &&
                    (!visual || (v.data->visual_id == wm_screen->root_visual && visual->visual_id != wm_screen->root_visual)))
                    visual = v.data;
        }
        if (visual)
        {
            const uint32_t masks[3] = {visual->red_mask, visual->green_mask, visual->blue_mask};
            for (int k = 0; k < 3; k++)
                if (!(masks[k] & -masks[k])) goto fail;
            for (int i = 0; i < count; i++)
            {
                uint32_t pixel = image.pixels[i], color = 0xff000000;
                static const int shifts[3] = {16, 8, 0};
                for (int k = 0; k < 3; k++)
                {
                    uint64_t low = masks[k] & -masks[k];
                    color |= (uint32_t)((pixel & masks[k]) / low * 255 / (masks[k] / low)) << shifts[k];
                }
                image.pixels[i] = color;
            }
        }
        else
        {
            /* Indexed pixmaps use the client's colormap (the default when unset). */
            uint32_t unique[256];
            int unique_count = 0;
            for (int i = 0; i < count; i++)
            {
                int found = 0;
                for (int k = 0; k < unique_count && !found; k++) found = unique[k] == image.pixels[i];
                if (found) continue;
                if (unique_count == 256) goto fail;
                unique[unique_count++] = image.pixels[i];
            }
            xcb_get_window_attributes_reply_t *attributes =
                REPLY(get_window_attributes, xcb_get_window_attributes(wm_conn, w));
            if (!attributes) goto fail;
            xcb_colormap_t colormap = attributes->colormap ? attributes->colormap : wm_screen->default_colormap;
            free(attributes);
            xcb_query_colors_reply_t *colors =
                REPLY(query_colors, xcb_query_colors(wm_conn, colormap, unique_count, unique));
            if (!colors || xcb_query_colors_colors_length(colors) < unique_count)
            {
                free(colors);
                goto fail;
            }
            xcb_rgb_t *rgb = xcb_query_colors_colors(colors);
            for (int i = 0; i < count; i++)
                for (int k = 0; k < unique_count; k++)
                    if (unique[k] == image.pixels[i])
                    {
                        image.pixels[i] = 0xff000000 | (uint32_t)(rgb[k].red >> 8) << 16 |
                                          (uint32_t)(rgb[k].green >> 8) << 8 | (rgb[k].blue >> 8);
                        break;
                    }
            free(colors);
        }
    }
    if (mask.pixels)
        for (int i = 0; i < count; i++)
            if (!mask.pixels[i]) image.pixels[i] = 0;
    free_image(&mask);
    *out = image;
    out->depth = 32;
    return 1;
fail:
    free_image(&image);
    free_image(&mask);
    return 0;
}

/* The image fitted in SIDE x SIDE by averaging its pixels (alpha
 * weighted), centred: a caption draws its small icon at that size, and
 * stretching it there would only keep some of the pixels. */
void wm_shrink(struct wm_image *image, int side)
{
    int width = image->width, height = image->height;
    double scale = (double)side / (width > height ? width : height);
    int w = (int)nearbyint(width * scale), h = (int)nearbyint(height * scale);
    uint32_t *out = calloc(side * side, sizeof(uint32_t));
    if (!out) return;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    int left = (side - w) / 2, top = (side - h) / 2;
    for (int y = 0; y < h; y++)
    {
        int y0 = y * height / h, y1 = (y + 1) * height / h;
        if (y1 < y0 + 1) y1 = y0 + 1;
        for (int x = 0; x < w; x++)
        {
            int x0 = x * width / w, x1 = (x + 1) * width / w;
            uint64_t a = 0, r = 0, g = 0, b = 0;
            if (x1 < x0 + 1) x1 = x0 + 1;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1 && sx < width; sx++)
                {
                    uint32_t p = image->pixels[sy * width + sx], alpha = p >> 24;
                    a += alpha;
                    r += (p >> 16 & 0xff) * alpha;
                    g += (p >> 8 & 0xff) * alpha;
                    b += (p & 0xff) * alpha;
                }
            uint64_t count = (uint64_t)(y1 - y0) * (x1 - x0);
            if (a)
                out[(top + y) * side + left + x] = (uint32_t)(a / count) << 24 | (uint32_t)(r / a) << 16 |
                                                   (uint32_t)(g / a) << 8 | (uint32_t)(b / a);
        }
    }
    free(image->pixels);
    image->pixels = out;
    image->width = image->height = side;
}

int wm_icon(xcb_window_t w, int side, struct wm_image *out)
{
    memset(out, 0, sizeof(*out));
    if (!net_icon(w, side, out) && !hints_icon(w, out)) return 0;
    if (side < 32 && (out->width > side || out->height > side)) wm_shrink(out, side);
    else if (out->width > MAX_SIDE || out->height > MAX_SIDE) wm_shrink(out, MAX_SIDE);
    return 1;
}

/* The process of a Linux window, to end it or to show it in Task
 * Manager. First as the X server knows it: the process at the other end of the
 * client's connection (X-Resource 1.2, QueryClientIds), which is right for a
 * sandboxed application too, whose own number is that of its sandbox. Else as
 * the application says (_NET_WM_PID), if it runs on this host
 * (WM_CLIENT_MACHINE). 0: not known. libxcb-res is not linked for one request. */
uint32_t wm_pid(xcb_window_t w)
{
    static xcb_extension_t xres_id = {"X-Resource", 0};
    static const xcb_protocol_request_t request = {1, &xres_id, 4 /* QueryClientIds */, 0};
    const xcb_query_extension_reply_t *xres = xcb_get_extension_data(wm_conn, &xres_id);
    xcb_get_property_reply_t *r;
    uint32_t pid = 0;

    if (xres && xres->present)
    {
        /* one spec: any resource of the client, LocalClientPID (2) */
        struct { uint8_t major, minor; uint16_t length; uint32_t count, client, mask; } out = {0, 0, 0, 1, w, 2};
        struct iovec parts[3];
        xcb_generic_error_t *error = NULL;
        uint32_t *reply;
        parts[2].iov_base = &out;
        parts[2].iov_len = sizeof(out);
        reply = xcb_wait_for_reply(wm_conn, xcb_send_request(wm_conn, XCB_REQUEST_CHECKED, parts + 2, &request), &error);
        /* the reply's header (its length at 1, the count of ids at 2), then for
         * each id its spec (client, mask), the length of its value in bytes, the value */
        if (reply && reply[2] >= 1 && reply[1] >= 4 && (reply[9] & 2) && reply[10] >= 4) pid = reply[11];
        free(reply);
        free(error);
        if (pid) return pid;
    }
    r = wm_property(w, wm_atom._NET_WM_PID, XCB_ATOM_CARDINAL, 1);
    if (r && r->type == XCB_ATOM_CARDINAL && r->format == 32 && xcb_get_property_value_length(r) == 4)
        pid = *(uint32_t *)xcb_get_property_value(r);
    free(r);
    if (pid)
    {
        char host[256] = "";
        int same = 0;
        gethostname(host, sizeof(host) - 1);
        r = wm_property(w, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_STRING, 64);
        if (r && r->type == XCB_ATOM_STRING && r->format == 8)
        {
            int length = xcb_get_property_value_length(r);
            same = length && (size_t)length == strlen(host) && !memcmp(xcb_get_property_value(r), host, length);
        }
        free(r);
        if (!same) pid = 0;
    }
    return pid;
}

/* --- What a window manager does -------------------------------------------- */
void wm_message(xcb_window_t w, xcb_atom_t type, const uint32_t data[5])
{
    xcb_client_message_event_t e = {0};
    e.response_type = XCB_CLIENT_MESSAGE;
    e.format = 32;
    e.window = w;
    e.type = type;
    memcpy(e.data.data32, data, sizeof(e.data.data32));
    SENT(xcb_send_event(wm_conn, 0, w, 0, (const char *)&e));
}

void wm_tell(xcb_window_t w, xcb_atom_t protocol, xcb_timestamp_t time)
{
    /* A ping comes back with the window in it. */
    const uint32_t data[5] = {protocol, time, protocol == wm_atom._NET_WM_PING ? w : 0};
    wm_message(w, wm_atom.WM_PROTOCOLS, data);
}

void wm_placed(xcb_window_t w, int x, int y, int width, int height, int border)
{
    xcb_configure_notify_event_t e = {0};
    e.response_type = XCB_CONFIGURE_NOTIFY;
    e.event = e.window = w;
    e.x = x;
    e.y = y;
    e.width = width;
    e.height = height;
    e.border_width = border;
    SENT(xcb_send_event(wm_conn, 0, w, XCB_EVENT_MASK_STRUCTURE_NOTIFY, (const char *)&e));
}

void wm_focus(xcb_window_t w, unsigned flags, xcb_timestamp_t time)
{
    if (flags & WM_TAKES_KEYS) wm_tell(w, wm_atom.WM_TAKE_FOCUS, time);
    if (!(flags & WM_NO_KEYS)) SENT(xcb_set_input_focus(wm_conn, XCB_INPUT_FOCUS_PARENT, w, time));
}

int wm_close(xcb_window_t w)
{
    if (!wm_has(w, wm_atom.WM_PROTOCOLS, wm_atom.WM_DELETE_WINDOW))
    {
        SENT(xcb_kill_client(wm_conn, w));
        return 0;
    }
    wm_tell(w, wm_atom.WM_DELETE_WINDOW, XCB_CURRENT_TIME);
    return 1;
}

xcb_window_t wm_answer(const xcb_client_message_event_t *event)
{
    return event->type == wm_atom.WM_PROTOCOLS && event->window == wm_root && event->format == 32 &&
           event->data.data32[0] == wm_atom._NET_WM_PING ? event->data.data32[2] : XCB_NONE;
}

int wm_kill(xcb_window_t w, uint32_t expected)
{
    /* Asked anew: the number of a process that ended may be another one's by now. */
    const uint32_t pid = wm_pid(w);
    if (pid <= 1 || pid > INT32_MAX || (expected && pid != expected) || (pid_t)pid == getpid() || (pid_t)pid == getppid())
    {
        fprintf(stderr, "window manager: process %u of window %x is not ended (%u was meant)\n", pid, w, expected);
        return 0;
    }
    fprintf(stderr, "window manager: process %u of window %x is ended\n", pid, w);
    return !kill((pid_t)pid, SIGKILL);
}

void wm_grab_clicks(xcb_window_t w)
{
    /* Mod2 is Num Lock: a grab is for exactly these modifiers. */
    static const uint16_t locks[] = {0, XCB_MOD_MASK_LOCK, XCB_MOD_MASK_2, XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2};
    static const uint16_t held[] = {0, XCB_MOD_MASK_SHIFT, XCB_MOD_MASK_CONTROL, XCB_MOD_MASK_1};
    for (int button = 1; button <= 3; button++)
        for (int i = 0; i < 4; i++)
            for (int k = 0; k < 4; k++)
                SENT(xcb_grab_button(wm_conn, 0, w, XCB_EVENT_MASK_BUTTON_PRESS, XCB_GRAB_MODE_SYNC, XCB_GRAB_MODE_ASYNC,
                                     XCB_NONE, XCB_NONE, button, locks[i] | held[k]));
}

void wm_pass_click(int button, xcb_timestamp_t time)
{
    /* The program gets the press after the selected text is gone, and xterm's
     * older buffer too. */
    if (button == 2)
    {
        SENT(xcb_set_selection_owner(wm_conn, XCB_NONE, XCB_ATOM_PRIMARY, XCB_CURRENT_TIME));
        SENT(xcb_delete_property(wm_conn, wm_root, XCB_ATOM_CUT_BUFFER0));
    }
    SENT(xcb_allow_events(wm_conn, XCB_ALLOW_REPLAY_POINTER, time));
}

int wm_drag_edges(uint32_t direction)
{
    /* 0 to 7 the edges clockwise from the top left, 8 move, 9 size and 10
     * move from the keyboard. */
    static const int edges[] = {WM_LEFT | WM_TOP, WM_TOP, WM_RIGHT | WM_TOP, WM_RIGHT, WM_RIGHT | WM_BOTTOM,
                                WM_BOTTOM, WM_LEFT | WM_BOTTOM, WM_LEFT, 0, WM_RIGHT | WM_BOTTOM, 0};
    return direction < sizeof(edges) / sizeof(*edges) ? edges[direction] : -1;
}

int wm_drag_start(const uint32_t values[5], struct wm_drag *drag)
{
    const uint32_t direction = values[2];
    uint32_t button = values[3];
    if (wm_drag_edges(direction) < 0 || button > 5) return 0;
    xcb_grab_pointer_reply_t *grab =
        REPLY(grab_pointer, xcb_grab_pointer(wm_conn, 0, wm_root,
                                             XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                                                 XCB_EVENT_MASK_POINTER_MOTION,
                                             XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC, XCB_NONE, XCB_NONE,
                                             XCB_CURRENT_TIME));
    const int grabbed = grab && grab->status == XCB_GRAB_STATUS_SUCCESS;
    free(grab);
    if (!grabbed) return 0;
    /* A quick click is over before its request comes: no release would end
     * the drag. */
    xcb_query_pointer_reply_t *pointer = REPLY(query_pointer, xcb_query_pointer(wm_conn, wm_root));
    if (direction >= 9) button = 0;
    else
        for (uint32_t i = 1; !button && pointer && i <= 5; i++)
            if (pointer->mask & XCB_BUTTON_MASK_1 << (i - 1)) button = i;
    if (!pointer || (direction < 9 && (!button || !(pointer->mask & XCB_BUTTON_MASK_1 << (button - 1)))))
    {
        free(pointer);
        SENT(xcb_ungrab_pointer(wm_conn, XCB_CURRENT_TIME));
        return 0;
    }
    drag->edges = wm_drag_edges(direction);
    drag->button = button;
    drag->at[0] = pointer->root_x;
    drag->at[1] = pointer->root_y;
    drag->from[0] = button ? (int32_t)values[0] : pointer->root_x;
    drag->from[1] = button ? (int32_t)values[1] : pointer->root_y;
    free(pointer);
    return 1;
}
