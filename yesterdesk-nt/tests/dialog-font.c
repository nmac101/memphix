/* dialog-font OUT: which font a dialog gets, for old and extended templates, DS_SETFONT and DS_SHELLFONT, and four faces
 * (patch user32-shell-font-dialogs). Link with -lgdi32. Windows gives "MS Shell Dlg 2" only to the extended template with
 * DS_SHELLFONT and "MS Shell Dlg", in any letter case. */
#include <windows.h>
#include <stdio.h>
static INT_PTR CALLBACK p(HWND h,UINT m,WPARAM w,LPARAM l){ (void)h; (void)m; (void)w; (void)l; return 0; }
int main(int c,char**v)
{
    if (c < 2) return 1;
    static const WCHAR *face[]={L"MS Shell Dlg",L"MS Shell Dlg 2",L"Arial",L"ms shell dlg"}; static const DWORD st[]={0x40,0x48}; int e,s,f; FILE*o=fopen(v[1],"w");
    for(e=0;e<2;e++) for(s=0;s<2;s++) for(f=0;f<4;f++)
    {
        static DWORD buf[64]; WORD*w=(WORD*)buf; LOGFONTW lf={0}; RECT r={0,0,400,800}; HWND h; memset(buf,0,sizeof buf);
        if(e){ w[0]=1;w[1]=0xffff; *(DWORD*)(w+6)=WS_POPUP|st[s]; w[9]=0;w[10]=0;w[11]=100;w[12]=100; w+=16; *w++=8;*w++=400;*w++=0x100; }
        else { *(DWORD*)w=WS_POPUP|st[s]; w[5]=0;w[6]=0;w[7]=100;w[8]=100; w+=12; *w++=8; }
        wcscpy((WCHAR*)w,face[f]);
        h=CreateDialogIndirectW(GetModuleHandleW(0),(DLGTEMPLATE*)buf,0,p); if(h){ GetObjectW((HFONT)SendMessageW(h,WM_GETFONT,0,0),sizeof lf,&lf); MapDialogRect(h,&r); }
        fprintf(o,"ex=%d style=%lx %ls -> %ls h=%ld q=%d cs=%d units %ldx%ld\n",e,st[s],face[f],h?lf.lfFaceName:L"(none)",lf.lfHeight,lf.lfQuality,lf.lfCharSet,r.right,r.bottom);
    }
    fclose(o); return 0;
}
