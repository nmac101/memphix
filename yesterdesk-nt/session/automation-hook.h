/* SPDX-License-Identifier: LGPL-2.1-or-later */
/* What automation.exe asks automation.dll in the program that has a window. */
#include <windows.h>
#define AUTOMATION L"YesterDeskAutomation" /* the message and the memory */
struct automation
{
    WCHAR what[16];   /* rows, row, select, menu, item, pick, drawn */
    int a, b;
    WCHAR text[1024];
    BOOL done;
    unsigned length;
    WCHAR out[120000];
};
__declspec(dllexport) LRESULT CALLBACK automation_hook(int code, WPARAM wp, LPARAM lp);
