/* SPDX-License-Identifier: GPL-2.0-or-later */
/* update.dll: Windows Update in the Internet Explorer 6 of XP
 * (yesterdesk-shared/windows-update/WINDOWS-UPDATE.md). With update.c, the
 * control of the pages, it has a helper object of the browser, which answers
 * http://windowsupdate.microsoft.com inside that browser alone: no name is
 * resolved. The pages come from windows-update/server beside this file, which
 * starts with the first page and ends with the browser. It listens on this
 * computer only, for who knows the word that it tells its starter. */
#define COBJMACROS
#include <winsock2.h>
#include <windows.h>
#include <urlmon.h>
#include <ocidl.h>
#include <shlwapi.h>
#include <stdio.h>

#ifndef CP_UNIXCP
#define CP_UNIXCP 65010 /* of Wine: what file names are in */
#endif
#define SITE L"http://windowsupdate.microsoft.com"

static const GUID helper_class = {0x7c2c1f0e, 0x5a0b, 0x4b6e, {0x9d, 0x0b, 0x52, 0x1e, 0x6a, 0x0f, 0x33, 0xc4}};
static const GUID protocol_class = {0x7c2c1f0f, 0x5a0b, 0x4b6e, {0x9d, 0x0b, 0x52, 0x1e, 0x6a, 0x0f, 0x33, 0xc4}};
static CRITICAL_SECTION guard;
static HMODULE self;
static char word[64];
static unsigned short port;
static SOCKET browser; /* the server ends when this is closed, with the browser */

static SOCKET reach(void)
{
    SOCKADDR_IN to = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    int size = strlen(word);
    if (s == INVALID_SOCKET || (!connect(s, (SOCKADDR *)&to, sizeof(to)) && send(s, word, size, 0) == size)) return s;
    closesocket(s);
    return INVALID_SOCKET;
}

/* Wine gives a Linux program that a windowed one starts no pipes, so the server
 * answers in a file. */
static BOOL start_server(void)
{
    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION process;
    char *(CDECL *unix_name)(const WCHAR *) = (void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "wine_get_unix_file_name");
    WCHAR path[MAX_PATH], folder[MAX_PATH], file[MAX_PATH + 40], line[3 * MAX_PATH], names[2][MAX_PATH];
    char answer[80] = "", *name;
    unsigned number;
    HANDLE told;
    DWORD got;

    if (!unix_name || !GetModuleFileNameW(self, path, ARRAYSIZE(path) - 24) || !GetTempPathW(ARRAYSIZE(folder), folder)) return FALSE;
    wcscpy(PathFindFileNameW(path), L"windows-update\\server");
    swprintf(file, ARRAYSIZE(file), L"%lsupdate-%lx-%lx", folder, GetCurrentProcessId(), GetTickCount());
    for (int i = 0; i < 2; i++)
    {
        if (!(name = unix_name(i ? file : path))) return FALSE;
        MultiByteToWideChar(CP_UNIXCP, 0, name, -1, names[i], MAX_PATH);
        HeapFree(GetProcessHeap(), 0, name);
    }
    swprintf(line, ARRAYSIZE(line), L"/usr/bin/env -u WINEDEBUG -u WINEDLLOVERRIDES \"%ls\" --listen \"%ls\"", names[0], names[1]);
    if (!CreateProcessW(L"Z:\\usr\\bin\\env", line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process)) return FALSE;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    for (int i = 0; i < 400; i++, Sleep(50)) /* 20 seconds */
        if ((told = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL)) != INVALID_HANDLE_VALUE)
        {
            if (!ReadFile(told, answer, sizeof(answer) - 1, &got, NULL)) got = 0;
            answer[got] = 0;
            CloseHandle(told);
            DeleteFileW(file);
            break;
        }
    if (sscanf(answer, "%u %63s", &number, word) != 2) return FALSE;
    port = number;
    return (browser = reach()) != INVALID_SOCKET;
}

