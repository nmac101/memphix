/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* automation.dll: reads lists, trees and menus for automation.exe from inside
 * the program that has them, as only there their texts can be asked for. A hook
 * of the window's thread (SetWindowsHookEx) brings it in, and Wine keeps it
 * there until the program ends. */
#define COBJMACROS
#include "automation-hook.h"
#include <commctrl.h>
#include <oleacc.h>
#include <stdio.h>
#include <wchar.h>

enum kind { NONE, LIST, TREE, TABS, TOOLBAR, LISTBOX, COMBO, STATUS };
struct row { WCHAR text[1024]; RECT at; int depth; BOOL selected, disabled, closed, hidden; };
static struct automation *shared;

static void say(const WCHAR *format, ...)
{
    va_list arguments;
    int room = (int)(ARRAYSIZE(shared->out) - shared->length), wrote;
    va_start(arguments, format);
    wrote = _vsnwprintf(shared->out + shared->length, room, format, arguments);
    va_end(arguments);
    if (wrote >= 0 && wrote < room) shared->length += wrote;
    shared->out[min(shared->length, ARRAYSIZE(shared->out) - 1)] = 0;
}

static void one_line(WCHAR *text)
{
    for (; *text; text++) if (*text < ' ') *text = ' ';
}

static enum kind kind_of(HWND hwnd)
{
    static const struct { const WCHAR *name; enum kind kind; } names[] = {
        {L"syslistview", LIST}, {L"systreeview", TREE}, {L"systabcontrol", TABS}, {L"toolbarwindow", TOOLBAR},
        {L"listbox", LISTBOX}, {L"combolbox", LISTBOX}, {L"comboboxex", NONE}, {L"combobox", COMBO}, {L"statusbar", STATUS}};
    WCHAR name[128] = L"";
    GetClassNameW(hwnd, name, ARRAYSIZE(name));
    _wcslwr(name);
    for (unsigned i = 0; i < ARRAYSIZE(names); i++) if (wcsstr(name, names[i].name)) return names[i].kind;
    return NONE;
}

/* A list whose program draws it and keeps the texts to itself. */
static BOOL without_texts(HWND hwnd, enum kind kind)
{
    LONG style = GetWindowLongW(hwnd, GWL_STYLE);
    if (kind == LISTBOX) return style & (LBS_OWNERDRAWFIXED | LBS_OWNERDRAWVARIABLE) && !(style & LBS_HASSTRINGS);
    return kind == COMBO && style & (CBS_OWNERDRAWFIXED | CBS_OWNERDRAWVARIABLE) && !(style & CBS_HASSTRINGS);
}

/* The name of a button that has only a picture is its tip. */
static void tip(HWND hwnd, const TBBUTTON *button, WCHAR *text, int size)
{
    NMTBGETINFOTIPW info = {{hwnd, GetDlgCtrlID(hwnd), TBN_GETINFOTIPW}, text, size, button->idCommand, button->dwData};
    text[0] = 0;
    SendMessageW(GetParent(hwnd), WM_NOTIFY, info.hdr.idFrom, (LPARAM)&info);
}

