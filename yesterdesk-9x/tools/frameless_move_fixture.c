/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A window that is all client, by its WM_NCCALCSIZE, although it has the styles
   of a frame (tools/test_frameless_move_host.py): a move alone asks no
   WM_NCCALCSIZE, and the client area stays what it was. The exit code is 40
   when it did, else the check that failed. */
#include "host_devices/guest_win32.h"

void *memset(void *to, I value, U bytes) { volatile unsigned char *p = to; while (bytes--) *p++ = (unsigned char)value; return to; }
static I asked, bad;
static I whole(H h)
{
    RECT all, client;
    GetWindowRect(h, &all); GetClientRect(h, &client);
    return client.right == all.right - all.left && client.bottom == all.bottom - all.top;
}
static I __stdcall proc(H h, U m, U w, I l)
{
    if (m == 0x83) { ++asked; return 0; }
    if (m == 0x47 && !whole(h)) ++bad; /* WM_WINDOWPOSCHANGED, the first the program hears of it */
    return DefWindowProcA(h, m, w, l);
}
void mainCRTStartup(void)
{
    CLASS c = {0, proc, 0, 0, GetModuleHandleA(0), 0, 0, 0, 0, "Frameless"};
    RegisterClassA(&c);
    H h = CreateWindowExA(0, "Frameless", "", 0x10cf0000u, 50, 50, 268, 391, 0, 0, c.instance, 0);
    if (!h || !whole(h)) ExitProcess(41);
    asked = bad = 0;
    SetWindowPos(h, 0, 80, 70, 0, 0, 0x15);
    if (bad || asked || !whole(h)) ExitProcess(42);
    SetWindowPos(h, 0, 90, 90, 268, 391, 0x14); /* to the same size */
    if (bad || !whole(h)) ExitProcess(43);
    SetWindowPos(h, 0, 90, 90, 200, 300, 0x14);
    if (bad || !asked || !whole(h)) ExitProcess(44);
    ExitProcess(40);
}
