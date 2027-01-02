/* menu-place OUT: where a popup menu of five items opens, for 14 points and 6 sets of flags on an 800x600 screen
 * (patch win32u-popup-menu-place-and-width). */
#include <windows.h>
#include <stdio.h>
static RECT r; static int ok;
static void CALLBACK T(HWND h,UINT m,UINT_PTR i,DWORD t){ HWND p=FindWindowW(L"#32768",0); (void)h;(void)m;(void)i;(void)t; if(p&&IsWindowVisible(p)){ GetWindowRect(p,&r); ok=1; EndMenu(); } }
int main(int c,char**v)
{
    HWND w=CreateWindowW(L"STATIC",L"x",WS_POPUP|WS_VISIBLE,0,0,10,10,0,0,0,0); FILE*o=fopen(v[1],"w"); int i,j,f; RECT wa; if (c < 2) return 1; SetForegroundWindow(w);
    static const int P[][2]={{300,200},{300,540},{300,559},{300,560},{300,582},{300,599},{750,200},{799,200},{750,540},{750,582},{20,582},{-5,-5},{300,60},{790,599}}; static const UINT F[]={0,TPM_WORKAREA,TPM_RIGHTALIGN,TPM_BOTTOMALIGN,TPM_RIGHTALIGN|TPM_BOTTOMALIGN,TPM_CENTERALIGN|TPM_VCENTERALIGN};
    HMENU m=CreatePopupMenu(); for(i=0;i<5;i++) AppendMenuW(m,0,i+1,L"Item of the menu"); SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0); fprintf(o,"work %ld %ld\n",wa.right,wa.bottom);
    for(f=0;f<6;f++) for(j=0;j<14;j++){ MSG g; ok=0; SetTimer(w,1,40,T); TrackPopupMenu(m,F[f],P[j][0],P[j][1],0,w,0); KillTimer(w,1); while(PeekMessageW(&g,0,0,0,PM_REMOVE)) DispatchMessageW(&g); fprintf(o,"%05x %d,%d: %ld,%ld %ldx%ld\n",F[f],P[j][0],P[j][1],r.left,r.top,r.right-r.left,r.bottom-r.top); }
    fclose(o); return 0;
}