static void read_row(HWND hwnd, enum kind kind, int i, HTREEITEM node, int columns, struct row *row)
{
    memset(row, 0, sizeof(*row));
    if (kind == LIST)
    {
        for (int c = 0, at = 0; c < columns && at < 700; c++)
        {
            LVITEMW item = {.iSubItem = c, .cchTextMax = 260};
            if (c) at += swprintf(row->text + at, 4, L" | ");
            item.pszText = row->text + at;
            SendMessageW(hwnd, LVM_GETITEMTEXTW, i, (LPARAM)&item);
            if (item.pszText != row->text + at) lstrcpynW(row->text + at, item.pszText ? item.pszText : L"", 260);
            at += lstrlenW(row->text + at);
        }
        row->selected = SendMessageW(hwnd, LVM_GETITEMSTATE, i, LVIS_SELECTED) != 0;
        row->at.left = LVIR_ICON;
        if (!SendMessageW(hwnd, LVM_GETITEMRECT, i, (LPARAM)&row->at)) SetRectEmpty(&row->at);
    }
    else if (kind == TREE)
    {
        TVITEMW item = {.mask = TVIF_TEXT | TVIF_STATE | TVIF_CHILDREN | TVIF_HANDLE, .hItem = node, .stateMask = TVIS_EXPANDED,
                        .pszText = row->text, .cchTextMax = 260};
        HTREEITEM up = node;
        SendMessageW(hwnd, TVM_GETITEMW, 0, (LPARAM)&item);
        row->selected = TreeView_GetSelection(hwnd) == node;
        row->closed = item.cChildren && !(item.state & TVIS_EXPANDED);
        while (row->depth < 64 && (up = TreeView_GetParent(hwnd, up))) row->depth++;
        memcpy(&row->at, &node, sizeof(node));
        if (!SendMessageW(hwnd, TVM_GETITEMRECT, TRUE, (LPARAM)&row->at)) SetRectEmpty(&row->at);
    }
    else if (kind == TABS)
    {
        TCITEMW item = {.mask = TCIF_TEXT, .pszText = row->text, .cchTextMax = 260};
        SendMessageW(hwnd, TCM_GETITEMW, i, (LPARAM)&item);
        row->selected = TabCtrl_GetCurSel(hwnd) == i;
        if (!SendMessageW(hwnd, TCM_GETITEMRECT, i, (LPARAM)&row->at)) SetRectEmpty(&row->at);
    }
    else if (kind == TOOLBAR)
    {
        TBBUTTON button = {0};
        LRESULT length;
        SendMessageW(hwnd, TB_GETBUTTON, i, (LPARAM)&button);
        row->hidden = button.fsState & TBSTATE_HIDDEN || button.fsStyle & BTNS_SEP;
        if (row->hidden) return;
        length = SendMessageW(hwnd, TB_GETBUTTONTEXTW, button.idCommand, 0);
        if (length > 0 && length < (LRESULT)ARRAYSIZE(row->text)) SendMessageW(hwnd, TB_GETBUTTONTEXTW, button.idCommand, (LPARAM)row->text);
        if (!row->text[0]) tip(hwnd, &button, row->text, ARRAYSIZE(row->text));
        row->disabled = !(button.fsState & TBSTATE_ENABLED);
        row->selected = button.fsState & TBSTATE_CHECKED;
        if (!SendMessageW(hwnd, TB_GETITEMRECT, i, (LPARAM)&row->at)) SetRectEmpty(&row->at);
    }
    else if (kind == STATUS)
    {
        if (LOWORD(SendMessageW(hwnd, SB_GETTEXTLENGTHW, i, 0)) < ARRAYSIZE(row->text)) SendMessageW(hwnd, SB_GETTEXTW, i, (LPARAM)row->text);
        if (!SendMessageW(hwnd, SB_GETRECT, i, (LPARAM)&row->at)) SetRectEmpty(&row->at);
    }
    else
    {
        BOOL combo = kind == COMBO;
        LRESULT length = without_texts(hwnd, kind) ? -1 : SendMessageW(hwnd, combo ? CB_GETLBTEXTLEN : LB_GETTEXTLEN, i, 0);
        if (length >= 0 && length < (LRESULT)ARRAYSIZE(row->text)) SendMessageW(hwnd, combo ? CB_GETLBTEXT : LB_GETTEXT, i, (LPARAM)row->text);
        row->selected = combo ? SendMessageW(hwnd, CB_GETCURSEL, 0, 0) == i : SendMessageW(hwnd, LB_GETSEL, i, 0) > 0;
        if (combo || SendMessageW(hwnd, LB_GETITEMRECT, i, (LPARAM)&row->at) == LB_ERR) SetRectEmpty(&row->at);
    }
    one_line(row->text);
}

static int count_rows(HWND hwnd, enum kind kind)
{
    static const UINT count[] = {0, LVM_GETITEMCOUNT, TVM_GETCOUNT, TCM_GETITEMCOUNT, TB_BUTTONCOUNT, LB_GETCOUNT, CB_GETCOUNT, SB_GETPARTS};
    return (int)SendMessageW(hwnd, count[kind], 0, 0);
}

static void choose(HWND hwnd, enum kind kind, int i, HTREEITEM node, BOOL add)
{
    if (kind == LIST)
    {
        if (!add) ListView_SetItemState(hwnd, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_SetItemState(hwnd, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    else if (kind == TREE) TreeView_SelectItem(hwnd, node);
    else if (kind == TABS) TabCtrl_SetCurFocus(hwnd, i); /* tells the program */
    else if (kind == LISTBOX || kind == COMBO)
    {
        if (kind == COMBO) SendMessageW(hwnd, CB_SETCURSEL, i, 0);
        else if (GetWindowLongW(hwnd, GWL_STYLE) & (LBS_MULTIPLESEL | LBS_EXTENDEDSEL))
        {
            if (!add) SendMessageW(hwnd, LB_SETSEL, FALSE, -1);
            SendMessageW(hwnd, LB_SETSEL, TRUE, i);
        }
        else SendMessageW(hwnd, LB_SETCURSEL, i, 0);
        PostMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), LBN_SELCHANGE), (LPARAM)hwnd); /* CBN_SELCHANGE is the same */
    }
    else { say(L"error: its rows are clicked, not selected"); return; }
    say(L"ok");
}

