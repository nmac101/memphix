/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* The pictures of Yesterdesk's tray icon, drawn for it in the 16 colours of
 * Windows, for C and C++; '.' is see-through. */
#ifndef YESTERDESK_TRAY_ART_H
#define YESTERDESK_TRAY_ART_H

/* Windows with a penguin in it. */
static const char *const yd_art[16] = {
    "LLLLLLLLLLLLLLLK",
    "LBBBBBBBBBBLLLDK",
    "LBBBBBBBBBBLKLDK",
    "LTTTTTKKKTTTTTDK",
    "LTTTTKKKKKTTTTDK",
    "LTTTTKWKWKTTTTDK",
    "LTTTTKYYYKTTTTDK",
    "LTTTKKWYWKKTTTDK",
    "LTTTKWWWWWKTTTDK",
    "LTTKKWWWWWKKTTDK",
    "LTTKKWWWWWKKTTDK",
    "LTTKKWWWWWKKTTDK",
    "LTTTYYKWKYYTTTDK",
    "LTTYYYYTYYYYTTDK",
    "LDDDDDDDDDDDDDDK",
    "KKKKKKKKKKKKKKKK"};
/* A program drives the session: this robot. It is beside the pointer too. */
static const char *const yd_robot[16] = {
    ".......KK.......",
    "......KRRK......",
    ".......KK.......",
    "..KKKKKKKKKKKK..",
    "..KWWWWWWWWWDK..",
    "..KWLLLLLLLLDK..",
    ".KKWLCCLLCCLDKK.",
    "KLKWLCBLLCBLDKLK",
    "KLKWLBBLLBBLDKLK",
    ".KKWLLLLLLLLDKK.",
    "..KWLKKKKKKLDK..",
    "..KWLKWWWWKLDK..",
    "..KWLKKKKKKLDK..",
    "..KDDDDDDDDDDK..",
    "..KKKKKKKKKKKK..",
    "................"};
/* And this flashes over the right lower quarter of the robot in the tray. */
static const char *const yd_dot[8] = {"  KKKK  ", " KRRRRK ", "KRWWRRRK", "KRWRRRRK", "KRRRRRRK", "KRRRRRRK", " KRRRRK ", "  KKKK  "};

static inline unsigned yd_colour(char c)
{
    return c == 'W' ? 0xffffff : c == 'L' ? 0xc0c0c0 : c == 'D' ? 0x808080 : c == 'R' ? 0xff0000 : c == 'C' ? 0x00ffff :
           c == 'B' ? 0x000080 : c == 'T' ? 0x008080 : c == 'Y' ? 0xffff00 : 0;
}

/* One dot of the icon. */
static inline char yd_icon(int x, int y, int busy, int dot)
{
    char over = busy && dot && x > 7 && y > 7 ? yd_dot[y - 8][x - 8] : ' ';
    return over != ' ' ? over : busy ? yd_robot[y][x] : yd_art[y][x];
}

#endif