/* A connection to the server, for update.c too. */
unsigned update_connection(void)
{
    static WSADATA data;
    SOCKET s = INVALID_SOCKET;

    EnterCriticalSection(&guard);
    if (data.wVersion || !WSAStartup(MAKEWORD(2, 2), &data))
    {
        if (port) s = reach();
        if (s == INVALID_SOCKET && start_server()) s = reach();
    }
    LeaveCriticalSection(&guard);
    return s;
}

/* The page at PATH: its text after the head, the head itself and its status. */
static char *fetch(const WCHAR *path, DWORD *size, char *head, int room, int *status)
{
    char ask[2400], *all = NULL, *grown, *end;
    DWORD used = 0, space = 0;
    SOCKET s = update_connection();
    int got, length;

    if (s == INVALID_SOCKET) return NULL;
    length = snprintf(ask, sizeof(ask), "GET %ls HTTP/1.0\r\nHost: windowsupdate.microsoft.com\r\n\r\n", *path ? path : L"/");
    if (length > 0 && length < (int)sizeof(ask) && send(s, ask, length, 0) == length)
        do
        {
            if (used + 16384 > space)
            {
                if (!(grown = realloc(all, space = (used + 16384) * 2))) break;
                all = grown;
            }
            if ((got = recv(s, all + used, space - used - 1, 0)) > 0) used += got;
        } while (got > 0);
    closesocket(s);
    if (all) all[used] = 0;
    if (!all || !(end = strstr(all, "\r\n\r\n")) || sscanf(all, "HTTP/%*s %d", status) != 1)
    {
        free(all);
        return NULL;
    }
    *end = 0;
    lstrcpynA(head, all, room);
    *size = used - (end + 4 - all);
    memmove(all, end + 4, *size);
    return all;
}

/* A line of the head, without its end. */
static BOOL field(const char *head, const char *name, WCHAR *value, int room)
{
    const char *at = StrStrIA(head, name);
    int length;
    if (!at) return FALSE;
    at += strlen(name);
    length = MultiByteToWideChar(CP_ACP, 0, at, strcspn(at, ";\r\n"), value, room - 1);
    value[length] = 0;
    return length > 0;
}

typedef struct
{
    IInternetProtocol IInternetProtocol_iface;
    IUnknown inner;  /* what urlmon holds when it makes this a part of an object of its own */
    IUnknown *outer; /* whose references count: that object, or inner */
    LONG references;
    char *page;
    DWORD size, at;
} Page;

static HRESULT WINAPI page_query(IInternetProtocol *iface, REFIID id, void **out) { return IUnknown_QueryInterface(((Page *)iface)->outer, id, out); }
static ULONG WINAPI page_add(IInternetProtocol *iface) { return IUnknown_AddRef(((Page *)iface)->outer); }
static ULONG WINAPI page_release(IInternetProtocol *iface) { return IUnknown_Release(((Page *)iface)->outer); }

