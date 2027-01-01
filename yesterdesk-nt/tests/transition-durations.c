/* The fades of a visual style: GetThemeTransitionDuration for the parts that have them.
 *   transition-durations [STYLE.msstyles]   (default: the style in use) */
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdio.h>

static const struct { const WCHAR *class; int part, states; } parts[] =
{
    { L"Button", 1, 6 }, { L"Button", 2, 8 }, { L"Button", 3, 20 }, { L"Button", 6, 6 }, { L"Button", 7, 5 },
    { L"ComboBox", 1, 4 }, { L"ComboBox", 4, 4 }, { L"ComboBox", 5, 4 }, { L"ComboBox", 6, 4 }, { L"ComboBox", 7, 4 },
    { L"Edit", 6, 4 }, { L"Edit", 9, 4 }, { L"ScrollBar", 1, 20 }, { L"ScrollBar", 2, 5 }, { L"Header", 1, 12 },
    { L"Toolbar", 1, 8 }, { L"TrackBar", 3, 5 }, { L"Tab", 1, 5 }, { L"Spin", 1, 4 }, { L"Link", 1, 2 }, { L"TaskDialog", 13, 6 }, { L"Explorer::ListView", 1, 6 },
};

int wmain(int argc, WCHAR **argv)
{
    HWND w = CreateWindowW( L"static", 0, WS_POPUP, 0, 0, 1, 1, 0, 0, 0, 0 );
    int i, from, to, failed = 0;
    INTLIST list;

    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
    {
        HTHEME theme = OpenThemeData( w, parts[i].class );
        HRESULT hr = GetThemeIntList( theme, parts[i].part, 0, TMT_TRANSITIONDURATIONS, &list );
        int n = parts[i].states < 6 ? parts[i].states : 6;

        printf( "%ls %d: ", parts[i].class, parts[i].part );
        if (hr) { printf( "%08lx\n", hr ); continue; }
        printf( "%d numbers, %d states", list.iValueCount, list.iValues[0] );
        if (list.iValueCount != 1 + list.iValues[0] * list.iValues[0]) { failed++; printf( " FAIL: not all" ); }
        for (from = 1; from <= n; from++)
        {
            printf( " |" );
            for (to = 1; to <= n; to++)
            {
                DWORD ms = -1;
                hr = GetThemeTransitionDuration( theme, parts[i].part, from, to, TMT_TRANSITIONDURATIONS, &ms );
                printf( hr ? " %ld!" : " %ld", ms );
            }
        }
        printf( "\n" );
        CloseThemeData( theme );
    }
    printf( "%d failed\n", failed );
    return failed != 0;
}
