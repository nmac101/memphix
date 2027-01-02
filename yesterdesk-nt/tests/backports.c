/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* The fixes from newer Wine that were changed to fit here (docs/patches/backports.md). */
#define UNICODE
#define _WIN32_WINNT 0x0601
#define GDIPVER 0x0110
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>

static int failures, changing, changed;
#define OK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static LRESULT CALLBACK parent(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_NOTIFY)
    {
        NMHDR *header = (NMHDR *)lparam;
        NMTVITEMCHANGE *change = (NMTVITEMCHANGE *)lparam;
        if (header->code == TVN_ITEMCHANGINGW || header->code == TVN_ITEMCHANGINGA)
        {
            changing++;
            return change->uStateNew & TVIS_CUT; /* refused */
        }
        if (header->code == TVN_ITEMCHANGEDW || header->code == TVN_ITEMCHANGEDA) changed++;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static void tree(void)
{
    WNDCLASSW class = { .lpfnWndProc = parent, .lpszClassName = L"backports" };
    TVINSERTSTRUCTW insert = { .hInsertAfter = TVI_LAST, .item = { .mask = TVIF_TEXT, .pszText = L"item" } };
    HTREEITEM item;
    HWND top, tree;

    RegisterClassW(&class);
    top = CreateWindowW(class.lpszClassName, NULL, WS_OVERLAPPEDWINDOW, 0, 0, 200, 200, NULL, NULL, NULL, NULL);
    tree = CreateWindowW(WC_TREEVIEWW, NULL, WS_CHILD | WS_VISIBLE, 0, 0, 100, 100, top, NULL, NULL, NULL);
    item = (HTREEITEM)SendMessageW(tree, TVM_INSERTITEMW, 0, (LPARAM)&insert);
    changing = changed = 0;
    TreeView_SetItemState(tree, item, TVIS_BOLD, TVIS_BOLD);
    OK(changing == 1 && changed == 1);
    OK(TreeView_GetItemState(tree, item, TVIS_BOLD) & TVIS_BOLD);
    TreeView_SetItemState(tree, item, TVIS_CUT, TVIS_CUT);
    OK(changing == 2 && changed == 1);
    OK(!(TreeView_GetItemState(tree, item, TVIS_CUT) & TVIS_CUT));
    TreeView_SelectItem(tree, item);
    OK(TreeView_GetSelection(tree) == item && changed >= 2);
    DestroyWindow(top);
}

static HDC canvas(DWORD **pixels, int width, int height)
{
    BITMAPINFO info = { .bmiHeader = { .biSize = sizeof(info.bmiHeader), .biWidth = width, .biHeight = -height, .biPlanes = 1, .biBitCount = 32 } };
    HDC dc = CreateCompatibleDC(NULL);

    SelectObject(dc, CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)pixels, NULL, 0));
    PatBlt(dc, 0, 0, width, height, WHITENESS);
    return dc;
}

/* A text in the middle of a rectangle whose y axis goes up. */
static void text(void)
{
    DWORD *pixels;
    HDC dc = canvas(&pixels, 100, 100);
    RECT rect = { 0, 90, 100, 10 };
    int first = -1, last = -1, i;

    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 100, 100, NULL);
    SetViewportExtEx(dc, 100, -100, NULL);
    SetViewportOrgEx(dc, 0, 100, NULL);
    DrawTextW(dc, L"HHH", -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOCLIP);
    GdiFlush();
    for (i = 0; i < 100 * 100; i++)
        if (!(pixels[i] & 0xff)) { if (first < 0) first = i / 100; last = i / 100; }
    printf("text in lines %d to %d\n", first, last);
    OK(first >= 0 && abs(first + last - 100) <= 8);
}

/* GDI+ smooths the edges of a circle on a window's or a bitmap's DC. */
static void circle(void)
{
    struct { UINT32 version; void *debug; BOOL thread, codecs; } input = { .version = 1 };
    HMODULE gdiplus = LoadLibraryW(L"gdiplus.dll");
    int (WINAPI *startup)(ULONG_PTR *, void *, void *) = (void *)GetProcAddress(gdiplus, "GdiplusStartup");
    int (WINAPI *from_dc)(HDC, void **) = (void *)GetProcAddress(gdiplus, "GdipCreateFromHDC");
    int (WINAPI *smoothing)(void *, int) = (void *)GetProcAddress(gdiplus, "GdipSetSmoothingMode");
    int (WINAPI *solid)(DWORD, void **) = (void *)GetProcAddress(gdiplus, "GdipCreateSolidFill");
    int (WINAPI *fill)(void *, void *, int, int, int, int) = (void *)GetProcAddress(gdiplus, "GdipFillEllipseI");
    void *graphics, *brush;
    ULONG_PTR token;
    DWORD *pixels;
    HDC dc = canvas(&pixels, 50, 50);
    int i, grey = 0;

    OK(!startup(&token, &input, NULL) && !from_dc(dc, &graphics) && !solid(0xff000000, &brush));
    OK(!smoothing(graphics, 4) && !fill(graphics, brush, 5, 5, 40, 40)); /* SmoothingModeAntiAlias */
    GdiFlush();
    for (i = 0; i < 50 * 50; i++) grey += (pixels[i] & 0xff) > 0x10 && (pixels[i] & 0xff) < 0xf0;
    printf("%d grey pixels\n", grey);
    OK(grey > 40);
    OK(!(pixels[25 * 50 + 25] & 0xffffff));
}

int main(void)
{
    static const char manifest[] = "<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'><dependency>"
        "<dependentAssembly><assemblyIdentity type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' "
        "processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'/></dependentAssembly></dependency></assembly>";
    WCHAR path[MAX_PATH + 32];
    ACTCTXW context = { sizeof(context), .lpSource = path };
    ULONG_PTR cookie;
    HANDLE handle;
    FILE *file;

    GetTempPathW(MAX_PATH, path);
    wcscat(path, L"backports.manifest");
    if (!(file = _wfopen(path, L"wb"))) return 2;
    fputs(manifest, file);
    fclose(file);
    handle = CreateActCtxW(&context);
    DeleteFileW(path);
    OK(handle != INVALID_HANDLE_VALUE && ActivateActCtx(handle, &cookie));
    LoadLibraryW(L"comctl32.dll");
    tree();
    text();
    circle();
    printf("backports: %s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