static HRESULT WINAPI inner_query(IUnknown *iface, REFIID id, void **out)
{
    Page *page = CONTAINING_RECORD(iface, Page, inner);
    *out = NULL;
    if (IsEqualIID(id, &IID_IUnknown)) *out = iface;
    else if (IsEqualIID(id, &IID_IInternetProtocolRoot) || IsEqualIID(id, &IID_IInternetProtocol)) *out = &page->IInternetProtocol_iface;
    else return E_NOINTERFACE;
    IUnknown_AddRef((IUnknown *)*out);
    return S_OK;
}
static ULONG WINAPI inner_add(IUnknown *iface) { return InterlockedIncrement(&CONTAINING_RECORD(iface, Page, inner)->references); }
static ULONG WINAPI inner_release(IUnknown *iface)
{
    Page *page = CONTAINING_RECORD(iface, Page, inner);
    ULONG left = InterlockedDecrement(&page->references);
    if (!left)
    {
        free(page->page);
        free(page);
    }
    return left;
}
static IUnknownVtbl inner_calls = {inner_query, inner_add, inner_release};
static HRESULT WINAPI page_start(IInternetProtocol *iface, LPCWSTR address, IInternetProtocolSink *sink, IInternetBindInfo *info, DWORD flags,
                                 HANDLE_PTR reserved)
{
    Page *page = (Page *)iface;
    WCHAR path[2048], other[2048], kind[128];
    char head[2048];
    int status = 0;
    (void)info; (void)flags; (void)reserved;

    if (_wcsnicmp(address, SITE, ARRAYSIZE(SITE) - 1)) return INET_E_USE_DEFAULT_PROTOCOLHANDLER;
    address += ARRAYSIZE(SITE) - 1;
    if (!wcsncmp(address, L":80", 3)) address += 3;
    if (*address && !wcschr(L"/?#", *address)) return INET_E_USE_DEFAULT_PROTOCOLHANDLER; /* a longer name */
    lstrcpynW(path, address, ARRAYSIZE(path));
    for (int times = 0; times < 8; times++)
    {
        path[wcscspn(path, L"#")] = 0;
        free(page->page);
        page->at = 0;
        if (!(page->page = fetch(path, &page->size, head, ARRAYSIZE(head), &status)))
        {
            IInternetProtocolSink_ReportResult(sink, INET_E_RESOURCE_NOT_FOUND, 0, NULL);
            return INET_E_RESOURCE_NOT_FOUND;
        }
        if (status != 302 || !field(head, "\r\nLocation: ", path, ARRAYSIZE(path))) break;
        swprintf(other, ARRAYSIZE(other), SITE L"%ls", path);
        IInternetProtocolSink_ReportProgress(sink, BINDSTATUS_REDIRECTING, other);
    }
    if (field(head, "\r\nContent-Type: ", kind, ARRAYSIZE(kind)))
        IInternetProtocolSink_ReportProgress(sink, BINDSTATUS_VERIFIEDMIMETYPEAVAILABLE, kind);
    IInternetProtocolSink_ReportData(sink, BSCF_FIRSTDATANOTIFICATION | BSCF_LASTDATANOTIFICATION | BSCF_DATAFULLYAVAILABLE, page->size, page->size);
    IInternetProtocolSink_ReportResult(sink, S_OK, status, NULL);
    return S_OK;
}
static HRESULT WINAPI page_continue(IInternetProtocol *iface, PROTOCOLDATA *data) { (void)iface; (void)data; return S_OK; }
static HRESULT WINAPI page_abort(IInternetProtocol *iface, HRESULT reason, DWORD options) { (void)iface; (void)reason; (void)options; return S_OK; }
static HRESULT WINAPI page_terminate(IInternetProtocol *iface, DWORD options) { (void)iface; (void)options; return S_OK; }
static HRESULT WINAPI page_suspend(IInternetProtocol *iface) { (void)iface; return E_NOTIMPL; }
static HRESULT WINAPI page_read(IInternetProtocol *iface, void *to, ULONG room, ULONG *got)
{
    Page *page = (Page *)iface;
    *got = min(room, page->size - page->at);
    memcpy(to, page->page + page->at, *got);
    page->at += *got;
    return page->at < page->size ? S_OK : *got ? S_OK : S_FALSE;
}
static HRESULT WINAPI page_seek(IInternetProtocol *iface, LARGE_INTEGER move, DWORD from, ULARGE_INTEGER *at)
{
    (void)iface; (void)move; (void)from; (void)at;
    return E_FAIL;
}
static HRESULT WINAPI page_lock(IInternetProtocol *iface, DWORD options) { (void)iface; (void)options; return S_OK; }
static HRESULT WINAPI page_unlock(IInternetProtocol *iface) { (void)iface; return S_OK; }
static IInternetProtocolVtbl page_calls = {page_query, page_add, page_release, page_start, page_continue, page_abort, page_terminate, page_suspend,
                                                 page_suspend, page_read, page_seek, page_lock, page_unlock};

/* The helper object: all it does is to name the protocol to the browser that made it. */
typedef struct
{
    IObjectWithSite IObjectWithSite_iface;
    LONG references;
    IUnknown *site;
} Helper;

static IClassFactory pages;

