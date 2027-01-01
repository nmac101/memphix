/* The shell's DPI (LogPixels) and font smoothing, and the matching settings
 * for Linux applications (session/dpi.c). */
#ifndef DPI_H
#define DPI_H

#include <glib.h>
#include <stdbool.h>
#include <xcb/xcb.h>

#define DPI_DEFAULT 96

/* LogPixels as Wine reads it: the user's, then the hardware profile's, else
 * 96; MACHINE_FIRST (the XP and Windows 2000 shells, whose Display
 * Properties change only the machine's) the hardware profile's first. */
int dpi_prefix(const char *prefix, bool machine_first);
/* The font smoothing of the prefix (Display Properties, Effects). */
enum smoothing { SMOOTHING_NONE, SMOOTHING_STANDARD, SMOOTHING_CLEARTYPE };
enum smoothing dpi_prefix_smoothing(const char *prefix);
/* The face of the prefix's message boxes, menus and dialogs and its height in
 * *PIXELS; NULL when its registry does not say. */
char *dpi_message_font(const char *prefix, int *pixels);
/* XP's SM_CXCURSOR: 32 up to 144 DPI, 64 above (measured at 144 and 168 DPI). */
int dpi_cursor_size(int dpi);
/* ENV with the variables for Linux applications started in the session. */
char **dpi_environment(char **env, int dpi);
/* Set Xft.dpi, Xft.rgba for ClearType, and xterm's copy and paste keys and, with
 * CONSOLE, its font, that of Windows' console, in ROOT's resources (what
 * xrdb -merge does). */
void dpi_set_resources(xcb_connection_t *c, xcb_window_t root, int dpi, bool cleartype, const char *console);

#endif
