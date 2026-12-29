/* SPDX-License-Identifier: GPL-2.0-or-later */
/* MEMPHIX.EXE, the Windows half of the desktop session (docs/DESKTOP-SESSION.md).
   For every window of a Linux program it keeps a window off the screen, so
   Explorer gives it a taskbar button; it shows the tray icons and menus of
   Linux programs, and "MEMPHIX.EXE name.desktop" starts one. */
#include "guest_win32.h"
#include "../../src/host_devices_abi.h"
enum { WAKE=0x401, TRAY_EVENT=0x402, PARKED=-20000 };
typedef struct { U id; H hwnd,icon; } PROXY;
typedef struct { U used; TRAY data; } ICON;
static H instance,agent,bridge;
static PROXY proxies[256];
static ICON icons[64];
/* The menu being received: the ids of its items by command, and its submenus. */
static U commands[256],command_count,tracking,applying,taskbar_created;
static struct { U id; H menu; } menus[64];
static U menu_count;
static AH_Desktop out,in;

void *memset(void *to,I value,U bytes){unsigned char *p=to;while(bytes--)*p++=(unsigned char)value;return to;}
static void copy(char *to,S from,U capacity){U i=0;for(;from[i]&&i+1<capacity;++i)to[i]=from[i];to[i]=0;}
static I same(S a,S b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static I exchange(AH_Desktop *record)
{
    U done=0;record->version=AH_VERSION;
    return DeviceIoControl(bridge,AH_IOCTL_DESKTOP,record,sizeof *record,record,sizeof *record,&done,0);
}
static I tell(U op,U id,U flags)
{
    memset(&out,0,sizeof out);out.op=op;out.id=id;out.flags=flags;
    if(op==AH_DESK_TRAY_CLICK){I at[2];GetCursorPos(at);out.x=at[0];out.y=at[1];}
    return exchange(&out);
}
static PROXY *proxy_of(H hwnd){for(U i=0;i<256;++i)if(proxies[i].id&&proxies[i].hwnd==hwnd)return &proxies[i];return 0;}
static PROXY *proxy_for(U id){for(U i=0;i<256;++i)if(proxies[i].id==id)return &proxies[i];return 0;}
static I __stdcall proxy_proc(H hwnd,U msg,U wp,I lp)
{
    PROXY *p=applying?0:proxy_of(hwnd);
    if(p&&msg==6&&(wp&65535)&&!(wp>>16))tell(AH_DESK_ACTIVATE,p->id,0);          /* WM_ACTIVATE */
    if(p&&msg==5)tell(wp==1?AH_DESK_MINIMIZE:AH_DESK_RESTORE,p->id,0);           /* WM_SIZE */
    if(msg==0x112&&(wp&0xfff0)==0xf030){if(p)tell(AH_DESK_MAXIMIZE,p->id,0);return 0;} /* SC_MAXIMIZE */
    if(msg==0x10){if(p)tell(AH_DESK_CLOSE,p->id,0);return 0;}                    /* the program decides */
    if(msg==0x46){I *place=(I*)lp;place[2]=place[3]=PARKED;}                     /* Cascade and Tile move it too */
    return DefWindowProcA(hwnd,msg,wp,lp);
}
static void show_window(void)
{
    PROXY *p=proxy_for(in.id);const U minimized=in.flags&AH_DESK_MINIMIZED;const I fresh=!p;
    applying=1;
    if(fresh)
    {
        p=proxy_for(0);if(!p){applying=0;return;}
        H hwnd=CreateWindowExA(0x40000,"MemphixProxy",in.text,0x00cb0000,PARKED,PARKED,160,60,0,0,instance,0);
        if(!hwnd){applying=0;return;}
        p->id=in.id;p->hwnd=hwnd;p->icon=0;
        H menu=GetSystemMenu(hwnd,0);DeleteMenu(menu,0xf010,0);DeleteMenu(menu,0xf000,0); /* SC_MOVE, SC_SIZE */
    }
    else
    {
        char title[260];GetWindowTextA(p->hwnd,title,sizeof title);
        if(!same(title,in.text))SetWindowTextA(p->hwnd,in.text);
    }
    if(in.flags&AH_DESK_ICON)
    {
        H old=p->icon;p->icon=CreateIcon(instance,16,16,1,32,in.mask,(const unsigned char*)in.pixels);
        SendMessageA(p->hwnd,0x80,0,(I)p->icon);SendMessageA(p->hwnd,0x80,1,(I)p->icon);
        if(old)DestroyIcon(old);
    }
    if(fresh)ShowWindow(p->hwnd,minimized?7:8);
    else if(!IsIconic(p->hwnd)!=!minimized)ShowWindow(p->hwnd,minimized?7:4);
    applying=0;
    if(fresh){H hwnd=p->hwnd;memset(&out,0,sizeof out);out.op=AH_DESK_PROXY;out.id=p->id;out.hwnd=(U)hwnd;exchange(&out);}
}
static void drop_window(U id)
{
    PROXY *p=proxy_for(id);if(!p)return;
    H hwnd=p->hwnd,icon=p->icon;memset(p,0,sizeof *p);
    DestroyWindow(hwnd);if(icon)DestroyIcon(icon);
}
static ICON *icon_for(U id){for(U i=0;i<64;++i)if(icons[i].used&&icons[i].data.id==id)return &icons[i];return 0;}
static void show_icon(void)
{
    ICON *t=icon_for(in.id);const U fresh=!t;
    if(fresh)
    {
        for(U i=0;i<64&&!t;++i)if(!icons[i].used)t=&icons[i];
        if(!t)return;
        memset(t,0,sizeof *t);t->used=1;t->data.size=sizeof t->data;t->data.hwnd=agent;t->data.id=in.id;
        t->data.flags=1|2|4;t->data.message=TRAY_EVENT;
    }
    H old=t->data.icon;t->data.icon=CreateIcon(instance,16,16,1,32,in.mask,(const unsigned char*)in.pixels);
    copy(t->data.tip,in.text,sizeof t->data.tip);
    Shell_NotifyIconA(fresh?0:1,&t->data);if(old)DestroyIcon(old);
}
static void drop_icon(U id)
{
    ICON *t=icon_for(id);if(!t)return;
    Shell_NotifyIconA(2,&t->data);if(t->data.icon)DestroyIcon(t->data.icon);t->used=0;
}
static H menu_for(U id){for(U i=0;i<menu_count;++i)if(menus[i].id==id)return menus[i].menu;return 0;}
static void add_item(void)
{
    if(tracking)return;
    if(!menu_count){menus[0].id=0;menus[0].menu=CreatePopupMenu();menu_count=1;command_count=0;}
    H parent=menu_for(in.parent);if(!parent||command_count>=255)return;
    U flags=(in.flags&AH_DESK_SEPARATOR?0x800:0)|(in.flags&AH_DESK_DISABLED?1:0)|(in.flags&AH_DESK_CHECKED?8:0);
    if(in.flags&AH_DESK_SUBMENU)
    {
        if(menu_count>=64)return;
        H sub=CreatePopupMenu();menus[menu_count].id=in.id;menus[menu_count++].menu=sub;
        AppendMenuA(parent,flags|0x10,(U)sub,in.text);
    }
    else{commands[command_count++]=in.id;AppendMenuA(parent,flags,command_count,in.text);}
}
static void show_menu(U id,I x,I y)
{
    if(tracking||!menu_count)return;
    H root=menus[0].menu;tracking=1;
    /* The foreground first, so a click elsewhere closes the menu. */
    SetForegroundWindow(agent);
    const U picked=(U)TrackPopupMenu(root,0x100|0x20|2,x,y,0,agent,0);
    PostMessageA(agent,0,0,0);DestroyMenu(root);menu_count=0;tracking=0;
    if(picked&&picked<=command_count)
    {memset(&out,0,sizeof out);out.op=AH_DESK_MENU_PICK;out.id=commands[picked-1];out.parent=id;exchange(&out);}
}
static void receive(void)
{
    while(1)
    {
        memset(&in,0,sizeof in);in.op=AH_DESK_NEXT;
        if(!exchange(&in)||!in.op)return;
        if(in.op==AH_DESK_WINDOW)show_window();
        else if(in.op==AH_DESK_WINDOW_GONE)drop_window(in.id);
        else if(in.op==AH_DESK_TRAY)show_icon();
        else if(in.op==AH_DESK_TRAY_GONE)drop_icon(in.id);
        else if(in.op==AH_DESK_MENU_ITEM)add_item();
        else if(in.op==AH_DESK_MENU_SHOW)show_menu(in.id,in.x,in.y);
    }
}
static I __stdcall agent_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg==WAKE){receive();return 0;}
    if(msg==TRAY_EVENT)
    {
        const U button=lp==0x202?1:lp==0x205?2:lp==0x208?3:0; /* left, right, middle, released */
        if(button)tell(AH_DESK_TRAY_CLICK,wp,button);
        return 0;
    }
    if(msg==taskbar_created&&msg)
    {for(U i=0;i<64;++i)if(icons[i].used)Shell_NotifyIconA(0,&icons[i].data);return 0;}
    if(msg==0x11) /* WM_QUERYENDSESSION: Linux programs get no question of their own */
        for(U i=0;i<256;++i)if(proxies[i].id)
            return MessageBoxA(hwnd,"Linux programs are still open. If you shut down or log off now, you lose any unsaved work in them.\n\nDo you want to continue?",
                               "Memphix",0x4|0x30|0x100|0x10000)==6;
    return DefWindowProcA(hwnd,msg,wp,lp);
}
/* What follows the program's name on the command line. */
static S argument(void)
{
    S p=GetCommandLineA();
    if(*p=='"'){++p;while(*p&&*p!='"')++p;if(*p)++p;}else while(*p&&*p!=' ')++p;
    while(*p==' ')++p;
    return p;
}
void mainCRTStartup(void)
{
    instance=GetModuleHandleA(0);bridge=CreateFileA("\\\\.\\NEO98HOST",0,0,0,3,0,0);
    S name=argument();
    if(*name)
    {
        memset(&out,0,sizeof out);out.op=AH_DESK_RUN;copy(out.text,name,sizeof out.text);
        if(bridge==(H)~0u||!exchange(&out))MessageBoxA(0,"The Linux program could not be started.",name,0x10);
        ExitProcess(0);
    }
    CreateMutexA(0,0,"MemphixDesktop");
    if(GetLastError()==183||bridge==(H)~0u)ExitProcess(0);
    taskbar_created=RegisterWindowMessageA("TaskbarCreated");
    CLASS c={0,agent_proc,0,0,instance,0,LoadCursorA(0,(S)32512),(H)16,0,"MemphixDesktop"};RegisterClassA(&c);
    c.proc=proxy_proc;c.name="MemphixProxy";RegisterClassA(&c);
    agent=CreateWindowExA(0x80,"MemphixDesktop","Memphix",0x80000000u,0,0,0,0,0,0,instance,0);
    void *folder=0;memset(&out,0,sizeof out);out.op=AH_DESK_READY;out.hwnd=(U)agent;
    if(!SHGetSpecialFolderLocation(0,2,&folder))SHGetPathFromIDListA(folder,out.text); /* CSIDL_PROGRAMS */
    if(!exchange(&out))ExitProcess(0);
    receive();
    MSG m;while(GetMessageA(&m,0,0,0)>0){TranslateMessage(&m);DispatchMessageA(&m);}
    for(U i=0;i<64;++i)if(icons[i].used)Shell_NotifyIconA(2,&icons[i].data);
    ExitProcess(0);
}
