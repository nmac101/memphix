/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Windows made here, read back as a window manager reads them. Needs an X
 * display without one:
 *   cc -std=gnu11 -o test_engine test_engine.c engine.c -lxcb -lm && xvfb-run ./test_engine */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "engine.h"

static xcb_connection_t *other; /* the program whose windows they are */
static int failed;
#define CHECK(what) do { if (!(what)) { printf("line %d: %s\n", __LINE__, #what); failed = 1; } } while (0)

static xcb_window_t window(void)
{
    const xcb_window_t w = xcb_generate_id(other);
    xcb_create_window(other, XCB_COPY_FROM_PARENT, w, wm_root, 0, 0, 100, 80, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      XCB_COPY_FROM_PARENT, 0, NULL);
    return w;
}
static void put(xcb_window_t w, xcb_atom_t atom, xcb_atom_t type, int format, int count, const void *data)
{
    xcb_change_property(other, XCB_PROP_MODE_REPLACE, w, atom, type, format, count, data);
}
static struct wm_wish wish(xcb_window_t w, int x)
{
    struct wm_wish result;
    free(xcb_get_input_focus_reply(other, xcb_get_input_focus(other), NULL)); /* all it sent is done */
    wm_read(w, x, 0, &result);
    return result;
}
static unsigned with(xcb_atom_t atom, xcb_atom_t type, int count, const uint32_t *data)
{
    const xcb_window_t w = window();
    put(w, atom, type, 32, count, data);
    return wish(w, 0).flags;
}
#define WITH(atom, type, ...) with(atom, type, sizeof((uint32_t[]){__VA_ARGS__}) / 4, (uint32_t[]){__VA_ARGS__})

static void places(void)
{
    const int frame[4] = {4, 4, 30, 4}, none[4] = {0}, area[4] = {0, 0, 640, 450}, least[2] = {0, 500};
    int large[4] = {50, 60, 900, 700}, kept[4] = {50, 60, 200, 100}, away[4] = {600, -20, 200, 100}, tall[4] = {0, 0, 100, 600};
    wm_fit(large, frame, area, none, 1);
    CHECK(large[0] == 4 && large[1] == 30 && large[2] == 632 && large[3] == 416);
    wm_fit(kept, frame, area, none, 1);
    CHECK(kept[0] == 50 && kept[1] == 60 && kept[2] == 200 && kept[3] == 100);
    wm_fit(away, frame, area, none, 1);
    CHECK(away[0] == 436 && away[1] == 30);
    away[0] = 600, away[1] = -20;
    wm_fit(away, frame, area, none, 0);
    CHECK(away[0] == 600 && away[1] == 30);
    /* No smaller than it can be, and then its title bar is what stays seen. */
    wm_fit(tall, frame, area, least, 1);
    CHECK(tall[3] == 500 && tall[1] == 30);
}

static void sizes(void)
{
    CHECK(wm_allowed(305, 20, 0, 4, 10) == 304 && wm_allowed(7, 20, 0, 4, 10) == 20 && wm_allowed(305, 0, 300, 0, 0) == 300);
    CHECK(wm_allowed(-5, 0, 0, 0, 0) == 1 && wm_allowed(305, 0, 0, 0, 0) == 305);
}

