/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* wupdmgr.exe, which Windows Update in XP's Start menu opens: the address
 * of the site in Internet Explorer, as Windows' own did. The site
 * is one of this computer (yesterdesk-shared/windows-update/WINDOWS-UPDATE.md).
 *   wupdmgr.exe --install    at each logon: names update.dll beside it to
 *                            Internet Explorer and, once, puts its item into
 *                            the menu */
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>

#define SITE L"http://windowsupdate.microsoft.com/"
/* The browser's helper object, the two classes of the pages' control, and the
 * one that tells them whether an administrator has turned Windows Update off. */
static const WCHAR helper[] = L"{7C2C1F0E-5A0B-4B6E-9D0B-521E6A0F33C4}";
static const WCHAR *const classes[] = {helper, L"{CEBC955E-58AF-11D2-A30A-00A0C903492B}", L"{93DBD055-B6A6-4E26-922C-B3B1D567ADA0}",
                                       L"{A3863C2E-86EB-11D1-A9DB-00C04FB16F9E}"};

static void put(const WCHAR *name, const WCHAR *key, const WCHAR *more, const WCHAR *value)
{
    WCHAR path[200];
    swprintf(path, ARRAYSIZE(path), L"%ls%ls", key, more);
    SHSetValueW(HKEY_LOCAL_MACHINE, path, name, REG_SZ, value, (wcslen(value) + 1) * sizeof(WCHAR));
}

static void menu_item(const WCHAR *target)
{
    WCHAR path[MAX_PATH];
    IShellLinkW *link;
    IPersistFile *file;
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_STARTMENU /* 2000 has its own of this name in the common one */, NULL, SHGFP_TYPE_CURRENT, path)) || !PathAppendW(path, L"Windows Update.lnk") ||
        FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link))) return;
    IShellLinkW_SetPath(link, target);
    IShellLinkW_SetIconLocation(link, L"%SystemRoot%\\system32\\shell32.dll", 46); /* Windows' own, of Windows Update */
    if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file)))
    {
        IPersistFile_Save(file, path, TRUE);
        IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
}

static int install(void)
{
    WCHAR own[MAX_PATH], module[MAX_PATH], key[120];
    DWORD one = 1;
    GetModuleFileNameW(NULL, own, ARRAYSIZE(own));
    lstrcpynW(module, own, ARRAYSIZE(module));
    PathRemoveFileSpecW(module);
    PathAppendW(module, L"update.dll");
    for (int i = 0; i < (int)ARRAYSIZE(classes); i++)
    {
        swprintf(key, ARRAYSIZE(key), L"Software\\Classes\\CLSID\\%ls", classes[i]);
        put(NULL, key, L"", L"Windows Update");
        put(NULL, key, L"\\InprocServer32", module);
        put(L"ThreadingModel", key, L"\\InprocServer32", L"Apartment");
    }
    swprintf(key, ARRAYSIZE(key), L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Browser Helper Objects\\%ls", helper);
    put(NULL, key, L"", L"Windows Update");
    SHSetValueW(HKEY_LOCAL_MACHINE, key, L"NoExplorer", REG_DWORD, &one, sizeof(one)); /* in Internet Explorer alone */
    /* Its pages open a window while they look for updates, which XP's pop-up blocker would stop. */
    SHSetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Internet Explorer\\New Windows\\Allow", L"windowsupdate.microsoft.com", REG_BINARY, "\0", 2);
    swprintf(key, ARRAYSIZE(key), L"Software\\Classes\\CLSID\\%ls", helper);
    if (SHGetValueW(HKEY_LOCAL_MACHINE, key, L"MenuItem", NULL, NULL, NULL)) /* who takes it out of the menu keeps it out */
    {
        menu_item(own);
        SHSetValueW(HKEY_LOCAL_MACHINE, key, L"MenuItem", REG_DWORD, &one, sizeof(one));
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *arguments, int show)
{
    WCHAR browser[MAX_PATH];
    (void)instance; (void)previous;
    CoInitialize(NULL);
    if (!wcscmp(arguments, L"--install")) return install();
    /* The folder that its parts are registered in, also where there is one more for 32-bit programs. */
    if (!GetEnvironmentVariableW(L"ProgramW6432", browser, ARRAYSIZE(browser)) && !GetEnvironmentVariableW(L"ProgramFiles", browser, ARRAYSIZE(browser))) return 1;
    PathAppendW(browser, L"Internet Explorer\\iexplore.exe");
    return (INT_PTR)ShellExecuteW(NULL, NULL, browser, SITE, NULL, show) <= 32;
}
