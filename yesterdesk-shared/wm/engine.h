/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* The window manager that every Windows of YesterDesk shares: what a Linux
 * window wants, and what X11 (ICCCM, EWMH) has a window manager do about it.
 *
 * Windows itself draws the frames, keeps the order and owns the taskbar. How
 * it is told differs, so each part has a half of its own on top of this one:
 * yesterdesk-9x/tools/host_desktop_linux.h (Windows 98, in its process) and
 * yesterdesk-nt/bridge-wm/wm.c (Wine, a process of its own). A rule about
 * Linux windows belongs here, where both get it. */
#ifndef YESTERDESK_WM_ENGINE_H
#define YESTERDESK_WM_ENGINE_H
#include <stdint.h>
#include <xcb/xcb.h>
#include "place.h"
#ifdef __cplusplus
extern "C" {
#endif

#define WM_ATOMS(X_) \
    X_(_NET_SUPPORTING_WM_CHECK) X_(_NET_WM_NAME) X_(UTF8_STRING) X_(_NET_SUPPORTED) X_(_NET_CLIENT_LIST) \
    X_(_NET_CLIENT_LIST_STACKING) X_(_NET_ACTIVE_WINDOW) X_(_NET_WORKAREA) X_(_GTK_WORKAREAS_D0) X_(_NET_NUMBER_OF_DESKTOPS) \
    X_(_NET_CURRENT_DESKTOP) X_(_NET_DESKTOP_GEOMETRY) X_(_NET_DESKTOP_VIEWPORT) X_(_NET_WM_DESKTOP) X_(_NET_WM_STATE) \
    X_(_NET_WM_STATE_HIDDEN) X_(_NET_WM_STATE_MAXIMIZED_VERT) X_(_NET_WM_STATE_MAXIMIZED_HORZ) X_(_NET_WM_STATE_ABOVE) \
    X_(_NET_WM_STATE_FULLSCREEN) X_(_NET_WM_STATE_MODAL) X_(_NET_WM_STATE_FOCUSED) X_(_NET_WM_STATE_SKIP_TASKBAR) \
    X_(_NET_WM_WINDOW_TYPE) X_(_NET_WM_WINDOW_TYPE_NORMAL) X_(_NET_WM_WINDOW_TYPE_DESKTOP) X_(_NET_WM_WINDOW_TYPE_DOCK) \
    X_(_NET_WM_WINDOW_TYPE_DIALOG) X_(_NET_WM_WINDOW_TYPE_UTILITY) X_(_NET_WM_WINDOW_TYPE_SPLASH) \
    X_(_NET_WM_WINDOW_TYPE_NOTIFICATION) X_(_NET_WM_ICON) X_(_NET_FRAME_EXTENTS) X_(_NET_CLOSE_WINDOW) X_(_NET_WM_STRUT) \
    X_(_NET_WM_STRUT_PARTIAL) X_(_NET_WM_PID) X_(_NET_WM_PING) X_(_NET_WM_USER_TIME) X_(_NET_WM_MOVERESIZE) \
    X_(_NET_MOVERESIZE_WINDOW) X_(WM_STATE) X_(WM_PROTOCOLS) X_(WM_TAKE_FOCUS) X_(WM_DELETE_WINDOW) X_(WM_CHANGE_STATE) \
    X_(_MOTIF_WM_HINTS) X_(_XEMBED_INFO) \
    X_(_YESTERDESK_NT_CLASS) X_(_YESTERDESK_NT_HWND) X_(_YESTERDESK_NT_LOCK) X_(_YESTERDESK_NT_WAKE)
struct wm_atoms
{
#define WM_FIELD(name) xcb_atom_t name;
    WM_ATOMS(WM_FIELD)
#undef WM_FIELD
};
extern struct wm_atoms wm_atom;
extern xcb_connection_t *wm_conn;
extern xcb_screen_t *wm_screen;
extern xcb_window_t wm_root, wm_support;
/* Requests sent that have no answer. Xlib does not count them, and has to be
 * told to wait for their errors (host_desktop_linux.h, Quiet). */
extern unsigned wm_sent;
/* Set when a request with an answer failed: its window is gone. */
extern int wm_failed;

int wm_open(xcb_connection_t *connection, int screen);
/* Become the window manager and say so; 0 when another one stays. STRUTS: it
 * keeps room for the panels of others. */
int wm_take(const char *name, int struts);

/* --- Properties. Asked for ahead, any number of them cost one round trip. */
void wm_ask(xcb_window_t w, xcb_atom_t atom, xcb_atom_t type, uint32_t length);
void wm_ask32(xcb_window_t w, xcb_atom_t atom);
void wm_forget(void); /* what was asked and not taken */
xcb_get_property_reply_t *wm_property(xcb_window_t w, xcb_atom_t atom, xcb_atom_t type, uint32_t length);
/* The 32-bit values, none when it has another format; free the reply. */
xcb_get_property_reply_t *wm_values(xcb_window_t w, xcb_atom_t atom, uint32_t **values, int *count);
int wm_has(xcb_window_t w, xcb_atom_t property, xcb_atom_t wanted);
void wm_set(xcb_window_t w, xcb_atom_t property, xcb_atom_t type, const uint32_t *data, int count);

/* --- What the program says about its window */
enum wm_flags {
    WM_FIXED = 1,       /* it has one size */
    WM_PLACED = 2,      /* it chose its place itself */
    WM_UNLISTED = 4,    /* no button in the taskbar: a dialog, or it says so */
    WM_BARE = 8,        /* a splash screen or a notification: no frame at all */
    WM_PLAIN = 16,      /* it draws its own title bar, or wants none */
    WM_MODAL = 32,      /* a dialog that keeps its owner from input */
    WM_NO_KEYS = 64,    /* not to be given the keyboard (WM_HINTS) */
    WM_TAKES_KEYS = 128 /* it gives itself the keyboard when told (WM_TAKE_FOCUS) */
};
struct wm_wish
{
    unsigned flags;
    xcb_window_t owner;             /* 0: none */
    int least[2], most[2];          /* 0: no limit */
    int base[2], step[2];           /* for wm_allowed */
};
void wm_ask_wish(xcb_window_t w);
/* X and Y are where the window is: many programs "place" theirs at 0,0. */
void wm_read(xcb_window_t w, int x, int y, struct wm_wish *wish);
/* Whether a change of this property can change the wish. */
int wm_in_wish(xcb_atom_t atom);
/* UTF-8, free it. Every byte of BLANK becomes a space. */
char *wm_title(xcb_window_t w, const char *blank);
char *wm_class(xcb_window_t w);
/* A tray icon that looks for its tray, which is no window to manage. Qt gives
 * every window of its programs the same property, but a type too. */
int wm_is_tray_icon(xcb_window_t w, int width, int height);
/* Its process, 0 when that is not known. */
uint32_t wm_pid(xcb_window_t w);

struct wm_image { int width, height, depth; uint32_t *pixels; }; /* ARGB, free the pixels */
/* The icon nearest to SIDE pixels, also the kind of before EWMH (xterm, xcalc);
 * of 256 at most, and for a SIDE below 32 no larger than that. */
int wm_icon(xcb_window_t w, int side, struct wm_image *out);
void wm_shrink(struct wm_image *image, int side);

/* --- What a window manager does */
void wm_message(xcb_window_t w, xcb_atom_t type, const uint32_t data[5]);
void wm_tell(xcb_window_t w, xcb_atom_t protocol, xcb_timestamp_t time);
/* Where the window is on the screen, for a program that cannot see it. */
void wm_placed(xcb_window_t w, int x, int y, int width, int height, int border);
/* Give it the keyboard in the way that the FLAGS of its wish say. */
void wm_focus(xcb_window_t w, unsigned flags, xcb_timestamp_t time);
/* Whether it takes the keyboard at all: an on-screen keyboard does not. */
#define WM_WANTS_KEYS(flags) (((flags) & (WM_NO_KEYS | WM_TAKES_KEYS)) != WM_NO_KEYS)
/* Ask it to close; 0 when it knows no such request, and its connection was ended. */
int wm_close(xcb_window_t w);
/* The window that an event answers for, or 0. */
xcb_window_t wm_answer(const xcb_client_message_event_t *event);
#define WM_PATIENCE 5000 /* ms a program may take to close or to answer */
/* End its process, if that is still PID (0: whichever it is); 0 when it cannot be. */
int wm_kill(xcb_window_t w, uint32_t pid);
/* Clicks in W go to the window manager first, whatever locks are on. */
void wm_grab_clicks(xcb_window_t w);
/* Hand the click on. As in Windows, the middle button pastes nothing. */
void wm_pass_click(int button, xcb_timestamp_t time);

/* A program asks to have its window dragged (_NET_WM_MOVERESIZE). */
enum wm_edges { WM_LEFT = 1, WM_RIGHT = 2, WM_TOP = 4, WM_BOTTOM = 8 };
struct wm_drag { int edges, button, from[2], at[2]; }; /* edges 0: move; button 0: from the keyboard */
/* Takes the pointer; 0 when there is nothing to drag (any more). The edges
 * tell two requests for one drag apart, which GTK 4 sends. */
int wm_drag_start(const uint32_t values[5], struct wm_drag *drag);
#define WM_DRAG_CANCEL 11
int wm_drag_edges(uint32_t direction);

#ifdef __cplusplus
}
#endif
#endif