/* rows: all of them. row: the place of row A, brought into view. select: chooses row A. */
static void rows(HWND hwnd)
{
    enum kind kind = kind_of(hwnd);
    BOOL all = !wcscmp(shared->what, L"rows");
    HWND header = kind == LIST ? (HWND)SendMessageW(hwnd, LVM_GETHEADER, 0, 0) : NULL;
    BOOL report = (GetWindowLongW(hwnd, GWL_STYLE) & LVS_TYPEMASK) == LVS_REPORT;
    int columns = header && report ? min(8, max(1, (int)SendMessageW(header, HDM_GETITEMCOUNT, 0, 0))) : 1, count;
    HTREEITEM node = kind == TREE ? TreeView_GetRoot(hwnd) : NULL;
    static struct row row;
    if (!kind) { say(L"error: not a list, tree, combo box, toolbar or tab control"); return; }
    count = count_rows(hwnd, kind);
    if (all) say(L"ok\n");
    for (int i = 0; i < count && (all ? i < 2000 : i <= shared->a) && (kind != TREE || node); i++)
    {
        if (!all && i < shared->a) { if (kind == TREE) node = TreeView_GetNextVisible(hwnd, node); continue; }
        if (!wcscmp(shared->what, L"select")) { choose(hwnd, kind, i, node, shared->b); return; }
        if (!all && kind == LIST) ListView_EnsureVisible(hwnd, i, FALSE);
        if (!all && kind == TREE) TreeView_EnsureVisible(hwnd, node);
        read_row(hwnd, kind, i, node, columns, &row);
        if (!all) { say(L"%d %d %d %d", (int)row.at.left, (int)row.at.top, (int)row.at.right, (int)row.at.bottom); return; }
        if (kind == TREE) node = TreeView_GetNextVisible(hwnd, node);
        if (row.hidden) continue;
        say(L"%*lsrow %d \"%ls\"", row.depth * 2, L"", i, row.text);
        if (row.at.right > row.at.left)
            say(L" inside at %d,%d size %dx%d", (int)row.at.left, (int)row.at.top, (int)(row.at.right - row.at.left), (int)(row.at.bottom - row.at.top));
        say(L"%ls%ls%ls\n", row.selected ? L" selected" : L"", row.disabled ? L" disabled" : L"", row.closed ? L" closed" : L"");
    }
    if (!all) say(L"error: there is no such row");
}

/* "&Open...\tCtrl+O" is "Open...". */
static void item_text(HMENU menu, int i, WCHAR *text, int size)
{
    MENUITEMINFOW info = {.cbSize = sizeof(info), .fMask = MIIM_STRING, .dwTypeData = text, .cch = size};
    WCHAR *to = text;
    text[0] = 0;
    GetMenuItemInfoW(menu, i, TRUE, &info);
    for (const WCHAR *from = text; *from && *from != '\t'; from++) if (*from != '&') *to++ = *from;
    *to = 0;
    one_line(text);
}

/* The menu of a window, or the one that an open menu is. */
static HMENU menu_of(HWND hwnd)
{
    WCHAR name[16] = L"";
    GetClassNameW(hwnd, name, ARRAYSIZE(name));
    if (!wcscmp(name, L"#32768")) return (HMENU)SendMessageW(hwnd, 0x1e1 /* MN_GETHMENU */, 0, 0);
    return GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD ? NULL : GetMenu(hwnd);
}

static void list_menu(HMENU menu, int depth)
{
    int count = GetMenuItemCount(menu);
    WCHAR text[256];
    for (int i = 0; i < count && depth < 8; i++)
    {
        HMENU below = GetSubMenu(menu, i);
        UINT state = GetMenuState(menu, i, MF_BYPOSITION);
        item_text(menu, i, text, ARRAYSIZE(text));
        if (!text[0] && !below) continue;
        say(L"%*lsmenu \"%ls\"%ls%ls\n", depth * 2, L"", text, state & (MF_GRAYED | MF_DISABLED) ? L" disabled" : L"",
            !below && state & MF_CHECKED ? L" checked" : L"");
        if (below) list_menu(below, depth + 1);
    }
}