static void wishes(void)
{
    const xcb_atom_t motif = wm_atom._MOTIF_WM_HINTS, type = wm_atom._NET_WM_WINDOW_TYPE;
    const xcb_window_t plain = window(), owned = window();
    struct wm_wish result = wish(plain, 0);
    CHECK(!result.flags && !result.owner && !result.least[0]);
    put(owned, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 32, 1, &plain);
    result = wish(owned, 0);
    CHECK(result.owner == plain && result.flags == WM_UNLISTED);
    put(owned, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 32, 1, &wm_root);
    result = wish(owned, 0);
    CHECK(!result.owner && result.flags == WM_UNLISTED);
    /* Motif: the list, and with "all" what is not wanted */
    CHECK(WITH(motif, motif, 2, 0, 0) == WM_PLAIN);
    CHECK(WITH(motif, motif, 2, 0, 2) == WM_PLAIN);     /* a border alone */
    CHECK(WITH(motif, motif, 2, 0, 10) == 0);
    CHECK(WITH(motif, motif, 2, 0, 1) == 0);
    CHECK(WITH(motif, motif, 2, 0, 9) == WM_PLAIN);     /* all but the title */
    CHECK(WITH(motif, motif, 1, 0, 0) == 0);            /* says nothing about it */
    CHECK(WITH(type, XCB_ATOM_ATOM, wm_atom._NET_WM_WINDOW_TYPE_SPLASH) == WM_BARE);
    CHECK(WITH(type, XCB_ATOM_ATOM, wm_atom._NET_WM_WINDOW_TYPE_DIALOG) == WM_UNLISTED);
    CHECK(WITH(wm_atom._NET_WM_STATE, XCB_ATOM_ATOM, wm_atom._NET_WM_STATE_MODAL) == WM_MODAL);
    CHECK(WITH(XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 1, 0, 0, 0, 0, 0, 0, 0, 0) == WM_NO_KEYS);
    CHECK(!WM_WANTS_KEYS(WM_NO_KEYS) && WM_WANTS_KEYS(WM_NO_KEYS | WM_TAKES_KEYS) && WM_WANTS_KEYS(0));
    CHECK(WITH(wm_atom.WM_PROTOCOLS, XCB_ATOM_ATOM, wm_atom.WM_DELETE_WINDOW, wm_atom.WM_TAKE_FOCUS) == WM_TAKES_KEYS);
    {
        const uint32_t hints[18] = {4 | 16 | 32, 0, 0, 0, 0, 300, 200, 300, 200};
        put(plain, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 32, 18, hints);
        CHECK(wish(plain, 0).flags == WM_FIXED);        /* "placed" at 0,0 is no place */
        const uint32_t cells[18] = {16 | 64 | 256, 0, 0, 0, 0, 24, 30, 0, 0, 6, 13, 0, 0, 0, 0, 4, 4};
        put(owned, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 32, 18, cells);
        result = wish(owned, 0);
        CHECK(result.least[0] == 24 && result.base[1] == 4 && result.step[0] == 6 && result.step[1] == 13 && !result.most[0]);
        CHECK(wish(plain, 7).flags == (WM_FIXED | WM_PLACED) && wish(plain, 7).least[1] == 200);
    }
}

static void texts(void)
{
    const xcb_window_t w = window();
    char *text;
    put(w, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, 4, "Caf\xe9");
    put(w, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, 12, "xterm\0XTerm\0");
    wish(w, 0);
    CHECK(!strcmp(text = wm_title(w, "\t"), "Caf\xc3\xa9"));
    free(text);
    CHECK(!strcmp(text = wm_class(w), "XTerm"));
    free(text);
    put(w, wm_atom._NET_WM_NAME, wm_atom.UTF8_STRING, 8, 5, "\xe2\x82\xac\t\xff");
    wish(w, 0);
    CHECK(!strcmp(text = wm_title(w, "\t"), "\xe2\x82\xac \xef\xbf\xbd"));
    free(text);
    CHECK(wm_pid(w) == (uint32_t)getpid());
}

static void icons(void)
{
    const xcb_window_t tray = window(), iconic = window();
    const uint32_t embed[2] = {0, 1};
    struct wm_image image;
    CHECK(!wm_is_tray_icon(tray, 24, 24) && !wm_icon(iconic, 16, &image));
    put(tray, wm_atom._XEMBED_INFO, wm_atom._XEMBED_INFO, 32, 2, embed);
    /* A pixmap of 32 x 32, as xterm and xcalc give: white on black */
    const xcb_pixmap_t picture = xcb_generate_id(other);
    const xcb_gcontext_t gc = xcb_generate_id(other);
    const uint32_t white = wm_screen->white_pixel, hints[9] = {4, 0, 0, picture};
    const xcb_rectangle_t all = {0, 0, 32, 32};
    xcb_create_pixmap(other, wm_screen->root_depth, picture, wm_root, 32, 32);
    xcb_create_gc(other, gc, picture, XCB_GC_FOREGROUND, &white);
    xcb_poly_fill_rectangle(other, picture, gc, 1, &all);
    put(iconic, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 32, 9, hints);
    wish(iconic, 0);
    CHECK(wm_is_tray_icon(tray, 24, 24));
    CHECK(wm_icon(iconic, 32, &image) && image.width == 32 && image.pixels[40] == 0xffffffff);
    free(image.pixels);
    CHECK(wm_icon(iconic, 16, &image) && image.width == 32);
    wm_shrink(&image, 16);
    CHECK(image.width == 16 && image.pixels[40] == 0xffffffff);
    free(image.pixels);
}

int main(void)
{
    int screen;
    xcb_connection_t *conn = xcb_connect(NULL, &screen);
    other = xcb_connect(NULL, NULL);
    if (xcb_connection_has_error(conn) || xcb_connection_has_error(other) || !wm_open(conn, screen) || !wm_take("test", 1))
        return puts("no display, or it has a window manager"), 1;
    places();
    sizes();
    wishes();
    texts();
    icons();
    if (!failed) puts("the window manager engine: ok");
    return failed;
}
