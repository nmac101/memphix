/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YDESKL.DLL, which the login screen's own copy of Windows has in place of
   MSPWL32.DLL, the password lists of Windows (yesterdesk-shared/login/LOGIN-SCREEN.md): the windows
   that ask for a password stay those of Windows 98, and Linux says whether it is
   right. Exports by the numbers that MSLOCUSR.DLL and MPRSERV.DLL use. */
#include "guest_win32.h"
#include "../../src/host_devices_abi.h"
#define API(dll,ret,name,args) __declspec(dllimport) ret __stdcall name args
API(USER32,H,GetActiveWindow,(void));
API(USER32,H,SetWindowsHookExA,(I,void*,H,U));
API(USER32,I,CallNextHookEx,(H,I,U,I));
API(KERNEL32,U,GetCurrentThreadId,(void));
enum {WRONG_PASSWORD=0x1c26,NOT_FOUND=2};
static U answered,changed; /* changed: typed is newer than the last answer */
static char typed[260];

void *memset(void *to,I value,U bytes){unsigned char *p=to;while(bytes--)*p++=(unsigned char)value;return to;}
static void copy(char *to,S from,U capacity){U i=0;for(;from[i]&&i+1<capacity;++i)to[i]=from[i];to[i]=0;}
/* The password as it is typed: Windows gives it on in the letters of MS-DOS, which
   lack some, and in capitals. 0x111 with 0x300 is EN_CHANGE of WM_COMMAND, 0x20 the
   style of a field for a password. */
static I __stdcall watch(I code,U sent,I at)
{
    const struct {I l;U w,message;H window;} *m=(const void*)at;
    if(code>=0&&m->message==0x111&&m->w>>16==0x300&&GetWindowLongA((H)m->l,-16)&0x20)
    {GetWindowTextA((H)m->l,typed,sizeof typed);changed=1;}
    return CallNextHookEx(0,code,sent,at);
}
I __stdcall DllMain(H instance,U reason,void *reserved)
{
    if(reason==1||reason==2)SetWindowsHookExA(4,watch,0,GetCurrentThreadId()); /* of every thread, WH_CALLWNDPROC */
    return 1;
}

I __stdcall OpenPasswordCache(U *handle,S user,S password,I writable)
{
    static AH_Desktop record;U done=0;
    H bridge,window=GetActiveWindow();
    *handle=0;
    /* An empty one is tried to see whether a user has a password at all. */
    if(!*password)return WRONG_PASSWORD;
    /* After a wrong one the same comes again in capitals, at once. */
    if(!changed&&answered&&GetTickCount()-answered<200)return WRONG_PASSWORD;
    memset(&record,0,sizeof record);
    record.version=AH_VERSION;record.op=AH_DESK_LOGON;
    copy((char*)record.pixels,user,sizeof record.pixels);
    copy(record.text,*typed?typed:password,sizeof record.text);
    changed=0; /* typed stays: perhaps only the name was wrong */
    bridge=CreateFileA("\\\\.\\NEO98HOST",0,0,0,3,0,0);
    if(!DeviceIoControl(bridge,AH_IOCTL_DESKTOP,&record,sizeof record,&record,sizeof record,&done,0))record.text[0]=0;
    CloseHandle(bridge);
    /* The host of an accepted one has ended by now. */
    if(record.text[0])MessageBoxA(window,record.text,"Microsoft Windows",0x30);
    answered=GetTickCount();
    if(!answered)answered=1;
    return WRONG_PASSWORD;
}
I __stdcall ClosePasswordCache(U handle,I keep){return 0;}
I __stdcall CreatePasswordCache(U *handle,S user,S password){*handle=0;return WRONG_PASSWORD;}
I __stdcall DeletePasswordCache(S user){return 0;}
I __stdcall CheckCacheVersion(U a,U b){return 0;}
I __stdcall LoadCacheImage(U a){return NOT_FOUND;}
I __stdcall MakeCacheDirty(U a){return 0;}
I __stdcall FindCacheResource(U a,U b,U c,U d,U e,U f){return NOT_FOUND;}
I __stdcall DeleteCacheResource(U a,U b,U c,U d){return NOT_FOUND;}
I __stdcall AddCacheResource(U a,U b,U c,U d,U e,U f,U g){return 0;}
I __stdcall EnumCacheResources(U a,U b,U c,U d,U e,U f){return 0;}
I __stdcall UpdateCacheMRU(U a,U b){return 0;}
I __stdcall SetCachePassword(U a,U b){return 0;}
I __stdcall GetCacheFileName(S user,char *file,U size){return NOT_FOUND;}