/* The window that shows an open menu. */
static HWND shown(HMENU menu)
{
    HWND hwnd = NULL;
    while ((hwnd = FindWindowExW(NULL, hwnd, L"#32768", NULL)))
        if (GetWindowThreadProcessId(hwnd, NULL) == GetCurrentThreadId() && IsWindowVisible(hwnd) && menu_of(hwnd) == menu) return hwnd;
    return NULL;
}

/* item: the place of an item of an open menu or the menu bar. pick: chooses it. */
static void pick(HWND hwnd)
{
    HMENU menu = menu_of(hwnd);
    WCHAR *name = shared->text, *bar, text[256];
    for (;;)
    {
        int count = GetMenuItemCount(menu), at = -1;
        if ((bar = wcschr(name, '|'))) *bar = 0;
        /* "Open" finds "Open..." too, when nothing has that very name. */
        for (int dots = 0; dots < 2; dots++)
            for (int i = 0; i < count && at < 0; i++)
            {
                size_t length = wcslen(name);
                item_text(menu, i, text, ARRAYSIZE(text));
                if (dots ? !_wcsnicmp(text, name, length) && !wcscmp(text + length, L"...") : !_wcsicmp(text, name)) at = i;
            }
        if (at < 0) { say(L"error: no menu item \"%ls\"", name); return; }
        if (GetMenuState(menu, at, MF_BYPOSITION) & (MF_GRAYED | MF_DISABLED)) { say(L"error: the menu item is disabled"); return; }
        if (bar) { menu = GetSubMenu(menu, at); name = bar + 1; continue; }
        if (!wcscmp(shared->what, L"item"))
        {
            BOOL strip = !(GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD) && menu == GetMenu(hwnd);
            HWND window = strip ? hwnd : shown(menu);
            RECT r;
            POINT middle;
            if (!window || !GetMenuItemRect(window, menu, at, &r)) { say(L"error: that menu is not open"); return; }
            middle.x = (r.left + r.right) / 2;
            middle.y = (r.top + r.bottom) / 2;
            if (strip && GetAncestor(WindowFromPoint(middle), GA_ROOT) != hwnd) { say(L"error: that menu is covered"); return; }
            say(L"%d %d", (int)middle.x, (int)middle.y);
            return;
        }
        if (GetSubMenu(menu, at)) { say(L"error: that is a submenu; name one of its items"); return; }
        PostMessageW(hwnd, WM_COMMAND, GetMenuItemID(menu, at), 0);
        say(L"ok");
        return;
    }
}

/* The texts that a picture of a window is made of, and where they are. */
struct heard { HWND hwnd; POINT origin, kept[16]; int depth; };
static int CALLBACK hear(HDC dc, HANDLETABLE *table, const ENHMETARECORD *record, int count, LPARAM data)
{
    struct heard *heard = (struct heard *)data;
    (void)dc; (void)table; (void)count;
    if (record->iType == EMR_SETVIEWPORTORGEX)
    {
        heard->origin.x = ((const EMRSETVIEWPORTORGEX *)record)->ptlOrigin.x;
        heard->origin.y = ((const EMRSETVIEWPORTORGEX *)record)->ptlOrigin.y;
    }
    else if (record->iType == EMR_SAVEDC) { if (heard->depth < 16) heard->kept[heard->depth] = heard->origin; heard->depth++; }
    else if (record->iType == EMR_RESTOREDC) { if (heard->depth && --heard->depth < 16) heard->origin = heard->kept[heard->depth]; }
    else if (record->iType == EMR_EXTTEXTOUTW)
    {
        const EMREXTTEXTOUTW *drawn = (const EMREXTTEXTOUTW *)record;
        WCHAR text[256];
        int length = min((int)drawn->emrtext.nChars, 255);
        if (drawn->emrtext.fOptions & ETO_GLYPH_INDEX || !length) return 1;
        memcpy(text, (const char *)record + drawn->emrtext.offString, length * sizeof(WCHAR));
        text[length] = 0;
        one_line(text);
        if (text[wcsspn(text, L" ")])
            say(L"text \"%ls\" at %d,%d in %x\n", text, (int)(heard->origin.x + drawn->emrtext.ptlReference.x),
                (int)(heard->origin.y + drawn->emrtext.ptlReference.y), (unsigned)(UINT_PTR)heard->hwnd);
    }
    return 1;
}

/* What a window of Explorer that has no controls says to a screen reader
 * (Microsoft Active Accessibility): the names, each once, and where they are. */
