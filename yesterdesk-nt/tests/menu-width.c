/* menu-width OUT: the size of popup menus with and without bitmaps, shortcuts, submenus and default items
 * (patch win32u-popup-menu-place-and-width). Link with -lgdi32. */
#include <windows.h>
#include <stdio.h>
static FILE*o; static int cur;
static HBITMAP bm(int w){ BITMAPINFO b={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=w,.biHeight=w,.biPlanes=1,.biBitCount=32}}; void*p; HBITMAP h=CreateDIBSection(0,&b,0,&p,0,0); memset(p,0xff,w*w*4); return h; }
static void CALLBACK T(HWND h,UINT m,UINT_PTR i,DWORD t){ HWND p=FindWindowW(L"#32768",0); RECT r; (void)h;(void)m;(void)i;(void)t; if(p&&IsWindowVisible(p)){ GetWindowRect(p,&r); fprintf(o,"%d: %ld x %ld\n",cur,r.right-r.left,r.bottom-r.top); EndMenu(); } }
static void add(HMENU m,const WCHAR*t,HBITMAP b,UINT st){ MENUITEMINFOW i={.cbSize=sizeof i}; i.fMask=MIIM_STRING|MIIM_ID|MIIM_STATE|(b?MIIM_BITMAP:0); i.wID=GetMenuItemCount(m)+1; i.dwTypeData=(WCHAR*)t; i.hbmpItem=b; i.fState=st; InsertMenuItemW(m,-1,TRUE,&i); }
int main(int c,char**v)
{
    HWND w=CreateWindowW(L"STATIC",L"x",WS_POPUP|WS_VISIBLE,0,0,10,10,0,0,0,0); HBITMAP b=bm(16); if (c < 2) return 1; o=fopen(v[1],"w"); SetForegroundWindow(w);
    for(cur=0;cur<56;cur++)
    {
        HMENU m=CreatePopupMenu(),s=CreatePopupMenu(); MSG g; AppendMenuW(s,0,99,L"x");
        switch(cur){
        case 0: add(m,L"Paste &shortcut",0,0); break;
        case 1: add(m,L"S&creen resolution",0,0); break;
        case 2: add(m,L"S&creen resolution",b,0); break;
        case 3: add(m,L"Paste &shortcut",0,0); add(m,L"S&creen resolution",b,0); break;
        case 4: add(m,L"Paste &shortcut",0,0); add(m,L"S&creen resolution",0,0); break;
        case 5: AppendMenuW(m,MF_POPUP,(UINT_PTR)s,L"Vie&w"); add(m,L"Paste &shortcut",0,0); add(m,L"S&creen resolution",b,0); break;
        case 6: AppendMenuW(m,MF_POPUP,(UINT_PTR)s,L"Vie&w"); break;
        case 7: AppendMenuW(m,MF_POPUP,(UINT_PTR)s,L"S&creen resolution"); add(m,L"x",0,0); break;
        case 8: add(m,L"x\tCtrl+Z",0,0); add(m,L"S&creen resolution",0,0); break;
        case 9: add(m,L"x",b,0); add(m,L"S&creen resolution",0,0); break;
        case 10: add(m,L"Empty Recycle &Bin",b,MFS_GRAYED); add(m,L"&Open",0,MFS_DEFAULT); break;
        case 11: AppendMenuW(m,MF_POPUP,(UINT_PTR)s,L"Vie&w"); add(m,L"Paste &shortcut",0,0); add(m,L"S&creen resolution",b,0); { MENUINFO q={.cbSize=sizeof q}; q.fMask=MIM_STYLE; q.dwStyle=MNS_CHECKORBMP; SetMenuInfo(m,&q); } break;
        case 12: add(m,L"Empty Recycle &Bin",b,0); break;
        case 13: add(m,L"Empty Recycle &Bin",b,MFS_GRAYED); break;
        case 14: add(m,L"Empty Recycle &Bin",b,0); add(m,L"&Open",0,MFS_DEFAULT); break;
        case 15: add(m,L"Empty Recycle &Bin",b,0); add(m,L"&Open",0,0); break;
        case 16: add(m,L"Empty Recycle &Bin",0,0); break;
        case 17: add(m,L"S&creen resolution",b,MFS_GRAYED); break;
        case 18: add(m,L"S&creen resolution",b,0); add(m,L"&Open",0,MFS_DEFAULT); break;
        case 19: add(m,L"iii",b,0); break;
        case 20: add(m,L"iii",0,0); break;
        case 21: add(m,L"Screen resolution Screen resolution",b,0); break;
        case 22: add(m,L"Screen resolution Screen resolution",0,0); break;
        case 23: add(m,L"Screen resolution",b,0); break;
        case 24: add(m,L"Screen resolution",bm(24),0); break;
        case 25: add(m,L"Screen resolution",bm(8),0); break;
        case 26: add(m,L"iii\tCtrl+Z",b,0); break;
        case 27: add(m,L"iii\tCtrl+Z",0,0); break;
        case 28: add(m,L"S&creen resolution",b,MFS_DEFAULT); break;
        case 29: add(m,L"S&creen resolution",0,MFS_DEFAULT); break;
        case 30: add(m,L"Screen resolution",b,MFS_CHECKED); break;
        case 31: add(m,L"iii",b,0); add(m,L"Empty Recycle &Bin",0,0); break;
        case 32: add(m,L"iii\tCtrl+Z",0,0); add(m,L"Empty Recycle &Bin",b,0); break;
        case 33: add(m,L"Screen resolution",b,0); add(m,L"Empty Recycle &Bin",0,0); break;
        case 34: add(m,L"Empty Recycle &Bin",0,0); add(m,L"iii",b,0); break;
        case 35: add(m,L"Screen resolution",b,0); add(m,L"iii",0,0); add(m,L"x",b,0); break;
        case 36: add(m,L"Empty Recycle &Bin",0,0); add(m,L"Screen resolution",b,0); break;
        case 37: add(m,L"Screen resolution",b,0); AppendMenuW(m,MF_POPUP,(UINT_PTR)s,L"Vie&w"); break;
        case 38: add(m,L"Screen resolution",b,0); AppendMenuW(m,MF_SEPARATOR,0,0); break;
        case 39: add(m,L"iii\tCtrl+Z",0,0); add(m,L"iii",b,0); break;
        case 40: add(m,L"aaaaaaaaaa",0,MFS_DEFAULT); break;
        case 41: add(m,L"cccccccccc",0,MFS_DEFAULT); break;
        case 42: add(m,L"eeeeeeeeee",0,MFS_DEFAULT); break;
        case 43: add(m,L"iiiiiiiiii",0,MFS_DEFAULT); break;
        case 44: add(m,L"nnnnnnnnnn",0,MFS_DEFAULT); break;
        case 45: add(m,L"oooooooooo",0,MFS_DEFAULT); break;
        case 46: add(m,L"pppppppppp",0,MFS_DEFAULT); break;
        case 47: add(m,L"rrrrrrrrrr",0,MFS_DEFAULT); break;
        case 48: add(m,L"ssssssssss",0,MFS_DEFAULT); break;
        case 49: add(m,L"tttttttttt",0,MFS_DEFAULT); break;
        case 50: add(m,L"uuuuuuuuuu",0,MFS_DEFAULT); break;
        case 51: add(m,L"llllllllll",0,MFS_DEFAULT); break;
        case 52: add(m,L"SSSSSSSSSS",0,MFS_DEFAULT); break;
        case 53: add(m,L"OOOOOOOOOO",0,MFS_DEFAULT); break;
        case 54: add(m,L"EEEEEEEEEE",0,MFS_DEFAULT); break;
        case 55: add(m,L"          ",0,MFS_DEFAULT); break;
        }
        SetTimer(w,1,150,T); TrackPopupMenu(m,0,200,100,0,w,0); KillTimer(w,1); while(PeekMessageW(&g,0,0,0,PM_REMOVE)) DispatchMessageW(&g);
    }
    fclose(o); return 0;
}
