/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a Linux program adds to its file dialog (an encoding, a check box), as controls in
   Windows' Open and Save As, in the way of the programs of Windows: a dialog of its own below
   the common one, in line with "Files of type". For both programs that show these dialogs
   (dialogs.h); after windows.h it takes WCHAR, after guest_win32.h char.
   Fill controls and control_count, then give controls_template and controls_hook to
   GetOpenFileName; afterwards each has what was chosen. */
#ifdef AH_GUEST_WIN32_H
#define CONTROL_CALL(name) name##A
#define CONTROL_TEXT(text) text
typedef char CONTROL_LETTER;
#else
#define CONTROL_CALL(name) name##W
#define CONTROL_TEXT(text) L##text
typedef WCHAR CONTROL_LETTER;
#endif
#define CONTROLS 8
#define CONTROL_FLAGS 0xa0 /* OFN_ENABLEHOOK, OFN_ENABLETEMPLATEHANDLE */
static struct
{
    const CONTROL_LETTER *label, *rows; /* rows: each ends with a zero, the last is empty; NULL for a check box */
    int active;                         /* the row, -1 for none; 1 for a check */
    void *text, *box;
} controls[CONTROLS];
static unsigned control_count;
static int controls_shown;              /* the common dialog has its size */

/* Below the others, in line with the list "Files of type" and the text before it. Their
   dialog lies under the whole common one, which has grown by the height of the template. */
static void controls_place(void *dialog)
{
    void *common = GetParent(dialog), *list = GetDlgItem(common, 0x470), *name = GetDlgItem(common, 0x441); /* cmb1, stc2 */
    RECT own, space, line = {5, 54, 209, 17}, at; /* in dialog units, where the common one has other controls */
    unsigned i;
    int y = 0;

    MapDialogRect(dialog, &line);
    GetClientRect(common, &space);
    GetWindowRect(dialog, &own);
    if (own.right - own.left != space.right || own.bottom - own.top != space.bottom)
    {
        SetWindowPos(dialog, 0, 0, 0, space.right, space.bottom, 0x14); /* not activated or raised; it comes here again */
        return;
    }
    if (list && name)
    {
        GetWindowRect(name, &at);
        line.left = at.left - own.left;
        GetWindowRect(list, &at);
        line.top = at.left - own.left;
        line.right = at.right - own.left;
        y = at.bottom - own.top;
    }
    GetWindowRect(GetDlgItem(common, 2), &at); /* Cancel */
    if (y < at.bottom - own.top) y = at.bottom - own.top;
    y += line.bottom / 4;
    for (i = 0; i < control_count; ++i, y += line.bottom)
    {
        if (controls[i].text)
        {
            MoveWindow(controls[i].text, line.left, y + 3, line.top - line.left - 4, line.bottom - 4, 1);
            MoveWindow(controls[i].box, line.top, y, line.right - line.top, 200, 1);
        }
        else MoveWindow(controls[i].box, line.top, y, line.right - line.top, line.bottom - 4, 1);
    }
}

static unsigned __stdcall controls_hook(void *dialog, unsigned message, unsigned wparam, int lparam)
{
    unsigned i;

    (void)wparam;
    if (message == 0x110) /* WM_INITDIALOG */
        for (controls_shown = 0, i = 0; i < control_count; ++i)
        {
            const unsigned font = (unsigned)CONTROL_CALL(SendMessage)(dialog, 0x31, 0, 0); /* WM_GETFONT */
            const CONTROL_LETTER *row = controls[i].rows;
            CONTROL_LETTER label[256];
            unsigned n = 0, from;

            for (from = 0; controls[i].label[from] && n < 253; ++from) /* no & for a key */
                if ((label[n++] = controls[i].label[from]) == '&') label[n++] = '&';
            label[n] = 0;
            if (row)
            {
                controls[i].text = CONTROL_CALL(CreateWindowEx)(0, CONTROL_TEXT("STATIC"), label, 0x50000000, 0, 0, 0, 0, dialog, 0, 0, 0);
                controls[i].box = CONTROL_CALL(CreateWindowEx)(0, CONTROL_TEXT("COMBOBOX"), 0, 0x50210003, 0, 0, 0, 200, dialog, 0, 0, 0); /* a drop-down list */
                CONTROL_CALL(SendMessage)(controls[i].text, 0x30, font, 0); /* WM_SETFONT */
            }
            else controls[i].box = CONTROL_CALL(CreateWindowEx)(0, CONTROL_TEXT("BUTTON"), label, 0x50010003, 0, 0, 0, 0, dialog, 0, 0, 0); /* a check box */
            CONTROL_CALL(SendMessage)(controls[i].box, 0x30, font, 0);
            while (row && *row)
            {
                CONTROL_CALL(SendMessage)(controls[i].box, 0x143, 0, (int)row); /* CB_ADDSTRING */
                while (*row++) {}
            }
            CONTROL_CALL(SendMessage)(controls[i].box, controls[i].rows ? 0x14e : 0xf1, (unsigned)controls[i].active, 0); /* CB_SETCURSEL, BM_SETCHECK */
        }
    else if (message == 2) /* WM_DESTROY */
        for (i = 0; i < control_count; ++i) controls[i].active = CONTROL_CALL(SendMessage)(controls[i].box, controls[i].rows ? 0x147 : 0xf0, 0, 0);
    if (message == 0x4e && ((const int *)lparam)[2] == -601) controls_shown = 1; /* CDN_INITDONE */
    if (controls_shown && (message == 0x4e || message == 5)) controls_place(dialog); /* WM_SIZE */
    return 0;
}

/* A dialog with nothing in it yet, as high as the controls will be. */
static void *controls_template(void)
{
    static const unsigned short text[] = {
        0x444, 0x5400, 0, 1, 0, 0, 0, 220, 0, 0, 0, 0, 8, 'M', 'S', ' ', 'S', 'h', 'e', 'l', 'l', ' ', 'D', 'l', 'g', 0};
    unsigned short *out = GlobalAlloc(0, sizeof text);
    unsigned i;

    for (i = 0; out && i < sizeof text / 2; ++i) out[i] = text[i];
    if (out) out[8] = (unsigned short)(control_count * 17);
    return out;
}
