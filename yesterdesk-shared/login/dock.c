/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Dock of the login screen (LOGIN-SCREEN.md): which Windows to log in to.
 *
 *   dock CURRENT NAME=1|0...   CURRENT: the one whose logon is shown, or - for
 *                              none, which keeps the Dock open. 1: it is installed
 *   dock --picture FILE WIDTH HEIGHT X Y CURRENT NAME=1|0...   for tests: how it
 *                              looks open, with the pointer at X Y
 *
 * The Windows key opens and closes it over any logon screen. Ctrl+Tab goes to the
 * next installed one without it. What was chosen goes to the standard output:
 * "go NAME" or "install NAME". The logos are drawn here; none is Microsoft's file. */
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <cairo-xlib.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "res.h"

#define COUNT(a) (int)(sizeof(a) / sizeof *(a))
enum { MOST = 8, STEP = 16 /* ms between two pictures */ };
#define GROWTH 0.7   /* an icon under the pointer is this much larger */

static double size;   /* of an icon at rest */
static int width, height, top;   /* of the strip at the bottom of the screen that the Dock has */

typedef struct {   /* BITMAPINFOHEADER */
    guint32 size;
    gint32 width, height;
    guint16 planes, bits;
    guint32 compression, bytes;
    gint32 across, down;
    guint32 used, important;
} BitmapHeader;

/* ---- the logos, in a square of 1 ------------------------------------------------------------ */

static void color(cairo_pattern_t *p, double at, unsigned rgb, double alpha)
{
    cairo_pattern_add_color_stop_rgba(p, at, (rgb >> 16) / 255., (rgb >> 8 & 255) / 255., (rgb & 255) / 255., alpha);
}

/* Fills the path from FROM at the height Y0 to TO at Y1. */
static void shade(cairo_t *c, double y0, double y1, unsigned from, unsigned to)
{
    cairo_pattern_t *p = cairo_pattern_create_linear(0, y0, 0, y1);
    color(p, 0, from, 1), color(p, 1, to, 1);
    cairo_set_source(c, p);
    cairo_fill(c);
    cairo_pattern_destroy(p);
}