static HRESULT WINAPI helper_query(IObjectWithSite *iface, REFIID id, void **out)
{
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IObjectWithSite))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    *out = iface;
    IObjectWithSite_AddRef(iface);
    return S_OK;
}
static ULONG WINAPI helper_add(IObjectWithSite *iface) { return InterlockedIncrement(&((Helper *)iface)->references); }
static ULONG WINAPI helper_release(IObjectWithSite *iface)
{
    Helper *helper = (Helper *)iface;
    ULONG left = InterlockedDecrement(&helper->references);
    if (!left)
    {
        if (helper->site) IUnknown_Release(helper->site);
        free(helper);
    }
    return left;
}
static HRESULT WINAPI helper_set(IObjectWithSite *iface, IUnknown *site)
{
    static LONG named;
    Helper *helper = (Helper *)iface;
    IInternetSession *session;
    /* The one that the browser uses; an import could load another copy. */
    HRESULT(WINAPI *get)(DWORD, IInternetSession **, DWORD) = (void *)GetProcAddress(GetModuleHandleW(L"urlmon.dll"), "CoInternetGetSession");
    if (site) IUnknown_AddRef(site);
    if (helper->site) IUnknown_Release(helper->site);
    helper->site = site;
    if (site && get && !InterlockedExchange(&named, 1) && SUCCEEDED(get(0, &session, 0)))
    {
        IInternetSession_RegisterNameSpace(session, &pages, &protocol_class, L"http", 0, NULL, 0);
        IInternetSession_Release(session);
    }
    return S_OK;
}
static HRESULT WINAPI helper_get(IObjectWithSite *iface, REFIID id, void **out)
{
    Helper *helper = (Helper *)iface;
    *out = NULL;
    return helper->site ? IUnknown_QueryInterface(helper->site, id, out) : E_FAIL;
}
static IObjectWithSiteVtbl helper_calls = {helper_query, helper_add, helper_release, helper_set, helper_get};

static IClassFactory helpers;
static HRESULT WINAPI maker_query(IClassFactory *iface, REFIID id, void **out)
{
    if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &IID_IClassFactory))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    *out = iface;
    return S_OK;
}
static ULONG WINAPI maker_count(IClassFactory *iface) { (void)iface; return 2; }
static HRESULT WINAPI maker_make(IClassFactory *iface, IUnknown *outer, REFIID id, void **out)
{
    HRESULT hr;
    *out = NULL;
    if (outer && !IsEqualIID(id, &IID_IUnknown)) return CLASS_E_NOAGGREGATION;
    if (iface == &pages)
    {
        /* The urlmon of Internet Explorer 6 wants a part of an object of its own. Refused, it takes one
         * alone, but then crashes when page_start leaves it the address. */
        Page *page = calloc(1, sizeof(*page));
        if (!page) return E_OUTOFMEMORY;
        page->inner.lpVtbl = &inner_calls;
        page->outer = outer ? outer : &page->inner;
        page->IInternetProtocol_iface.lpVtbl = &page_calls;
        page->references = 1;
        hr = IUnknown_QueryInterface(&page->inner, id, out);
        IUnknown_Release(&page->inner);
    }
    else
    {
        Helper *helper = calloc(1, sizeof(*helper));
        if (outer || !helper) { free(helper); return outer ? CLASS_E_NOAGGREGATION : E_OUTOFMEMORY; }
        helper->IObjectWithSite_iface.lpVtbl = &helper_calls;
        helper->references = 1;
        hr = IObjectWithSite_QueryInterface(&helper->IObjectWithSite_iface, id, out);
        IObjectWithSite_Release(&helper->IObjectWithSite_iface);
    }
    return hr;
}
static HRESULT WINAPI maker_lock(IClassFactory *iface, BOOL on) { (void)iface; (void)on; return S_OK; }
static IClassFactoryVtbl maker_calls = {maker_query, maker_count, maker_count, maker_make, maker_lock};
static IClassFactory pages = {&maker_calls}, helpers = {&maker_calls};

/* What update.c asks for a class that is not its own. */
int update_class(const GUID *type, const GUID *id, void **out)
{
    return IsEqualGUID(type, &helper_class) ? IClassFactory_QueryInterface(&helpers, id, out) : 1;
}

void update_loaded(HMODULE module)
{
    self = module;
    InitializeCriticalSection(&guard);
}
