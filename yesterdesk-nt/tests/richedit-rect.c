/* richedit-rect OUT: where a rich edit control puts its text and caret after EM_SETRECT, with and without a
 * selection bar (patch riched20-set-rect-and-caret). Compare the lines of RichEdit20W with Windows. */
#include <windows.h>
#include <richedit.h>
#include <stdio.h>
static FILE *o;
static void show(HWND h,const char*n){ RECT r; POINT c={-1,-1}; POINTL p={-1,-1}; SendMessageW(h,EM_GETRECT,0,(LPARAM)&r); GetCaretPos(&c); SendMessageW(h,EM_POSFROMCHAR,(WPARAM)&p,0);
 fprintf(o,"  %-22s rect %ld,%ld,%ld,%ld pos %ld,%ld caret %ld,%ld\n",n,r.left,r.top,r.right,r.bottom,p.x,p.y,c.x,c.y); fflush(o); }
static void pump(void){ MSG m; DWORD t=GetTickCount(); while(GetTickCount()-t<150){ while(PeekMessageW(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);} Sleep(5);} }
int main(int c,char**v){ static const WCHAR *dll[]={L"riched20.dll",L"msftedit.dll"},*cls[]={L"RichEdit20W",L"RICHEDIT50W"}; int d,s; if(c<2) return 1; o=fopen(v[1],"w");
 for(d=0;d<2;d++){ if(!LoadLibraryW(dll[d])) {fprintf(o,"no dll %d\n",d); continue;}
 for(s=0;s<6;s++){ DWORD st=WS_OVERLAPPEDWINDOW|WS_VISIBLE|ES_MULTILINE|((s&1)?ES_SELECTIONBAR:0), ex=(s&2)?WS_EX_CLIENTEDGE:0; RECT r={50,20,300,200},q; HWND h;
  h=CreateWindowExW(ex,cls[d],L"",st,40,40,500,400,0,0,0,0); SetForegroundWindow(h); SetFocus(h); pump();
  fprintf(o,"%ls selbar %d edge %d late %d\n",cls[d],s&1,!!(s&2),s>>2); show(h,"start");
  SendMessageW(h,EM_SETRECT,0,(LPARAM)&r); show(h,"setrect"); pump(); show(h,"setrect pumped");
  SendMessageW(h,EM_GETRECT,0,(LPARAM)&q); SendMessageW(h,EM_SETRECT,0,(LPARAM)&q); show(h,"get+set");
  SendMessageW(h,EM_SETRECT,0,(LPARAM)&r);
  if(s>>2){ SendMessageW(h,EM_SETOPTIONS,ECOOP_XOR,ECO_SELECTIONBAR); show(h,"selbar toggled"); SendMessageW(h,EM_SETRECT,0,(LPARAM)&r); show(h,"setrect again"); }
  SendMessageW(h,EM_SETTARGETDEVICE,(WPARAM)GetDC(h),8640); show(h,"target device");
  SendMessageW(h,EM_REPLACESEL,0,(LPARAM)L"Hello"); pump(); show(h,"typed"); 
  SetWindowPos(h,0,0,0,600,450,SWP_NOMOVE|SWP_NOZORDER); pump(); show(h,"resized");
  SendMessageW(h,EM_SETRECT,0,0); pump(); show(h,"setrect 0"); DestroyWindow(h); pump(); } } fclose(o); return 0; }