static void box(cairo_t *c, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(c);
    cairo_arc(c, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(c, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(c, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(c, x + r, y + r, r, M_PI, M_PI * 1.5);
    cairo_close_path(c);
}

/* Where a point of a flag in the wind is: X and Y from 0 to 1 in it, its poles leaning by LEAN. */
typedef struct { double x, y, w, h, lean, wave; } Flag;

static void at(cairo_t *c, const Flag *f, double x, double y)
{
    double down = y - f->wave * sin(2 * M_PI * x);
    cairo_line_to(c, f->x + f->w * x - f->lean * (down - .5), f->y + f->h * down);
}

static void cloth(cairo_t *c, const Flag *f, double x0, double y0, double x1, double y1)
{
    cairo_new_path(c);
    for (int i = 0; i <= 16; i++)
        at(c, f, x0 + (x1 - x0) * i / 16, y0);
    for (int i = 16; i >= 0; i--)
        at(c, f, x0 + (x1 - x0) * i / 16, y1);
    cairo_close_path(c);
}

/* The four panes with GAP between them. The colors: at the edge, in the light, in the shadow. */
enum { ACROSS, FROM_CENTER };
static void panes(cairo_t *c, const Flag *f, double edge, double gap, const unsigned colors[4][3], int light)
{
    for (int i = 0; i < 4; i++) {
        double x0 = i % 2 ? .5 + gap / 2 : edge, x1 = i % 2 ? 1 - edge : .5 - gap / 2, y0 = i / 2 ? .5 + gap / 2 : edge, y1 = i / 2 ? 1 - edge : .5 - gap / 2;
        double left = f->x + f->w * x0 - f->lean * (i / 2 ? .25 : -.25), middle = f->x + f->w / 2, center = f->y + f->h / 2;
        cairo_pattern_t *p;
        cloth(c, f, x0, y0, x1, y1);
        if (light == ACROSS) {
            p = cairo_pattern_create_linear(left, 0, left + f->w * (x1 - x0), f->h * .08);
            color(p, 0, colors[i][0], 1), color(p, .38, colors[i][1], 1), color(p, 1, colors[i][2], 1);
        } else {
            p = cairo_pattern_create_radial(middle, center, 0, middle, center, f->w * .62);
            color(p, 0, colors[i][1], 1), color(p, .55, colors[i][0], 1), color(p, 1, colors[i][2], 1);
        }
        cairo_set_source(c, p);
        cairo_fill(c);
        cairo_pattern_destroy(p);
    }
}

/* The file NAME of the login screen's own copies of Windows files, or NULL. */
static char *copy_of(const char *name)
{
    const char *folder = getenv("YESTERDESK_LOGOS");
    return folder ? g_build_filename(folder, name, NULL) : NULL;
}

/* The logo in the files of Windows 98, or NULL. */
static cairo_surface_t *real_98(void)
{
    char *file = copy_of("logo.gif");
    GdkPixbuf *given = file ? gdk_pixbuf_new_from_file(file, NULL) : NULL, *pixbuf = given ? gdk_pixbuf_add_alpha(given, FALSE, 0, 0, 0) : NULL;
    g_free(file);
    if (!pixbuf)
        return NULL;
    int w = gdk_pixbuf_get_width(pixbuf), h = gdk_pixbuf_get_height(pixbuf);
    cairo_surface_t *flag = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    for (int y = 0; y < h; y++) {
        const guchar *from = gdk_pixbuf_get_pixels(pixbuf) + y * gdk_pixbuf_get_rowstride(pixbuf);
        unsigned *to = (unsigned *)(cairo_image_surface_get_data(flag) + y * cairo_image_surface_get_stride(flag));
        for (int x = 0; x < w; x++, from += 4)
            if (!from[3])
                to[x] = 0;
            else if (!from[0] && from[1] == from[2])   /* the edge, mixed with the teal it was made for */
                to[x] = (unsigned)(255 - MIN(from[1], 153) * 255 / 153) << 24;
            else
                to[x] = 255u << 24 | (unsigned)from[0] << 16 | (unsigned)from[1] << 8 | from[2];
    }
    cairo_surface_mark_dirty(flag);
    g_object_unref(given), g_object_unref(pixbuf);
    return flag;
}

/* The W x H pixels at X, Y of bitmap NUMBER in FILE, or NULL if it is not one of FULL_W x FULL_H. */
static cairo_surface_t *bitmap(const char *name, guint32 number, int full_w, int full_h, int x0, int y0, int w, int h)
{
    char *file = copy_of(name);
    Resources *resources = file ? res_open(file) : NULL;
    gsize length = 0;
    const guint8 *data = resources ? res_find(resources, RT_BITMAP, number, &length) : NULL;
    cairo_surface_t *s = NULL;
    BitmapHeader head;
    g_free(file);
    if (data && length > sizeof head) {
        memcpy(&head, data, sizeof head);
        gsize colors = head.bits == 8 ? head.used ? head.used : 256 : 0, line = ((gsize)full_w * head.bits / 8 + 3) & ~(gsize)3;
        if (head.size == sizeof head && head.width == full_w && head.height == full_h && !head.compression && (head.bits == 8 || head.bits == 32) &&
            colors <= 256 && length >= sizeof head + colors * 4 + line * full_h) {
            s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
            for (int y = 0; y < h; y++) {
                const guint8 *from = data + sizeof head + colors * 4 + line * (full_h - 1 - y0 - y);
                unsigned *to = (unsigned *)(cairo_image_surface_get_data(s) + y * cairo_image_surface_get_stride(s));
                for (int x = 0; x < w; x++)
                    if (colors)
                        memcpy(to + x, data + sizeof head + MIN(from[x0 + x], colors - 1) * 4, 4);
                    else
                        memcpy(to + x, from + (x0 + x) * 4, 4);
            }
        }
    }
    if (resources)
        res_free(resources);
    return s;
}

/* The flag of its logon screen saver, where it is on black. */
static cairo_surface_t *real_xp(void)
{
    cairo_surface_t *s = bitmap("screens/xp/cpl/logon.scr", 201, 275, 174, 94, 0, 113, 99);
    for (int y = 0; s && y < 99; y++) {
        unsigned *row = (unsigned *)(cairo_image_surface_get_data(s) + y * cairo_image_surface_get_stride(s));
        for (int x = 0; x < 113; x++) {
            unsigned r = row[x] >> 16 & 255, g = row[x] >> 8 & 255, b = row[x] & 255, most = MAX(r, MAX(g, b)), least = MIN(r, MIN(g, b));
            /* What is gray is the TM sign. The darkest color of the flag has about 85; less is an edge. */
            row[x] = most - least < 12 ? 0 : MIN(most * 3, 255) << 24 | (row[x] & 0xffffff);
        }
    }
    if (s)
        cairo_surface_mark_dirty(s);
    return s;
}

/* The Start button, without the light that it throws on the taskbar around it. */
static cairo_surface_t *real_7(void)
{
    cairo_surface_t *s = bitmap("screens/win7/shell/explorer.exe", 6804, 106, 318, 21, 23, 64, 64);
    if (!s)
        return NULL;
    cairo_surface_mark_dirty(s);
    cairo_t *c = cairo_create(s);
    cairo_rectangle(c, 0, 0, 64, 64);
    cairo_new_sub_path(c);
    cairo_arc(c, 32, 32, 32, 0, 2 * M_PI);
    cairo_set_fill_rule(c, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_set_operator(c, CAIRO_OPERATOR_DEST_OUT);
    cairo_fill(c);
    cairo_destroy(c);
    return s;
}

/* Paints what FIND finds, as large as fits; false when it is not there. */
static int paint_real(cairo_t *c, cairo_surface_t *(*find)(void), double x, double y, double largest)
{
    cairo_surface_t *s = find();
    if (!s)
        return 0;
    int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s);
    double scale = largest / MAX(w, h);
    cairo_save(c);
    cairo_translate(c, x + (largest - w * scale) / 2, y);
    cairo_scale(c, scale, scale);
    cairo_set_source_surface(c, s, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(c), CAIRO_FILTER_BEST);
    cairo_paint(c);
    cairo_restore(c);
    cairo_surface_destroy(s);
    return 1;
}

/* A piece of the same logo, in its pixels: ROUND is how much its edges bend. */
static void piece(cairo_t *c, double x, double y, double w, double h, double round, unsigned light, unsigned dark)
{
    for (int i = 0; i <= 12; i++)
        cairo_line_to(c, x + w * i / 12, y + round * i * i / 144);
    for (int i = 12; i >= 0; i--)
        cairo_line_to(c, x + w * i / 12 - h * .39, y + h + round * i * i / 144);
    cairo_close_path(c);
    cairo_pattern_t *p = cairo_pattern_create_linear(x - h * .2, 0, x + w, 0);
    color(p, 0, dark, 1), color(p, .45, light, 1), color(p, 1, dark, 1);
    cairo_set_source(c, p);
    cairo_fill(c);
    cairo_pattern_destroy(p);
}

static void drawn_flag(cairo_t *c)
{
    static const struct { double x, y, w, h; } COLUMNS[] = {{125, 36, 19, 17.5}, {104, 34, 18, 13}, {89, 28, 13.5, 10.5}, {73, 20, 11, 8.5}, {60, 10, 10, 7}, {47, 0, 7.5, 6.5}};
    for (int column = 0; column < COUNT(COLUMNS); column++)
        for (int row = 0; row < 7; row++) {
            int black = !column || row % 3 == 0;
            piece(c, COLUMNS[column].x - row * 7.3, COLUMNS[column].y + row * 18.3, COLUMNS[column].w, COLUMNS[column].h, 0,
                  black ? 0x333333 : row < 3 ? 0xff8a1a : 0x5a8fd8, black ? 0x0c0c0c : row < 3 ? 0xf06a00 : 0x3a6cc0);
        }
    piece(c, 146, 35, 86, 128, 36, 0x585858, 0x101010);
    piece(c, 140, 54, 31, 40, 3, 0xff8418, 0xff6a00);
    piece(c, 184, 60, 27, 40, 14, 0x9ad468, 0x7cc048);
    piece(c, 117, 107, 34, 40, 3, 0x5c94e0, 0x3a6cc8);
    piece(c, 163, 113, 28, 41, 16, 0xffe81a, 0xffc800);
}

/* The flag up to Windows 2000, and which of them it is. */
static void old_flag(cairo_t *c, const char *version)
{
    if (!paint_real(c, real_98, 0, 0, 1)) {
        cairo_save(c);
        cairo_scale(c, 1 / 233., 1 / 233.);
        drawn_flag(c);
        cairo_restore(c);
    }
    cairo_select_font_face(c, "Arial", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(c, .24);
    cairo_move_to(c, .02, .97);
    cairo_text_path(c, version);
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_width(c, .05);
    cairo_set_source_rgb(c, 1, 1, 1);
    cairo_stroke_preserve(c);
    cairo_set_source_rgb(c, .05, .05, .07);
    cairo_fill(c);
}

static void logo_98(cairo_t *c)
{
    old_flag(c, "98");
}

static void logo_2000(cairo_t *c)
{
    old_flag(c, "2000");
}

static void logo_xp(cairo_t *c)
{
    static const unsigned colors[4][3] = {{0xe2501c, 0xff8a4a, 0xc62f0a}, {0x6bb51c, 0x9be04a, 0x3f8a0c}, {0x4a6ff0, 0xa3b8ff, 0x2c48cf}, {0xe8b400, 0xffdf5a, 0xc98d00}};
    Flag f = {.1, .12, .8, .76, .2, .09}, shadow = f;
    if (paint_real(c, real_xp, .02, .06, .96))
        return;
    shadow.x += .018, shadow.y += .022;
    for (int i = 0; i < 4; i++) {
        double x0 = i % 2 ? .525 : 0, y0 = i / 2 ? .525 : 0;
        cloth(c, &shadow, x0, y0, x0 + .475, y0 + .475);
        cairo_set_source_rgba(c, 0, 0, .1, .4);
        cairo_fill(c);
    }
    panes(c, &f, 0, .05, colors, ACROSS);
}

static void ball(cairo_t *c, unsigned light, unsigned dark)
{
    cairo_pattern_t *p = cairo_pattern_create_radial(.5, .92, .02, .5, .62, .5);
    color(p, 0, light, 1), color(p, .85, dark, 1), color(p, 1, dark, 1);
    cairo_arc(c, .5, .5, .45, 0, 2 * M_PI);
    cairo_set_source(c, p);
    cairo_fill_preserve(c);
    cairo_pattern_destroy(p);
    cairo_set_source_rgba(c, .05, .2, .35, .9);
    cairo_set_line_width(c, .018);
    cairo_stroke(c);
    cairo_arc(c, .5, .5, .43, 0, 2 * M_PI);
    cairo_set_source_rgba(c, 1, 1, 1, .35);
    cairo_set_line_width(c, .014);
    cairo_stroke(c);
}

/* The sky in the upper half of the glass. */
static void gloss(cairo_t *c)
{
    cairo_pattern_t *p = cairo_pattern_create_linear(0, .07, 0, .5);
    color(p, 0, 0xffffff, .8), color(p, 1, 0xdfe8f2, .32);
    cairo_arc(c, .5, .5, .42, M_PI, 0);
    cairo_curve_to(c, .75, .43, .25, .43, .08, .5);
    cairo_close_path(c);
    cairo_set_source(c, p);
    cairo_fill(c);
    cairo_pattern_destroy(p);
}

static void logo_7(cairo_t *c)
{
    static const unsigned colors[4][3] = {{0xe0571f, 0xf8b04a, 0xb9301a}, {0x86b93c, 0xcfe39a, 0x3f8436}, {0x3f9ad6, 0xaadcf5, 0x1a5fa8}, {0xfbb62a, 0xffeaa0, 0xe68a10}};
    Flag f = {.24, .26, .52, .48, .13, .09};
    if (paint_real(c, real_7, .02, .02, .96))
        return;
    ball(c, 0x16dcff, 0x0a3a66);
    gloss(c);
    cloth(c, &f, -.03, -.03, 1.03, 1.03);
    cairo_set_source_rgba(c, .03, .17, .33, .55);
    cairo_fill(c);
    panes(c, &f, 0, .06, colors, FROM_CENTER);
}

static void logo_reactos(cairo_t *c)
{
    ball(c, 0x5a8fd8, 0x14244f);
    cairo_set_line_width(c, .035);
    for (int i = 0; i < 3; i++) {
        cairo_save(c);
        cairo_translate(c, .5, .5);
        cairo_rotate(c, i * M_PI / 3);
        cairo_scale(c, .37, .14);
        cairo_arc(c, 0, 0, 1, 0, 2 * M_PI);
        cairo_restore(c);
        cairo_set_source_rgb(c, .93, .96, 1);
        cairo_stroke(c);
    }
    cairo_arc(c, .5, .5, .075, 0, 2 * M_PI);
    shade(c, .42, .58, 0xffffff, 0x9fc4f5);
}

static void logo_folder(cairo_t *c)
{
    box(c, .07, .17, .4, .3, .05);
    shade(c, .17, .5, 0x8fbbe0, 0x6a9ccb);
    box(c, .07, .24, .86, .6, .05);
    shade(c, .24, .84, 0x7fb0da, 0x5f93c4);
    box(c, .05, .32, .9, .54, .05);
    shade(c, .32, .86, 0xbcdcf4, 0x6ea5d5);
    box(c, .06, .33, .88, .52, .045);
    cairo_set_source_rgba(c, 1, 1, 1, .5);
    cairo_set_line_width(c, .012);
    cairo_stroke(c);
}

/* That it can be installed: an arrow down, on the corner of its icon. */
static void badge(cairo_t *c)
{
    cairo_arc(c, .8, .8, .19, 0, 2 * M_PI);
    cairo_set_source_rgb(c, 1, 1, 1);
    cairo_fill(c);
    cairo_arc(c, .8, .8, .16, 0, 2 * M_PI);
    shade(c, .64, .96, 0x5fb2ff, 0x1257c9);
    cairo_rectangle(c, .77, .69, .06, .11);
    cairo_move_to(c, .7, .79), cairo_line_to(c, .9, .79), cairo_line_to(c, .8, .9);
    cairo_close_path(c);
    cairo_set_source_rgb(c, 1, 1, 1);
    cairo_fill(c);
}

/* ---- what is in the Dock ---------------------------------------------------------------------- */

static const struct { const char *name, *title; void (*logo)(cairo_t *); } SYSTEMS[] = {
    {"win98", "Windows 98", logo_98}, {"win2k", "Windows 2000", logo_2000}, {"xp", "Windows XP", logo_xp},
    {"win7", "Windows 7", logo_7}, {"reactos", "ReactOS", logo_reactos}};

typedef struct {
    const char *name, *title;
    cairo_surface_t *picture;
} Icon;
static Icon installed[MOST + 1], missing[MOST];   /* the folder is the last of the installed */
static int installed_count, missing_count, icons;   /* icons: with the folder */
static const char *current;

static cairo_surface_t *paint_logo(void (*logo)(cairo_t *), int gray)
{
    int pixels = (int)ceil(size * (1 + GROWTH));
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixels, pixels);
    cairo_t *c = cairo_create(s);
    cairo_scale(c, pixels, pixels);
    logo(c);
    if (gray) {
        cairo_surface_flush(s);
        for (int y = 0; y < pixels; y++) {
            unsigned *row = (unsigned *)(cairo_image_surface_get_data(s) + y * cairo_image_surface_get_stride(s));
            for (int x = 0; x < pixels; x++) {
                unsigned p = row[x], light = ((p >> 16 & 255) * 77 + (p >> 8 & 255) * 151 + (p & 255) * 28) >> 8;
                p = (p >> 24) * 7 / 8, light = light / 2 + p * 3 / 8;   /* lighter, as it is on a dark panel */
                row[x] = p << 24 | light << 16 | light << 8 | light;
            }
        }
        cairo_surface_mark_dirty(s);
        badge(c);
    }
    cairo_destroy(c);
    return s;
}

static int read_systems(char **words, int count)
{
    current = words[0];
    for (int i = 0; i < COUNT(SYSTEMS); i++)
        for (int w = 1; w < count; w++) {
            size_t length = strlen(SYSTEMS[i].name);
            if (strncmp(words[w], SYSTEMS[i].name, length) || words[w][length] != '=')
                continue;
            Icon icon = {SYSTEMS[i].name, SYSTEMS[i].title, NULL};
            if (words[w][length + 1] == '1')
                installed[installed_count++] = icon;
            else
                missing[missing_count++] = icon;
        }
    icons = installed_count;
    if (missing_count)
        installed[icons++] = (Icon){NULL, "Not installed", NULL};
    return icons;
}

/* The sizes for a screen of W x H, and the pictures for them. */
static void measure(int w, int h)
{
    double before = size;
    size = fmax(40, fmin(96, floor(h / 12.)));
    width = w, height = (int)fmin(h, size * 4.2 + 50), top = h - height;
    if (size == before)
        return;
    for (int i = 0; i < COUNT(SYSTEMS); i++) {
        for (int n = 0; n < icons; n++)
            if (installed[n].name == SYSTEMS[i].name)
                cairo_surface_destroy(installed[n].picture), installed[n].picture = paint_logo(SYSTEMS[i].logo, 0);
        for (int n = 0; n < missing_count; n++)
            if (missing[n].name == SYSTEMS[i].name)
                cairo_surface_destroy(missing[n].picture), missing[n].picture = paint_logo(SYSTEMS[i].logo, 1);
    }
    if (missing_count)
        cairo_surface_destroy(installed[icons - 1].picture), installed[icons - 1].picture = paint_logo(logo_folder, 0);
}

/* ---- how it looks ------------------------------------------------------------------------------- */

static double slide, zoom;       /* from 0, away and at rest, to 1 */
static int folder_open;
static int pointer_x = -1, pointer_y = -1;   /* in the strip; -1: not over it */
static int chosen = -1, chosen_missing = -1; /* by the keyboard */
static double left_edge[MOST + 2], drawn[MOST + 1];   /* of each icon now, and its size */

#define GAP (size / 7)
#define FLOOR (height - size * .26)   /* where the icons stand */

static void place(void)
{
    double rest = (width - icons * (size + GAP)) / 2, whole = 0, reach = 2.6 * (size + GAP);
    double at = chosen >= 0 ? rest + (chosen + .5) * (size + GAP) : pointer_x;
    for (int i = 0; i < icons; i++) {
        double away = at < 0 ? reach : fmin(reach, fabs(rest + (i + .5) * (size + GAP) - at));
        drawn[i] = size * (1 + GROWTH * zoom * (.5 + .5 * cos(M_PI * away / reach)));
        whole += drawn[i] + GAP;
    }
    left_edge[0] = (width - whole) / 2;
    for (int i = 0; i < icons; i++)
        left_edge[i + 1] = left_edge[i] + drawn[i] + GAP;
}

static void panel(double *x, double *y, double *w, double *h)
{
    double middle = (left_edge[icons - 1] + left_edge[icons]) / 2;
    *w = missing_count * size * 1.55 + size * .3, *h = size * 1.3 + 30;
    *x = fmax(4, fmin(width - *w - 4, middle - *w / 2));
    *y = FLOOR - size * (1 + GROWTH) - 34 - *h + size * .2;
}

/* What is at X Y: an icon; or with MINUS an icon of the folder; -1 nothing. */
static int icon_at(double x, double y, int *minus)
{
    double px, py, pw, ph;
    *minus = -1;
    if (folder_open) {
        panel(&px, &py, &pw, &ph);
        if (x >= px && x < px + pw && y >= py && y < py + ph) {
            int i = (int)((x - px - size * .15) / (size * 1.55));
            *minus = i < 0 || i >= missing_count ? -2 : i;
            return -1;
        }
    }
    for (int i = 0; i < icons; i++)
        if (x >= left_edge[i] && x < left_edge[i + 1] && y >= FLOOR - drawn[i])
            return i;
    return -1;
}

static void text(cairo_t *c, double middle, double y, const char *title, int bold)
{
    cairo_text_extents_t e;
    cairo_select_font_face(c, "Lucida Grande, sans-serif", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(c, bold ? 14 : 12);
    cairo_text_extents(c, title, &e);
    double x = floor(fmax(4, fmin(width - e.width - 4, middle - e.width / 2)));
    cairo_set_source_rgba(c, 0, 0, 0, .35);
    for (int i = 0; i < 8; i++)
        cairo_move_to(c, x + i % 3 - 1, y + i / 3), cairo_show_text(c, title);
    cairo_move_to(c, x, y);
    cairo_set_source_rgb(c, 1, 1, 1);
    cairo_show_text(c, title);
}

static void picture(cairo_t *c, cairo_surface_t *s, double x, double y, double wide, double alpha)
{
    double scale = wide / cairo_image_surface_get_width(s);
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, scale, scale);
    cairo_set_source_surface(c, s, 0, 0);
    cairo_paint_with_alpha(c, alpha);
    cairo_restore(c);
}

static void draw(cairo_t *c)
{
    int over_missing, over;
    place();
    over = icon_at(pointer_x, pointer_y, &over_missing);
    if (chosen >= 0 || chosen_missing >= 0)
        over = chosen, over_missing = chosen_missing;
    cairo_save(c);
    cairo_translate(c, 0, (1 - slide) * (size * 1.5));

    /* The shelf of glass. */
    double x0 = left_edge[0] - size * .25, x1 = left_edge[icons] + size * .25, back = FLOOR - size * .2, lip = height - 4;
    cairo_move_to(c, x0 + size * .22, back), cairo_line_to(c, x1 - size * .22, back);
    cairo_line_to(c, x1 + size * .1, lip), cairo_line_to(c, x0 - size * .1, lip);
    cairo_close_path(c);
    cairo_pattern_t *glass = cairo_pattern_create_linear(0, back, 0, lip);
    color(glass, 0, 0xd8dce6, .35), color(glass, .6, 0xeef1f7, .62), color(glass, 1, 0xffffff, .78);
    cairo_set_source(c, glass);
    cairo_fill(c);
    cairo_pattern_destroy(glass);
    cairo_rectangle(c, x0 - size * .1, lip, x1 - x0 + size * .2, 2);
    cairo_set_source_rgba(c, 1, 1, 1, .95);
    cairo_fill(c);

    for (int i = 0; i < icons; i++) {
        double x = left_edge[i] + GAP / 2, y = FLOOR - drawn[i];
        if (i == installed_count && i) {   /* between the systems and the folder */
            cairo_set_source_rgba(c, .25, .27, .33, .7);
            cairo_rectangle(c, floor(left_edge[i]), back + 3, 1, lip - back - 6);
            cairo_fill(c);
        }
        cairo_save(c);   /* in the glass it stands on */
        cairo_rectangle(c, x, FLOOR, drawn[i], lip - FLOOR);
        cairo_clip(c);
        cairo_translate(c, 0, 2 * FLOOR);
        cairo_scale(c, 1, -1);
        picture(c, installed[i].picture, x, y, drawn[i], .28);
        cairo_restore(c);
        picture(c, installed[i].picture, x, y, drawn[i], 1);
        if (installed[i].name && !strcmp(installed[i].name, current)) {
            cairo_pattern_t *glow = cairo_pattern_create_radial(x + drawn[i] / 2, lip - 3, 0, x + drawn[i] / 2, lip - 3, 7);
            color(glow, 0, 0xffffff, 1), color(glow, .35, 0x7fd0ff, .95), color(glow, 1, 0x3fa0ff, 0);
            cairo_set_source(c, glow);
            cairo_rectangle(c, x, lip - 10, drawn[i], 14);
            cairo_fill(c);
            cairo_pattern_destroy(glow);
        }
    }
    if (over >= 0 && !(folder_open && over == icons - 1))
        text(c, (left_edge[over] + left_edge[over + 1]) / 2, FLOOR - drawn[over] - 10, installed[over].title, 1);

    if (folder_open) {
        double x, y, w, h, tip = (left_edge[icons - 1] + left_edge[icons]) / 2;
        panel(&x, &y, &w, &h);
        box(c, x, y, w, h, 12);
        cairo_move_to(c, tip - 12, y + h), cairo_line_to(c, tip, y + h + 12), cairo_line_to(c, tip + 12, y + h);
        cairo_close_path(c);
        cairo_set_source_rgba(c, .1, .11, .14, .82);
        cairo_fill_preserve(c);
        cairo_set_source_rgba(c, 1, 1, 1, .35);
        cairo_set_line_width(c, 1);
        cairo_stroke(c);
        for (int i = 0; i < missing_count; i++) {
            double left = x + size * .15 + i * size * 1.55;
            if (i == over_missing) {
                box(c, left + 3, y + 7, size * 1.55 - 6, h - 14, 8);
                cairo_set_source_rgba(c, 1, 1, 1, .18);
                cairo_fill(c);
            }
            picture(c, missing[i].picture, left + size * .225, y + 12, size * 1.1, 1);
            text(c, left + size * .775, y + h - 15, missing[i].title, 0);
        }
    }
    cairo_restore(c);
}

/* ---- the window ----------------------------------------------------------------------------------- */

static Display *d;
static Window window;
static int is_open, closing;
static cairo_surface_t *below, *buffer, *shown;

static void say(const char *what, const char *name)
{
    printf("%s %s\n", what, name);
    fflush(stdout);
}

static void redraw(void)
{
    cairo_t *c = cairo_create(buffer);
    cairo_set_source_surface(c, below, 0, 0);
    cairo_paint(c);
    draw(c);
    cairo_destroy(c);
    c = cairo_create(shown);
    cairo_set_source_surface(c, buffer, 0, 0);
    cairo_paint(c);
    cairo_destroy(c);
    cairo_surface_flush(shown);
    XFlush(d);
}

static void hide(void)
{
    if (!is_open)
        return;
    cairo_surface_destroy(below), cairo_surface_destroy(buffer), cairo_surface_destroy(shown);
    XUngrabKeyboard(d, CurrentTime), XUngrabPointer(d, CurrentTime);
    XDestroyWindow(d, window);
    XSync(d, False);
    is_open = closing = 0;
}

static void show(void)
{
    Window root = DefaultRootWindow(d), other;
    int x, y, screen = DefaultScreen(d);
    unsigned w, h, border, depth;
    XGetGeometry(d, root, &other, &x, &y, &w, &h, &border, &depth);   /* as it is now */
    measure((int)w, (int)h);
    /* There is no compositor: what is under the glass is in its picture. */
    cairo_surface_t *whole = cairo_xlib_surface_create(d, root, DefaultVisual(d, screen), (int)w, (int)h);
    below = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
    buffer = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
    GC gc = XCreateGC(d, root, GCSubwindowMode, &(XGCValues){.subwindow_mode = IncludeInferiors});
    Pixmap copy = XCreatePixmap(d, root, w, height, depth);
    XCopyArea(d, root, copy, gc, 0, top, w, height, 0, 0);
    cairo_surface_t *copied = cairo_xlib_surface_create(d, copy, DefaultVisual(d, screen), width, height);
    cairo_t *c = cairo_create(below);
    cairo_set_source_surface(c, copied, 0, 0);
    cairo_paint(c);
    cairo_destroy(c);
    cairo_surface_destroy(copied), cairo_surface_destroy(whole);
    XFreePixmap(d, copy), XFreeGC(d, gc);

    Cursor arrow = XcursorLibraryLoadCursor(d, "left_ptr");
    window = XCreateWindow(d, root, 0, top, w, height, 0, CopyFromParent, InputOutput, CopyFromParent, CWOverrideRedirect | CWBackPixmap | CWCursor,
                           &(XSetWindowAttributes){.override_redirect = True, .background_pixmap = None, .cursor = arrow});
    XStoreName(d, window, "YesterDesk Dock");
    shown = cairo_xlib_surface_create(d, window, DefaultVisual(d, screen), width, height);
    XMapRaised(d, window);
    /* The logon below it may hold them for a moment (an open list). */
    for (int i = 0; i < 20 && XGrabKeyboard(d, window, False, GrabModeAsync, GrabModeAsync, CurrentTime) != GrabSuccess; i++)
        poll(NULL, 0, 20);
    XGrabPointer(d, window, False, ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync, None, arrow, CurrentTime);
    if (arrow)
        XFreeCursor(d, arrow);
    Window child;
    unsigned mask;
    XQueryPointer(d, window, &other, &child, &x, &y, &pointer_x, &pointer_y, &mask);
    is_open = 1, closing = folder_open = 0, slide = zoom = 0, chosen = chosen_missing = -1;
    if (!installed_count)
        folder_open = 1;
}

static void leave(void)
{
    if (strcmp(current, "-"))
        closing = 1;
}

static void activate(int icon, int inside)
{
    if (inside >= 0) {
        const char *name = missing[inside].name;
        hide();
        say("install", name);
    } else if (icon >= 0 && !installed[icon].name) {
        folder_open = !folder_open, chosen_missing = -1;
        if (folder_open && chosen >= 0)
            chosen = -1, chosen_missing = 0;
    } else if (icon >= 0) {
        int same = !strcmp(installed[icon].name, current);
        hide();
        if (!same)
            say("go", installed[icon].name);
    } else if (inside == -1)
        leave();
}

static void key(XKeyEvent *e)
{
    KeySym symbol = XLookupKeysym(e, 0);
    int super = symbol == XK_Super_L || symbol == XK_Super_R, back = symbol == XK_Left || (symbol == XK_Tab && e->state & ShiftMask);
    if (!is_open) {
        if (super)
            show();
        else if (symbol == XK_Tab && installed_count > 1) {
            int i = 0;
            while (i < installed_count && strcmp(installed[i].name, current))
                i++;
            /* From none, or an installation, to the first. */
            i = i == installed_count ? 0 : (i + (back ? installed_count - 1 : 1)) % installed_count;
            say("go", installed[i].name);
        } else if (symbol == XK_Tab && installed_count && strcmp(installed[0].name, current))
            say("go", installed[0].name);
    } else if (super || (symbol == XK_Escape && !folder_open))
        leave();
    else if (symbol == XK_Escape || (symbol == XK_Down && chosen_missing >= 0))
        folder_open = 0, chosen = chosen_missing >= 0 ? icons - 1 : chosen, chosen_missing = -1;
    else if (back || symbol == XK_Right || symbol == XK_Tab) {
        int *which = chosen_missing >= 0 ? &chosen_missing : &chosen, count = chosen_missing >= 0 ? missing_count : icons;
        *which = *which < 0 ? (back ? count - 1 : 0) : (*which + (back ? count - 1 : 1)) % count;
    } else if (symbol == XK_Return || symbol == XK_KP_Enter || symbol == XK_space || (symbol == XK_Up && chosen == icons - 1 && missing_count)) {
        if (chosen >= 0 || chosen_missing >= 0)
            activate(chosen, chosen_missing);
    }
}

static long long now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static int ignore(Display *display, XErrorEvent *e)
{
    (void)display;
    /* Without the key nobody could get to another system. */
    if (e->request_code == 33 /* X_GrabKey */)
        fprintf(stderr, "dock: another program has the key\n");
    return 0;
}

static int run(void)
{
    if (!(d = XOpenDisplay(NULL)))
        return 1;
    XSetErrorHandler(ignore);
    Window root = DefaultRootWindow(d);
    for (int locks = 0; locks < 4; locks++) {
        unsigned held = (locks & 1 ? LockMask : 0) | (locks & 2 ? Mod2Mask : 0);
        XGrabKey(d, XKeysymToKeycode(d, XK_Super_L), held, root, False, GrabModeAsync, GrabModeAsync);
        XGrabKey(d, XKeysymToKeycode(d, XK_Super_R), held, root, False, GrabModeAsync, GrabModeAsync);
        XGrabKey(d, XKeysymToKeycode(d, XK_Tab), held | ControlMask, root, False, GrabModeAsync, GrabModeAsync);
        XGrabKey(d, XKeysymToKeycode(d, XK_Tab), held | ControlMask | ShiftMask, root, False, GrabModeAsync, GrabModeAsync);
    }
    if (!strcmp(current, "-"))
        show();
    XFlush(d);
    int pressed = -3;
    for (long long before = now();;) {
        int moving = is_open && (closing ? slide > 0 : slide < 1 || zoom != (chosen >= 0 || (pointer_x >= 0 && pointer_y >= FLOOR - size * (1 + GROWTH)))), changed = 0;
        struct pollfd wait = {ConnectionNumber(d), POLLIN, 0};
        if (!XPending(d)) {
            poll(&wait, 1, moving ? STEP : -1);
            if (wait.revents & (POLLHUP | POLLERR))
                return 0;
        }
        while (XPending(d)) {
            XEvent e;
            int inside, icon;
            XNextEvent(d, &e);
            changed = 1;
            if (e.type == MappingNotify)
                XRefreshKeyboardMapping(&e.xmapping);
            else if (e.type == KeyPress)
                key(&e.xkey);
            else if (!is_open || closing)
                continue;
            else if (e.type == MotionNotify)
                pointer_x = e.xmotion.x, pointer_y = e.xmotion.y, chosen = chosen_missing = -1;
            else if ((e.type == ButtonPress || e.type == ButtonRelease) && e.xbutton.button == Button1) {
                pointer_x = e.xbutton.x, pointer_y = e.xbutton.y;
                place();
                icon = icon_at(pointer_x, pointer_y, &inside);
                int what = inside == -1 ? icon : 100 + inside;
                if (e.type == ButtonPress)
                    pressed = what;
                else if (pressed == what)
                    activate(icon, inside);
            }
        }
        long long time = now();
        if (moving) {
            double step = fmin(1, (time - before) / 160.);
            int over = chosen >= 0 || (pointer_x >= 0 && pointer_y >= FLOOR - size * (1 + GROWTH));
            slide = closing ? fmax(0, slide - step) : fmin(1, slide + step);
            zoom = over ? fmin(1, zoom + step) : fmax(0, zoom - step);
            if (closing && slide == 0)
                hide();
        }
        before = time;
        if (is_open && (moving || changed))
            redraw();
    }
}

int main(int argc, char **argv)
{
    if (argc > 7 && !strcmp(argv[1], "--picture")) {
        read_systems(argv + 7, argc - 7);
        measure(atoi(argv[3]), atoi(argv[4]));
        slide = zoom = 1, folder_open = missing_count > 0;
        pointer_x = atoi(argv[5]), pointer_y = atoi(argv[6]) - top;
        cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height);
        cairo_t *c = cairo_create(s);
        cairo_rectangle(c, 0, 0, width, height);
        shade(c, 0, height, 0x3a6ea5, 0x1b3f6b);
        draw(c);
        return cairo_surface_write_to_png(s, argv[2]) != CAIRO_STATUS_SUCCESS;
    }
    if (argc < 3 || !read_systems(argv + 1, argc - 1)) {
        fprintf(stderr, "usage: dock CURRENT NAME=1|0...\n");
        return 2;
    }
    return run();
}
