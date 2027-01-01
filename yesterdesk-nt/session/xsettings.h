/* The session's XSETTINGS manager for its cursor theme, font and controls (session/xsettings.c). */
#ifndef XSETTINGS_H
#define XSETTINGS_H

#include <xcb/xcb.h>

/* Own the XSETTINGS selection of SCREEN with Gtk/CursorThemeName THEME,
 * Gtk/FontName FONT (each may be NULL) and, when SIZE >= 0,
 * Gtk/CursorThemeSize SIZE, unless another manager has it.
 * The window it returns (XCB_NONE: none) holds them; it lasts as long as
 * C's connection. */
xcb_window_t xsettings_serve(xcb_connection_t *c, int screen, const char *theme, int size, const char *font);
/* From now on also Net/ThemeName THEME, and FONT unless it is NULL. */
void xsettings_look(xcb_connection_t *c, const char *theme, const char *font);
/* An event of C: session/look-theme.cpp names a theme on that window. */
void xsettings_event(xcb_connection_t *c, const xcb_generic_event_t *e);

#endif
