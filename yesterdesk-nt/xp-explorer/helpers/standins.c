/* Stand-ins for the XP programs the prefix does not have.
 *
 * One source, built under two names by bridge-wm/build.sh and installed into
 * the 32-bit system directory (w4w extras) only where XP's own file is
 * missing:
 *   hnetwiz.dll   "Set up a home or small office network" (HomeNetWizardRunDll)
 *   wzcdlg.dll    "Set up a wireless network ..." (FlashConfigCreateNetwork)
 * Both open XP's Network Connections folder, where the Linux connections and
 * wireless networks are set up; XP's wizards would set up Windows' own services.
 * Explorer has no setting that hides the two tasks.
 *
 * Both are also the in-process server of the Mail Recipient, the drop target of
 * "E-mail this file" (XP's is sendmail.dll, not registered): the Linux mail
 * program writes a new message with the files (xdg-email). Public Win32 APIs only. */
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <oleidl.h>
#include <wchar.h>

/* By this w4w extras knows the files as ours. */
__attribute__((used)) static const WCHAR mark[] = L"YesterDesk NT stand-in";

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(instance);
    return TRUE;
}

static void open_connections(void)
{
    ShellExecuteW(NULL, NULL, L"C:\\xp\\xp-explorer.exe",
                  L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}\\::{21EC2020-3AEA-1069-A2DD-08002B30309D}"
                  L"\\::{7007ACC7-3202-11D1-AAD2-00805FC1270E}", NULL, SW_SHOWNORMAL);
}

/* rundll32's entry points: void CALLBACK Entry(HWND, HINSTANCE, LPSTR, int) */
void CALLBACK HomeNetWizardRunDll(HWND owner, HINSTANCE instance, LPSTR line, int show)
{
    (void)owner; (void)instance; (void)line; (void)show;
    open_connections();
}

void CALLBACK FlashConfigCreateNetwork(HWND owner, HINSTANCE instance, LPSTR line, int show)
{
    (void)owner; (void)instance; (void)line; (void)show;
    open_connections();
}

static const GUID CLSID_MailRecipient =
    {0x9E56BE60, 0xC50F, 0x11CF, {0x9A, 0x2C, 0x00, 0xA0, 0xC9, 0x0A, 0x90, 0xCE}};

/* Wine's Unix code page, in which its Unix file names are, and a command line's most. */
#define CP_UNIXCP 65010
#define LINE 32767

typedef char *(CDECL *unix_file_name)(const WCHAR *);

/* Append " --attach FILE" with the Unix name of PATH, quoted as Wine splits a
 * command line; FALSE for a folder, a file Linux does not have, or a full line. */
static BOOL attach(WCHAR *line, const WCHAR *path, unix_file_name get)
{
    static const WCHAR option[] = L" --attach \"";
    DWORD attributes = GetFileAttributesW(path);
    WCHAR *wide = NULL, *out = line + wcslen(line);
    size_t slashes = 0;
    char *name;
    int size;
    BOOL ok = FALSE;

    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) || !(name = get(path)))
        return FALSE;
    size = MultiByteToWideChar(CP_UNIXCP, 0, name, -1, NULL, 0);
    if (size && (wide = HeapAlloc(GetProcessHeap(), 0, size * sizeof(WCHAR))) &&
        MultiByteToWideChar(CP_UNIXCP, 0, name, -1, wide, size) &&
        out - line + ARRAYSIZE(option) + 2 * size + 2 < LINE)
    {
        wcscpy(out, option);
        out += ARRAYSIZE(option) - 1;
        for (const WCHAR *in = wide; *in; *out++ = *in++)
        {
            if (*in == '"') for (slashes++; slashes; slashes--) *out++ = '\\';
            slashes = *in == '\\' ? slashes + 1 : 0;
        }
        for (; slashes; slashes--) *out++ = '\\';
        wcscpy(out, L"\"");
        ok = TRUE;
    }
    HeapFree(GetProcessHeap(), 0, wide);
    HeapFree(GetProcessHeap(), 0, name);
    return ok;
}

/* A new message with the files of DROP. */
static void mail(HDROP drop)
{
    static WCHAR line[LINE];
    unix_file_name get = (unix_file_name)(void *)
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION process;
    UINT count = DragQueryFileW(drop, ~0u, NULL, 0), attached = 0;

    wcscpy(line, L"/usr/bin/env -u WINEDEBUG -u WINEDLLOVERRIDES xdg-email");
    for (UINT i = 0; get && i < count; i++)
    {
        WCHAR path[MAX_PATH];
        if (DragQueryFileW(drop, i, path, MAX_PATH)) attached += attach(line, path, get);
    }
    if (!attached || !CreateProcessW(L"Z:\\usr\\bin\\env", line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL,
                                     &startup, &process))
        return;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

static HRESULT WINAPI target_query(IDropTarget *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDropTarget))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI target_ref(IDropTarget *iface)
{
    (void)iface;
    return 2;
}

static HRESULT WINAPI target_enter(IDropTarget *iface, IDataObject *data, DWORD keys, POINTL point, DWORD *effect)
{
    (void)iface; (void)data; (void)keys; (void)point;
    *effect = DROPEFFECT_COPY;
    return S_OK;
}

static HRESULT WINAPI target_over(IDropTarget *iface, DWORD keys, POINTL point, DWORD *effect)
{
    (void)iface; (void)keys; (void)point;
    *effect = DROPEFFECT_COPY;
    return S_OK;
}

static HRESULT WINAPI target_leave(IDropTarget *iface)
{
    (void)iface;
    return S_OK;
}

static HRESULT WINAPI target_drop(IDropTarget *iface, IDataObject *data, DWORD keys, POINTL point, DWORD *effect)
{
    FORMATETC format = {CF_HDROP, NULL, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium;
    (void)iface; (void)keys; (void)point;

    *effect = DROPEFFECT_NONE;
    if (FAILED(data->lpVtbl->GetData(data, &format, &medium))) return S_OK;
    mail(medium.hGlobal);
    ReleaseStgMedium(&medium);
    *effect = DROPEFFECT_COPY;
    return S_OK;
}

static IDropTargetVtbl target_vtbl = {target_query, target_ref, target_ref, target_enter, target_over,
                                      target_leave, target_drop};
static IDropTarget target = {&target_vtbl};

static HRESULT WINAPI factory_query(IClassFactory *iface, REFIID riid, void **out)
{
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IClassFactory))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_ref(IClassFactory *iface)
{
    (void)iface;
    return 2;
}

static HRESULT WINAPI factory_create(IClassFactory *iface, IUnknown *outer, REFIID riid, void **out)
{
    (void)iface;
    *out = NULL;
    if (outer) return CLASS_E_NOAGGREGATION;
    return target_query(&target, riid, out);
}

static HRESULT WINAPI factory_lock(IClassFactory *iface, BOOL lock)
{
    (void)iface; (void)lock;
    return S_OK;
}

static IClassFactoryVtbl factory_vtbl = {factory_query, factory_ref, factory_ref, factory_create, factory_lock};
static IClassFactory factory = {&factory_vtbl};

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void **out)
{
    *out = NULL;
    if (IsEqualCLSID(clsid, &CLSID_MailRecipient)) return factory_query(&factory, riid, out);
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}
