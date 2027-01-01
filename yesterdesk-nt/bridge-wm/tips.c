/* The tips of Linux programs, as Windows shows its own: without the pixels at
 * their corners that the theme leaves out, and with a shadow.
 *
 * Nothing blends windows here. A tip that leaves pixels to what is under it
 * shows black there (GTK) or its background (Qt), so the WM cuts them out of
 * the window. The shadow is a window under the tip with a darkened copy of the
 * screen, as Wine makes for Windows programs (winex11-external-drop-shadow).
 *
 * session/look-theme.cpp puts _YESTERDESK_NT_TIP on the root window: 1 when
 * Windows shows shadows, 1 when it rounds their colors, and for each row from
 * the top the pixels to cut at either end. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <xcb/shape.h>
#include "../../yesterdesk-shared/wm/engine.h"
#include "tips.h"

#define DEEP 5          /* of the shadow, in pixels */
#define MAX_ROWS 16

#define FIRST_FRAME 100 /* ms */

/* GTK 4 calls each of its popups a menu. In our theme only its tips leave pixels
 * to what is under them, and so name no opaque region. The others name theirs
 * with their first frame, after they are shown: tip_named() takes back what one
 * that is later than this got. Programs with portal/gtk4_module.c say
 * which is which, and do not come here. */
static struct { xcb_window_t window; int64_t until; } popup;

/* shortcut: one tip at a time, as programs show them; a list if two ever need shadows */
static struct { xcb_window_t window, shadow[2]; int place[4], cut; } tip;

static xcb_atom_t atom(const char *name)
{
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(wm_conn, xcb_intern_atom(wm_conn, 0, strlen(name), name), NULL);
    xcb_atom_t a = r ? r->atom : XCB_NONE;
    free(r);
    return a;
}

/* The strip right of the tip (PART 0) or below it (1). The numbers are XP's,
 * measured for Wine's patch. */
static xcb_window_t shadow(int part, int x, int y, int width, int height, int rounds)
{
    static const float edge[DEEP] = {0.442f, 0.328f, 0.168f, 0.055f, 0.012f};
    static const float fade[6] = {0.113f, 0.339f, 0.663f, 0.885f, 0.975f, 1.0f};
    static const float corner[DEEP] = {0.882f, 0.665f, 0.337f, 0.118f, 0.018f};
    int left = x < 0 ? -x : 0, top = y < 0 ? -y : 0;
    int cx = width - left, cy = height - top;
    if (x + width > wm_screen->width_in_pixels) cx -= x + width - wm_screen->width_in_pixels;
    if (y + height > wm_screen->height_in_pixels) cy -= y + height - wm_screen->height_in_pixels;
    if (cx <= 0 || cy <= 0) return 0;

    xcb_get_image_reply_t *image = xcb_get_image_reply(wm_conn, xcb_get_image(wm_conn, XCB_IMAGE_FORMAT_Z_PIXMAP, wm_root,
                                                       x + left, y + top, cx, cy, ~0u), NULL);
    /* 32 bits a pixel, or no shadow */
    if (!image || image->depth != wm_screen->root_depth || xcb_get_image_data_length(image) != cx * cy * 4)
    {
        free(image);
        return 0;
    }
    uint32_t *dots = (uint32_t *)xcb_get_image_data(image);
    for (int k = 0; k < cy; k++)
        for (int i = 0; i < cx; i++)
        {
            int across = part ? k + top : i + left, along = part ? i + left : k + top;
            float dark = along < 6 ? fade[along] : 1.0f;
            if (!part && along >= height - DEEP) dark = fminf(dark, corner[along - (height - DEEP)]);
            double keep = 1.0 - (double)edge[across] * dark;
            uint32_t *dot = &dots[k * cx + i], out = *dot & 0xff000000;
            for (int shift = 0; shift < 24; shift += 8)
                out |= (uint32_t)((*dot >> shift & 255) * keep + (rounds ? 0.5 : 0.0)) << shift;
            *dot = out;
        }
    xcb_pixmap_t pixmap = xcb_generate_id(wm_conn);
    xcb_gcontext_t gc = xcb_generate_id(wm_conn);
    xcb_create_pixmap(wm_conn, image->depth, pixmap, wm_root, cx, cy);
    xcb_create_gc(wm_conn, gc, pixmap, 0, NULL);
    xcb_put_image(wm_conn, XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, gc, cx, cy, 0, 0, 0, image->depth, cx * cy * 4, (uint8_t *)dots);
    xcb_free_gc(wm_conn, gc);
    free(image);

    xcb_window_t w = xcb_generate_id(wm_conn);
    xcb_create_window(wm_conn, XCB_COPY_FROM_PARENT, w, wm_root, x + left, y + top, cx, cy, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      XCB_COPY_FROM_PARENT, XCB_CW_BACK_PIXMAP | XCB_CW_OVERRIDE_REDIRECT, (uint32_t[]){pixmap, 1});
    xcb_free_pixmap(wm_conn, pixmap);
    xcb_shape_rectangles(wm_conn, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_INPUT, XCB_CLIP_ORDERING_UNSORTED, w, 0, 0, 0, NULL); /* clicks go through */
    xcb_configure_window(wm_conn, w, XCB_CONFIG_WINDOW_SIBLING | XCB_CONFIG_WINDOW_STACK_MODE,
                         (uint32_t[]){tip.window, XCB_STACK_MODE_BELOW});
    xcb_map_window(wm_conn, w);
    return w;
}

