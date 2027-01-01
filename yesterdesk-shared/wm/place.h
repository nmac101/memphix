/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* Where a new window fits. No X11 and no C library: LINUX.EXE, which runs in
 * Windows 98, uses it too. */
#ifndef YESTERDESK_WM_PLACE_H
#define YESTERDESK_WM_PLACE_H

/* PLACE: x, y, width and height of the window inside a frame with these
 * EXTENTS (left, right, top, bottom); AREA: x, y, width, height of the screen
 * without the taskbar. A window larger than the area shrinks, but not below
 * LEAST (0: no limit): GTK's file chooser is larger than small screens. The
 * title bar always stays on the screen, and with WHOLE all of it, as of a
 * dialog. */
static inline void wm_fit(int place[4], const int extents[4], const int area[4], const int least[2], int whole)
{
    for (int i = 0; i < 2; i++)
    {
        const int first = area[i] + extents[2 * i], room = area[2 + i] - extents[2 * i] - extents[2 * i + 1];
        int most = room > least[i] ? room : least[i];
        if (most < 1) most = 1;
        if (place[2 + i] > most) place[2 + i] = most, place[i] = first;
        if (whole && place[i] > first + room - place[2 + i]) place[i] = first + room - place[2 + i];
        if (place[i] < first) place[i] = first;
    }
}

/* The width or height nearest to SIZE that the window allows (a wm_wish): a
 * terminal grows by whole letters. 0: no limit. */
static inline int wm_allowed(int size, int least, int most, int base, int step)
{
    if (step > 1 && size > base) size -= (size - base) % step;
    if (most && size > most) size = most;
    if (size < least) size = least;
    return size < 1 ? 1 : size;
}
#endif
