/* The tips of Linux programs: tips.c, called with the events of wm.c. */
#ifndef YESTERDESK_NT_TIPS_H
#define YESTERDESK_NT_TIPS_H
#include <xcb/xcb.h>

/* An unmanaged window was shown, or changed its place or size. */
void tip_shown(xcb_window_t w);
void tip_moved(xcb_window_t w, int x, int y, int width, int height);
void tip_gone(xcb_window_t w);
/* A property of it changed. */
void tip_named(xcb_window_t w, xcb_atom_t property);
/* Before the main loop waits WAIT ms (-1: for ever): how long it may. */
int tips_wait(int wait);

#endif