static void drop_shadows(void)
{
    for (int i = 0; i < 2; i++)
    {
        if (tip.shadow[i]) xcb_destroy_window(wm_conn, tip.shadow[i]);
        tip.shadow[i] = 0;
    }
}

static void cut_corners(const uint32_t *cut, int rows)
{
    xcb_rectangle_t parts[2 * MAX_ROWS + 1];
    int n = 0, width = tip.place[2], height = tip.place[3];
    if (rows > MAX_ROWS) rows = MAX_ROWS;
    while (rows && !cut[rows - 1]) rows--;
    if (!tip.cut)
    {
        /* One that cut itself (GTK 2, Firefox) stays as it is. */
        xcb_shape_query_extents_reply_t *r = xcb_shape_query_extents_reply(wm_conn, xcb_shape_query_extents(wm_conn, tip.window), NULL);
        int own = !r || r->bounding_shaped;
        free(r);
        if (own) return;
    }
    for (int i = 0; i < rows; i++)
        if (2 * (int)cut[i] >= width || 2 * rows >= height) return;
    if (!rows) return;
    for (int i = 0; i < rows; i++)
    {
        parts[n++] = (xcb_rectangle_t){cut[i], i, width - 2 * cut[i], 1};
        parts[n++] = (xcb_rectangle_t){cut[i], height - 1 - i, width - 2 * cut[i], 1};
    }
    parts[n++] = (xcb_rectangle_t){0, rows, width, height - 2 * rows};
    xcb_shape_rectangles(wm_conn, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_BOUNDING, XCB_CLIP_ORDERING_UNSORTED, tip.window, 0, 0, n, parts);
    tip.cut = 1;
}

static void dress(void)
{
    static xcb_atom_t look;
    uint32_t *values;
    int count, x = tip.place[0], y = tip.place[1], width = tip.place[2], height = tip.place[3];

    drop_shadows();
    if (!look) look = atom("_YESTERDESK_NT_TIP");
    xcb_get_property_reply_t *r = wm_values(wm_root, look, &values, &count);
    if (count >= 2)
    {
        cut_corners(values + 2, count - 2);
        if (values[0])
        {
            tip.shadow[0] = shadow(0, x + width, y + DEEP, DEEP, height, values[1]);
            tip.shadow[1] = shadow(1, x + DEEP, y + height, width - DEEP, DEEP, values[1]);
        }
    }
    free(r);
}

static int present(xcb_window_t w, xcb_atom_t property)
{
    xcb_get_property_reply_t *r = wm_property(w, property, XCB_GET_PROPERTY_TYPE_ANY, 1);
    int found = r && r->type != XCB_ATOM_NONE;
    free(r);
    return found;
}

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void take(xcb_window_t w)
{
    xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(wm_conn, xcb_get_geometry(wm_conn, w), NULL);
    if (!g) return;
    if (tip.window != w) tip.cut = 0;
    tip.window = w;
    memcpy(tip.place, (int[]){g->x, g->y, g->width, g->height}, sizeof(tip.place));
    free(g);
    dress();
}

void tip_shown(xcb_window_t w)
{
    static xcb_atom_t type, menu, gtk4;
    if (!type)
    {
        type = atom("_NET_WM_WINDOW_TYPE_TOOLTIP");
        menu = atom("_NET_WM_WINDOW_TYPE_MENU");
        gtk4 = atom("_NET_WM_USER_TIME_WINDOW"); /* not in the menus of other toolkits */
    }
    /* Wine cuts and shades those of Windows programs. */
    if (present(w, wm_atom._YESTERDESK_NT_CLASS)) return;
    if (wm_has(w, wm_atom._NET_WM_WINDOW_TYPE, type)) take(w);
    else if (wm_has(w, wm_atom._NET_WM_WINDOW_TYPE, menu) && present(w, gtk4))
    {
        xcb_change_window_attributes(wm_conn, w, XCB_CW_EVENT_MASK, (uint32_t[]){XCB_EVENT_MASK_PROPERTY_CHANGE});
        popup.window = w;
        popup.until = now_ms() + FIRST_FRAME;
    }
}

static xcb_atom_t opaque_region(void)
{
    static xcb_atom_t opaque;
    if (!opaque) opaque = atom("_NET_WM_OPAQUE_REGION");
    return opaque;
}

void tip_named(xcb_window_t w, xcb_atom_t property)
{
    if (!w || w != tip.window || property != opaque_region()) return;
    if (tip.cut) xcb_shape_mask(wm_conn, XCB_SHAPE_SO_SET, XCB_SHAPE_SK_BOUNDING, w, 0, 0, XCB_NONE);
    tip_gone(w);
}

int tips_wait(int wait)
{
    if (!popup.window) return wait;
    int64_t left = popup.until - now_ms();
    if (left > 0) return wait < 0 || left < wait ? (int)left : wait;
    if (!present(popup.window, opaque_region())) take(popup.window);
    popup.window = 0;
    return wait;
}

void tip_moved(xcb_window_t w, int x, int y, int width, int height)
{
    int place[4] = {x, y, width, height};
    if (!tip.window || w != tip.window || !memcmp(place, tip.place, sizeof(place))) return;
    memcpy(tip.place, place, sizeof(place));
    dress();
}

void tip_gone(xcb_window_t w)
{
    if (w == popup.window) popup.window = 0;
    if (!tip.window || w != tip.window) return;
    drop_shadows();
    tip.window = 0;
}