static void tell(HWND hwnd, IAccessible *of, const VARIANT *child, int depth)
{
    BSTR name = NULL;
    LONG x, y, wide, high, count = 0, got = 0;
    VARIANT children[64];
    POINT at;
    if (SUCCEEDED(IAccessible_get_accName(of, *child, &name)) && name)
    {
        one_line(name);
        if (name[wcsspn(name, L" ")] && SUCCEEDED(IAccessible_accLocation(of, &x, &y, &wide, &high, *child)) && wide > 0 && high > 0)
        {
            at.x = x + min(wide, high) / 2;
            at.y = y + high / 2;
            ScreenToClient(hwnd, &at);
            say(L"text \"%.255ls\" at %d,%d in %x\n", name, (int)at.x, (int)at.y, (unsigned)(UINT_PTR)hwnd);
        }
        SysFreeString(name);
    }
    if (child->lVal != CHILDID_SELF || depth > 12 || FAILED(IAccessible_get_accChildCount(of, &count)) || count < 1) return;
    if (FAILED(AccessibleChildren(of, 0, min(count, 64), children, &got))) return;
    for (LONG i = 0; i < got; i++)
    {
        static const VARIANT self = {.vt = VT_I4};
        IAccessible *below = NULL;
        HWND its = NULL;
        if (children[i].vt == VT_I4) tell(hwnd, of, &children[i], depth + 1);
        else if (children[i].vt == VT_DISPATCH && children[i].pdispVal &&
                 SUCCEEDED(IDispatch_QueryInterface(children[i].pdispVal, &IID_IAccessible, (void **)&below)))
        {
            /* Windows inside it are asked on their own. */
            if (FAILED(WindowFromAccessibleObject(below, &its)) || its == hwnd) tell(hwnd, below, &self, depth + 1);
            IAccessible_Release(below);
        }
        VariantClear(&children[i]);
    }
}

static void accessible(HWND hwnd)
{
    static const VARIANT self = {.vt = VT_I4};
    WCHAR name[32] = L"";
    IAccessible *root = NULL;
    GetClassNameW(hwnd, name, ARRAYSIZE(name));
    if (wcscmp(name, L"DirectUIHWND") || FAILED(AccessibleObjectFromWindow(hwnd, OBJID_CLIENT, &IID_IAccessible, (void **)&root)) || !root) return;
    tell(hwnd, root, &self, 0);
    IAccessible_Release(root);
}

static BOOL CALLBACK draw(HWND hwnd, LPARAM below)
{
    struct heard heard = {.hwnd = hwnd};
    RECT area;
    HDC dc;
    HENHMETAFILE picture;
    if (GetWindowThreadProcessId(hwnd, NULL) != GetCurrentThreadId() || !IsWindowVisible(hwnd)) return TRUE;
    GetClientRect(hwnd, &area);
    if (!IsRectEmpty(&area) && (dc = CreateEnhMetaFileW(NULL, NULL, NULL, NULL)))
    {
        SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT | PRF_ERASEBKGND);
        if ((picture = CloseEnhMetaFile(dc)))
        {
            EnumEnhMetaFile(NULL, picture, hear, &heard, &area);
            DeleteEnhMetaFile(picture);
        }
    }
    accessible(hwnd);
    if (below) EnumChildWindows(hwnd, draw, FALSE);
    return TRUE;
}

static void serve(HWND hwnd)
{
    HANDLE memory = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, AUTOMATION);
    if (memory && (shared = MapViewOfFile(memory, FILE_MAP_ALL_ACCESS, 0, 0, 0)))
    {
        HMENU menu;
        if (!wcscmp(shared->what, L"menu")) { if ((menu = menu_of(hwnd))) list_menu(menu, shared->a); }
        else if (!wcscmp(shared->what, L"item") || !wcscmp(shared->what, L"pick")) pick(hwnd);
        else if (!wcscmp(shared->what, L"drawn")) { say(L"ok\n"); draw(hwnd, TRUE); }
        else rows(hwnd);
        shared->done = TRUE;
        UnmapViewOfFile(shared);
    }
    if (memory) CloseHandle(memory);
}

LRESULT CALLBACK automation_hook(int code, WPARAM wp, LPARAM lp)
{
    static UINT asked;
    const CWPSTRUCT *sent = (const CWPSTRUCT *)lp;
    if (!asked) asked = RegisterWindowMessageW(AUTOMATION);
    if (code == HC_ACTION && sent->message == asked) serve(sent->hwnd);
    return CallNextHookEx(NULL, code, wp, lp);
}
