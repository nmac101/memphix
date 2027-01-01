/* SPDX-License-Identifier: GPL-2.0-or-later */
/* LINUX.EXE, the Windows half of the desktop session (docs/DESKTOP-SESSION.md).
   Every window of a Linux program has a window here, its proxy, with the frame,
   the taskbar button and the behaviour Windows gives a window; the host lays
   the Linux window over its client area. It shows the tray icons and menus of
   Linux programs too, and "LINUX.EXE name" starts one. A copy under
   another name (C:\\WINDOWS\\MEMPHIX) opens a file in the program of that name. */
#include "guest_win32.h"
#include "../../src/host_devices_abi.h"
enum { WAKE=0x401, TRAY_EVENT=0x402, DRAG=0x403 };
typedef struct { U id; H hwnd,icon; U drag,plain; I limits[4]; } PROXY;
typedef struct { U used; TRAY data; } ICON;
static H instance,agent,bridge;
static PROXY proxies[256],*making;
static ICON icons[64];
/* The menu being received: the ids of its items by command, and its submenus. */
static U commands[256],command_count,tracking,taskbar_created;
static struct { U id; H menu; } menus[64];
static U menu_count;
static AH_Desktop out,in;
static char own[260];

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
/* "Open program" and "Close program", if the scheme has a sound for them: an alias, at once, else nothing. */
static void sound_of(H hwnd,S event){if(!GetWindow(hwnd,4))PlaySoundA(event,0,0x10000|1|2);}
static PROXY *proxy_of(H hwnd){for(U i=0;i<256;++i)if(proxies[i].id&&proxies[i].hwnd==hwnd)return &proxies[i];return 0;}
static PROXY *proxy_for(U id){for(U i=0;i<256;++i)if(proxies[i].id==id)return &proxies[i];return 0;}
static U style_of(void)
{
    if(in.flags&AH_DESK_BARE)return 0x80000000u;                               /* WS_POPUP */
    const U size=in.flags&AH_DESK_FIXED?0:0x00040000;                         /* WS_THICKFRAME */
    if(in.flags&AH_DESK_DIALOG)return 0x80c80000u|size;                       /* popup, caption, system menu */
    return 0x00ca0000|size|(size?0x00010000:0);                               /* minimize and maximize boxes */
}
static U extended_of(void){return in.flags&AH_DESK_BARE?0x80:in.flags&AH_DESK_DIALOG?1:0x40000;}
/* The window around a client of this size; a plain one is all client. */
static void around(RECT *frame,U style,U extended,U plain){if(!plain)AdjustWindowRectEx(frame,style,0,extended);}
static I __stdcall proxy_proc(H hwnd,U msg,U wp,I lp)
{
    if(making){making->hwnd=hwnd;making=0;}                                    /* the first messages come before CreateWindowEx returns */
    PROXY *p=proxy_of(hwnd);
    if(msg==0x10){if(p)tell(AH_DESK_CLOSE,p->id,0);return 0;}                  /* WM_CLOSE: the program decides */
    if(msg==0x02&&p){sound_of(hwnd,"Close");if(p->icon)DestroyIcon(p->icon);memset(p,0,sizeof *p);}   /* WM_DESTROY, also with its owner */
    if(msg==0x24&&p)                                                           /* WM_GETMINMAXINFO */
    {
        I *info=(I*)lp;RECT frame={0,0,0,0};
        around(&frame,(U)GetWindowLongA(hwnd,-16),(U)GetWindowLongA(hwnd,-20),p->plain);
        const I wide=frame.right-frame.left,high=frame.bottom-frame.top;
        if(p->limits[0]>1)info[6]=p->limits[0]+wide;
        if(p->limits[1]>1)info[7]=p->limits[1]+high;
        if(p->limits[2]){info[8]=p->limits[2]+wide;if(info[2]>info[8])info[2]=info[8];}
        if(p->limits[3]){info[9]=p->limits[3]+high;if(info[3]>info[9])info[3]=info[9];}
        return 0;
    }
    /* A plain window has every style of a framed one, so Windows treats it as
       such; only the frame has no room and is not drawn. */
    if(msg==0x83&&p&&p->plain)                                                 /* WM_NCCALCSIZE */
    {
        RECT *client=(RECT*)lp;const U style=(U)GetWindowLongA(hwnd,-16);
        if(style&0x20000000){client->right=client->left;client->bottom=client->top;} /* minimized: as with a frame, no client */
        else if(style&0x01000000)                                              /* maximized: its edge lies outside the screen */
        {const I x=GetSystemMetrics(32),y=GetSystemMetrics(33);client->left+=x;client->top+=y;client->right-=x;client->bottom-=y;}
        return 0;
    }
    if(msg==0x85&&p&&p->plain)return 0;                                        /* WM_NCPAINT */
    if(msg==0x86&&p&&p->plain)return 1;                                        /* WM_NCACTIVATE */
    if(msg==DRAG&&p){p->drag=wp;return 0;}
    if(msg==0x201&&p&&p->drag)
    {
        /* A drag that began in the Linux window goes on as one of the frame. */
        I at[2];const U command=p->drag;p->drag=0;GetCursorPos(at);
        return DefWindowProcA(hwnd,0x112,command,(at[0]&65535)|at[1]<<16);
    }
    return DefWindowProcA(hwnd,msg,wp,lp);
}
static void show_window(void)
{
    PROXY *p=proxy_for(in.id);const I fresh=!p;
    RECT frame={0,0,in.w,in.h};
    if(fresh)
    {
        /* shortcut: 256 Linux windows at once, the rest stay unseen; a list when somebody has them. */
        p=proxy_for(0);if(!p)return;
        const U style=style_of(),extended=extended_of();
        around(&frame,style,extended,in.flags&AH_DESK_PLAIN);
        const I wide=frame.right-frame.left,high=frame.bottom-frame.top;
        PROXY *over=in.parent?proxy_for(in.parent):0;
        I x=(I)0x80000000u,y=0;                                                /* CW_USEDEFAULT */
        if(in.flags&AH_DESK_PLACED){x=in.x;y=in.y;}
        else if(in.flags&(AH_DESK_DIALOG|AH_DESK_BARE))
        {
            RECT on={0,0,GetSystemMetrics(0),GetSystemMetrics(1)};if(over&&!IsIconic(over->hwnd))GetWindowRect(over->hwnd,&on);
            x=(on.left+on.right-wide)/2;y=(on.top+on.bottom-high)/2;if(x<0)x=0;if(y<0)y=0;
        }
        p->id=in.id;p->plain=in.flags&AH_DESK_PLAIN;for(U i=0;i<4;++i)p->limits[i]=(&in.min_w)[i];
        /* A dialog without a window to belong to belongs to the agent, which keeps it out of the taskbar. */
        making=p;
        H hwnd=CreateWindowExA(extended,"MemphixProxy",in.text,style,x,y,wide,high,over?over->hwnd:in.flags&AH_DESK_DIALOG?agent:0,0,instance,0);
        making=0;
        if(!hwnd){memset(p,0,sizeof *p);return;}
        p->hwnd=hwnd;sound_of(hwnd,"Open");
    }
    else
    {
        for(U i=0;i<4;++i)p->limits[i]=(&in.min_w)[i];
        char title[260];GetWindowTextA(p->hwnd,title,sizeof title);
        if(!same(title,in.text))SetWindowTextA(p->hwnd,in.text);
        const U style=(U)GetWindowLongA(p->hwnd,-16),plain=in.flags&AH_DESK_PLAIN;
        if(plain!=p->plain)
        {
            /* The title bar comes or goes: the client keeps its size, but not of a minimized or maximized window. */
            p->plain=plain;around(&frame,style,(U)GetWindowLongA(p->hwnd,-20),plain);
            SetWindowPos(p->hwnd,0,0,0,frame.right-frame.left,frame.bottom-frame.top,0x36|(style&0x21000000?1:0)); /* SWP_FRAMECHANGED */
        }
        else if(in.flags&(AH_DESK_SIZED|AH_DESK_MOVED))
        {
            around(&frame,style,(U)GetWindowLongA(p->hwnd,-20),plain);
            SetWindowPos(p->hwnd,0,in.x,in.y,frame.right-frame.left,frame.bottom-frame.top,
                         0x14|(in.flags&AH_DESK_SIZED?0:1)|(in.flags&AH_DESK_MOVED?0:2)); /* order and activation stay */
        }
    }
    if(in.flags&AH_DESK_ICON)
    {
        H old=p->icon;p->icon=CreateIcon(instance,16,16,1,32,in.mask,(const unsigned char*)in.pixels);
        SendMessageA(p->hwnd,0x80,0,(I)p->icon);SendMessageA(p->hwnd,0x80,1,(I)p->icon);
        if(old)DestroyIcon(old);
    }
    if(fresh)
    {
        ShowWindow(p->hwnd,5);
        memset(&out,0,sizeof out);out.op=AH_DESK_PROXY;out.id=p->id;out.hwnd=(U)p->hwnd;exchange(&out);
    }
}
static void drop_window(U id){PROXY *p=proxy_for(id);if(p)DestroyWindow(p->hwnd);}
static U own_icon[128]; /* the upper rows of the icon of Memphix, to find it by */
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
    if(t->data.tip[0]=='M'&&t->data.tip[1]=='e'&&t->data.tip[2]=='m'&&t->data.tip[3]=='p')for(U i=0;i<128;++i)own_icon[i]=in.pixels[i];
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
    const U picked=(U)TrackPopupMenu(root,0x100|0x20|8|2,x,y,0,agent,0); /* up and to the left, away from the corner */
    PostMessageA(agent,0,0,0);DestroyMenu(root);menu_count=0;tracking=0;
    if(picked&&picked<=command_count)
    {memset(&out,0,sizeof out);out.op=AH_DESK_MENU_PICK;out.id=commands[picked-1];out.parent=id;exchange(&out);}
}
/* Alt+Tab as USER of Windows 98 shows it: the icons, a frame around the chosen
   one and its title below. The list is in the order of the windows. */
enum { CELL=43, ACROSS=7, MOST=21 };
static H switcher,choices[MOST];
static U choice_count,chosen;
static I choice(H h)
{
    if(!IsWindowVisible(h))return 0;
    const U extended=(U)GetWindowLongA(h,-20);char title[2];
    return ((extended&0x40000)||(!GetWindow(h,4)&&!(extended&0x80)))&&GetWindowTextA(h,title,sizeof title);
}
static I __stdcall switch_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg!=15)return DefWindowProcA(hwnd,msg,wp,lp);
    PAINT paint;H dc=BeginPaint(hwnd,&paint);RECT all;GetClientRect(hwnd,&all);
    for(U i=0;i<choice_count;++i)
    {
        const I x=8+(I)(i%ACROSS)*CELL,y=8+(I)(i/ACROSS)*CELL;H icon=0;
        if(!SendMessageTimeoutA(choices[i],0x7f,1,0,2,200,(U*)&icon)||!icon)icon=(H)GetClassLongA(choices[i],-14);
        if(!icon)icon=LoadIconA(0,(S)32512);
        DrawIconEx(dc,x+5,y+5,icon,32,32,0,0,3);
        if(i==chosen){RECT mark={x,y,x+CELL-1,y+CELL-1};for(I k=0;k<2;++k){FrameRect(dc,&mark,(H)14);++mark.left;++mark.top;--mark.right;--mark.bottom;}}
    }
    RECT line={8,all.bottom-30,all.right-8,all.bottom-8};DrawEdge(dc,&line,10,15);
    char title[260];GetWindowTextA(choices[chosen],title,sizeof title);
    H old=SelectObject(dc,GetStockObject(17));SetBkMode(dc,1);line.left+=4;line.right-=4;
    DrawTextA(dc,title,-1,&line,0x8824);SelectObject(dc,old);EndPaint(hwnd,&paint); /* one line, middle, no prefix, ellipsis */
    return 0;
}
/* Where the icon of Memphix is in the tray. Explorer has no call for it: its
   upper rows are looked for, the lower ones have the dot. */
static I close_to(U a,U b){for(U i=0;i<24;i+=8){const I d=(I)(a>>i&255)-(I)(b>>i&255);if(d>8||d<-8)return 0;}return 1;}
static I tray_place(void)
{
    H bar=FindWindowA("Shell_TrayWnd",0),tray=bar?FindWindowExA(bar,0,"TrayNotifyWnd",0):0;RECT r={0,0,0,0};
    if(!tray||!GetWindowRect(tray,&r))return (GetSystemMetrics(0)-60)|(GetSystemMetrics(1)-28)<<16;
    H dc=GetDC(tray);I x=(r.right-r.left)/2-8,y=(r.bottom-r.top)/2-8;
    I b=0;for(;b+16<=r.bottom-r.top;++b)for(I a=0;a+16<=r.right-r.left;++a)
    {
        U i=0;
        for(;i<128;++i)
        {
            const U seen=GetPixel(dc,a+(I)(i%16),b+(I)(i/16));
            if(!close_to((seen&255)<<16|(seen&0xff00)|(seen>>16&255),own_icon[i]))break;
        }
        if(i==128){x=a;y=b;a=b=0x7000;}
    }
    ReleaseDC(tray,dc);
    static I last;                                          /* the robot is in its place while the computer is used */
    if(b<0x7000&&last)return last;
    return last=(r.left+x+8)|(r.top+y+2)<<16;
}
/* That somebody else uses the computer: a balloon of Windows at the icon of
   Memphix, for a while. No click hits it. */
enum { NOTICE_TIMER=7 };
static void show_notice(void)
{
    static H tip;
    static char text[260];
    static struct { U bytes,flags;H owner;U id;RECT area;H module;char *text; } tool;
    KillTimer(agent,NOTICE_TIMER);
    if(tip){DestroyWindow(tip);tip=0;}
    if(!in.text[0])return;
    LoadLibraryA("COMCTL32.DLL");
    copy(text,in.text,sizeof text);
    tip=CreateWindowExA(0x88,"tooltips_class32",text,0x80000043u,0,0,0,0,agent,0,instance,0); /* always, no prefix, balloon */
    tool.bytes=sizeof tool;tool.flags=0x120;tool.owner=agent;tool.module=instance;tool.text=text; /* TTF_TRACK, _TRANSPARENT */
    SendMessageA(tip,0x418,0,250);                                            /* TTM_SETMAXTIPWIDTH */
    SendMessageA(tip,0x404,0,(I)&tool);                                       /* TTM_ADDTOOL */
    SendMessageA(tip,0x420,1,(I)(in.flags?"This computer is ready to use":"This computer is in use")); /* TTM_SETTITLE, with the i */
    SendMessageA(tip,0x412,0,tray_place());                                   /* TTM_TRACKPOSITION */
    SendMessageA(tip,0x411,1,(I)&tool);                                       /* TTM_TRACKACTIVATE */
    SetTimer(agent,NOTICE_TIMER,15000,0);
}
/* Whether somebody else may use the computer. Balloons have no buttons, so it is
   a dialog. It opens without the focus: what is being typed must not answer it. */
static H permit;
static I __stdcall permit_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg==0xf)
    {
        PAINT paint;H dc=BeginPaint(hwnd,&paint);
        DrawIconEx(dc,12,12,LoadIconA(0,(S)32514),32,32,0,0,3); /* the question mark */
        EndPaint(hwnd,&paint);return 0;
    }
    if(msg==0x7){SetFocus(GetDlgItem(hwnd,2));return 0;}
    if(msg==0x400)return 0x534b0000|(GetFocus()==GetDlgItem(hwnd,1)?1:2); /* DM_GETDEFID, what Enter presses */
    if(msg==0x10||(msg==0x111&&!(wp>>16)&&((wp&0xffff)==1||(wp&0xffff)==2))) /* WM_CLOSE and Escape are no */
    {const U yes=msg==0x111&&(wp&0xffff)==1;DestroyWindow(hwnd);permit=0;tell(AH_DESK_ANSWER,0,yes);return 0;}
    return DefWindowProcA(hwnd,msg,wp,lp);
}
static void ask_permit(U on)
{
    if(permit){DestroyWindow(permit);permit=0;}
    if(!on)return;
    RECT r={0,0,360,146};AdjustWindowRectEx(&r,0x80c80000u,0,0x10009);
    const I wide=r.right-r.left,high=r.bottom-r.top;
    permit=CreateWindowExA(0x10009,"MemphixPermit","Permission Request",0x80c80000u,(GetSystemMetrics(0)-wide)/2,(GetSystemMetrics(1)-high)/2,wide,high,0,0,instance,0); /* topmost, a dialog */
    if(!permit)return;
    const H parts[3]={
        CreateWindowExA(0,"STATIC","A large language model is requesting permission to use this computer. It can see the screen and work with your programs.\n\nWhile it does, please do not use your mouse or keyboard.\n\nDo you want to allow this?",0x50000080u,56,12,292,92,permit,0,instance,0),
        CreateWindowExA(0,"BUTTON","&Allow",0x50010000u,100,112,75,23,permit,(H)1,instance,0),
        CreateWindowExA(0,"BUTTON","&Disallow",0x50010001u,185,112,75,23,permit,(H)2,instance,0)}; /* the default button */
    for(U i=0;i<3;++i)SendMessageA(parts[i],0x30,(U)GetStockObject(17),0);
    SetWindowPos(permit,(H)~0u,0,0,0,0,0x53); /* shown, topmost, not activated */
    MessageBeep(0x20);
}
static void switch_step(I step)
{
    if(!switcher)
    {
        choice_count=chosen=0;
        for(H h=GetWindow(GetDesktopWindow(),5);h&&choice_count<MOST;h=GetWindow(h,2))if(choice(h))choices[choice_count++]=h;
        if(!choice_count)return;
        /* From the desktop the first step goes to the front window, else to the one behind it. */
        if(step>0&&choices[0]!=GetForegroundWindow())step=0;
        const I rows=(I)(choice_count+ACROSS-1)/ACROSS,wide=16+CELL*ACROSS+6,high=16+CELL*rows+30+6;
        switcher=CreateWindowExA(0x88,"MemphixSwitch","",0x80400000u,(GetSystemMetrics(0)-wide)/2,(GetSystemMetrics(1)-high)/2,wide,high,agent,0,instance,0);
        if(!switcher)return;
        ShowWindow(switcher,4);
    }
    chosen=(chosen+choice_count+(U)step)%choice_count;
    InvalidateRect(switcher,0,1);UpdateWindow(switcher);
}
static void switch_end(U go)
{
    if(!switcher)return;
    DestroyWindow(switcher);switcher=0;
    if(go&&IsWindow(choices[chosen]))SwitchToThisWindow(choices[chosen],1);
}
/* Files let go over Windows by a Linux program: the same drag as from a program
   of Windows, dropped at once, so the window below does with them what it always
   does (Explorer copies them). They may only be copied. */
typedef struct { U a;unsigned short b,c;unsigned char d[8]; } GUID;
static const GUID folder_id={0x000214e6,0,0,{0xc0,0,0,0,0,0,0,0x46}},data_id={0x0000010e,0,0,{0xc0,0,0,0,0,0,0,0x46}};
#define METHOD(object,number,...) ((I(__stdcall*)(void*,__VA_ARGS__))(*(void***)(object))[number])
#define RELEASE(object) ((U(__stdcall*)(void*))(*(void***)(object))[2])(object)
static char dropped[256][260];
static U drop_count,dropping,asked;
static I __stdcall source_query(void *self,const GUID *id,void **to){(void)id;*to=self;return 0;}
static U __stdcall source_count(void *self){(void)self;return 1;}
/* OLE enters the window below and asks again only for a message of the mouse,
   which no longer moves: the drag gets one of its own each time. */
static void nudge(void){PostThreadMessageA(GetCurrentThreadId(),0x200,0,0);}
static I __stdcall source_continue(void *self,I escape,U keys)
{
    (void)self;(void)keys;
    if(escape)return 0x40101;                                                  /* DRAGDROP_S_CANCEL */
    if(++asked>3)return 0x40100;                                               /* DRAGDROP_S_DROP */
    nudge();
    return 0;
}
static I __stdcall source_feedback(void *self,U effect){(void)self;(void)effect;return 0;}
static void *const source_methods[]={source_query,source_count,source_count,source_continue,source_feedback};
static void *parse(void *folder,S name)
{
    unsigned short wide[260];void *item=0;
    if(!MultiByteToWideChar(0,0,name,-1,wide,260))return 0;
    return METHOD(folder,3,H,void*,unsigned short*,U*,void**,U*)(folder,agent,0,wide,0,&item,0)?0:item;
}
/* A data object holds items of one folder; the names from `from` on that share its folder. */
static U drop_folder(void *desktop,U from)
{
    static void *items[256];
    void *place=0,*folder=0,*data=0;const void *source=source_methods;
    char *first=dropped[from];U cut=0,count=0,next=from;
    for(U i=0;first[i];++i)if(first[i]==92)cut=i+1;
    char path[260];copy(path,first,cut>3?cut:cut+1);
    if((place=parse(desktop,path)))METHOD(desktop,5,void*,void*,const GUID*,void**)(desktop,place,0,&folder_id,&folder);
    for(;next<drop_count;++next)
    {
        char *name=dropped[next];U i=0,last=0;
        for(;name[i];++i)if(name[i]==92)last=i+1;
        for(i=0;i<cut&&name[i]==first[i];++i){}
        if(i<cut||last!=cut)break;
        if(folder&&(items[count]=parse(folder,name+cut)))++count;
    }
    if(count)METHOD(folder,10,H,U,void**,const GUID*,U*,void**)(folder,agent,count,items,&data_id,0,&data);
    if(data){U effect=0;asked=0;nudge();DoDragDrop(data,&source,1,&effect);RELEASE(data);}
    while(count)CoTaskMemFree(items[--count]);
    if(folder)RELEASE(folder);
    if(place)CoTaskMemFree(place);
    return next;
}
static void drop_files(void)
{
    static I ready;void *desktop=0;
    if(!ready){OleInitialize(0);ready=1;}
    dropping=1;
    if(!SHGetDesktopFolder(&desktop)){for(U i=0;i<drop_count;)i=drop_folder(desktop,i);RELEASE(desktop);}
    dropping=drop_count=0;
}
/* "LINUX.EXE /dialog id": a file dialog or message box for a Linux program, in a process of its
   own so several can be open and the taskbar goes on. */
static I ask(U id,U part){memset(&in,0,sizeof in);in.op=AH_DESK_DIALOG_ASK;in.id=id;in.parent=part;return exchange(&in);}
static I __stdcall browse_start(H hwnd,U msg,I lp,I data)
{
    (void)lp;if(msg==1){SetWindowTextA(hwnd,own);SendMessageA(hwnd,0x466,1,data);} /* BFFM_INITIALIZED, BFFM_SETSELECTION */
    return 0;
}
/* 0, or why the host does not take the file. */
static U chose(U id,S path){memset(&out,0,sizeof out);out.op=AH_DESK_DIALOG_FILE;out.id=id;copy(out.text,path,sizeof out.text);return exchange(&out)?0:1;}
/* What to share, in a list: its number, or ~0. */
static U share_pick=~0u;
static I __stdcall share_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg==0x7){SetFocus(GetDlgItem(hwnd,100));return 0;}
    if(msg==0x400)return 0x534b0001; /* DM_GETDEFID: Enter shares */
    if(msg==0x111&&((wp&0xffff)==1||((wp&0xffff)==100&&wp>>16==2)))share_pick=(U)SendMessageA(GetDlgItem(hwnd,100),0x188,0,0); /* LBN_DBLCLK, LB_GETCURSEL */
    else if(msg!=0x10&&!(msg==0x111&&(wp&0xffff)==2))return DefWindowProcA(hwnd,msg,wp,lp);
    PostQuitMessage(0);return 0;
}
static U share_dialog(U id,S title,U count)
{
    CLASS c={0};c.proc=share_proc;c.instance=instance;c.cursor=LoadCursorA(0,(S)32512);c.brush=(H)16;c.name="MemphixShare";
    RegisterClassA(&c);
    RECT r={0,0,320,232};AdjustWindowRectEx(&r,0x80c80000u,0,0x10009);
    const I wide=r.right-r.left,high=r.bottom-r.top;
    const H box=CreateWindowExA(0x10009,c.name,title,0x80c80000u,(GetSystemMetrics(0)-wide)/2,(GetSystemMetrics(1)-high)/2,wide,high,0,0,instance,0);
    if(!box)return ~0u;
    const H parts[4]={
        CreateWindowExA(0,"STATIC","&Select what the program may see:",0x50000000u,12,12,296,16,box,0,instance,0),
        CreateWindowExA(0x200,"LISTBOX","",0x50210141u,12,30,296,156,box,(H)100,instance,0), /* tab stop, scroll bar, rows cut off, notifies */
        CreateWindowExA(0,"BUTTON","Share",0x50010001u,152,197,75,23,box,(H)1,instance,0),
        CreateWindowExA(0,"BUTTON","Cancel",0x50010000u,233,197,75,23,box,(H)2,instance,0)};
    for(U i=0;i<4;++i)SendMessageA(parts[i],0x30,(U)GetStockObject(17),0);
    for(U i=0;i<count&&ask(id,3+i);++i)SendMessageA(parts[1],0x180,0,(I)in.text); /* LB_ADDSTRING */
    SendMessageA(parts[1],0x186,0,0); /* LB_SETCURSEL */
    ShowWindow(box,5);SetForegroundWindow(box);SetFocus(parts[1]);
    MSG m;while(GetMessageA(&m,0,0,0)>0)if(!IsDialogMessageA(box,&m)){TranslateMessage(&m);DispatchMessageA(&m);}
    DestroyWindow(box);
    return share_pick;
}
static void file_dialog(U id)
{
    static char title[260],folder[260],files[32768],filter[32768],path[520],extension[16];
    U flags,count,index,at=0,okay=0;H owner;
    if(!ask(id,0))return;
    copy(title,in.text,sizeof title);flags=in.flags;owner=IsWindow((H)in.hwnd)?(H)in.hwnd:0;count=(U)in.w;index=(U)in.h;
    if(flags&AH_DIALOG_SCREEN){index=share_dialog(id,title,count);okay=index<count;}
    else if(flags&AH_DIALOG_MESSAGE)
    {
        /* In front, as the program that asks may have no window at all. */
        index=ask(id,1)?(U)MessageBoxA(owner,(char*)in.pixels,title,count|0x10000):0;okay=index!=0;
    }
    else if(ask(id,1))copy(folder,in.text,sizeof folder);
    if(flags&(AH_DIALOG_MESSAGE|AH_DIALOG_SCREEN)){}
    else if(flags&AH_DIALOG_FOLDER)
    {
        copy(own,title[0]?title:"Browse for Folder",sizeof own);
        BROWSE b={owner,0,path,"Select a folder.",1,browse_start,(I)folder,0};   /* only what is on a disk */
        OleInitialize(0);
        void *item=SHBrowseForFolderA(&b);
        if(item){okay=SHGetPathFromIDListA(item,path)&&!chose(id,path);CoTaskMemFree(item);}
    }
    else
    {
        for(U i=0;i<count&&ask(id,3+i)&&at+1300<sizeof filter;++i)
        {
            copy(filter+at,in.text[0]?in.text:(char*)in.pixels,260);while(filter[at++]){}
            copy(filter+at,(char*)in.pixels,1024);while(filter[at++]){}
        }
        if(!at){copy(filter,"All Files (*.*)",32);copy(filter+16,"*.*",8);index=0;}
        if(ask(id,2))copy(files,in.text,260);
        for(U i=0;files[i];++i)if(files[i]=='.')copy(extension,files+i+1,sizeof extension);
        for(;;)
        {
            OPENFILE f={sizeof f,owner,instance,filter,0,0,index+1,files,sizeof files,0,0,folder,title[0]?title:0,
                        0x80000|0x4|0x8|0x800|(flags&AH_DIALOG_SAVE?0x2:0x1000|(flags&AH_DIALOG_SEVERAL?0x200:0)),0,0,extension[0]?extension:0,0,0,0};
            okay=(U)(flags&AH_DIALOG_SAVE?GetSaveFileNameA(&f):GetOpenFileNameA(&f));
            if(!okay)break;
            index=f.index?f.index-1:0;
            /* Of several the first is their folder. */
            S one=files;while(*one)++one;
            if(!(flags&AH_DIALOG_SEVERAL)||!one[1]){okay=!chose(id,files);}
            else for(S name=one+1;*name;++name)
            {
                U n=0;copy(path,files,260);while(path[n])++n;
                if(path[n-1]!=92)path[n++]=92;                                 /* a backslash */
                copy(path+n,name,sizeof path-n);if(chose(id,path))okay=0;
                while(*name)++name;
            }
            if(okay||!(flags&AH_DIALOG_SAVE))break;
            MessageBoxA(owner,"You cannot save here. Choose another folder, such as one in your home folder (H:).",title[0]?title:"Save As",0x30);
        }
    }
    memset(&out,0,sizeof out);out.op=AH_DESK_DIALOG_END;out.id=id;out.flags=okay;out.parent=index;exchange(&out);
}
static void start_dialog(U id)
{
    char line[300],digits[12];U n=12,at=0;
    for(digits[--n]=0;id||n==11;id/=10)digits[--n]=(char)('0'+id%10);
    copy(line,own,sizeof line);while(line[at])++at;
    copy(line+at," /dialog ",20);copy(line+at+9,digits+n,12);
    if(WinExec(line,5)<32){memset(&out,0,sizeof out);out.op=AH_DESK_DIALOG_END;out.id=in.id;exchange(&out);}
}
/* The rows of a control of any program, for the host's automation. Pointers reach the
   other program in a view of the paging file, which Windows 98 has in all of them. */
static I answers;
static I query(H to,U msg,U wp,const void *lp)
{
    U result=0;
    if(answers&&!SendMessageTimeoutA(to,msg,wp,(I)lp,2,1000,&result))answers=0;       /* SMTO_ABORTIFHUNG */
    return answers?(I)result:0;
}
/* With look, only the place of the chosen row is asked, and it is scrolled into view. */
static void read_rows(H to,U kind,U chosen,U look,U add)
{
    static char *shared;static AH_Desktop row;
    /* Messages: how many, the text, its place, and what is selected. */
    static const unsigned short codes[][3]={{0,0,0},{0x1004,0x102d,0x100e},{0x1105,0x110c,0x1104},{0x1304,0x1305,0x130a},{0x418,0x42d,0x41d},{0x18b,0x189,0x198},{0x146,0x148,0},{0x406,0x402,0x40a}};
    if(!shared)shared=(char*)MapViewOfFile(CreateFileMappingA((H)~0u,0,4,0,8192,0),2,0,0,0);
    answers=shared!=0;
    const unsigned short *code=codes[kind];
    I *item=(I*)shared,*place=(I*)(shared+64);char *text=shared+128;                   /* 8000 bytes: nothing bounds a toolbar's */
    const U style=(U)GetWindowLongA(to,-16);
    const I drawn=(kind==AH_ROWS_LISTBOX&&style&0x30&&!(style&0x40))||(kind==AH_ROWS_COMBO&&style&0x30&&!(style&0x200));
    const I count=query(to,code[0],0,0);
    I node=kind==AH_ROWS_TREE?query(to,0x110a,0,0):0;                                  /* TVGN_ROOT */
    const I current=kind==AH_ROWS_TREE?query(to,0x110a,9,0):kind==AH_ROWS_TABS?query(to,0x130b,0,0):kind==AH_ROWS_COMBO?query(to,0x147,0,0):-1;
    const I columns=kind==AH_ROWS_LISTVIEW&&(style&3)==1?query((H)query(to,0x101f,0,0),0x1200,0,0):1;
    for(I i=0;answers&&i<count&&i<2000&&(kind!=AH_ROWS_TREE||node);++i)
    {
        if(chosen&&chosen!=(U)i+1){if(kind==AH_ROWS_TREE)node=query(to,0x110a,6,(void*)node);continue;}
        U hidden=0;I command=0;
        memset(&row,0,sizeof row);memset(shared,0,512);row.op=AH_DESK_ROW;row.id=(U)i;
        if(chosen&&look)
        {
            if(kind==AH_ROWS_LISTVIEW){query(to,0x1013,(U)i,0);place[0]=1;}
            if(kind==AH_ROWS_TREE){query(to,0x1114,0,(void*)node);place[0]=node;}
        }
        else if(kind==AH_ROWS_LISTVIEW)
        {
            if(chosen)
            {
                item[3]=0;item[4]=3;if(!add)query(to,0x102b,~0u,item);                 /* nothing, then this one */
                item[3]=item[4]=3;query(to,0x102b,(U)i,item);query(to,0x1013,(U)i,0);break;
            }
            for(I c=0,at=0;c<(columns<1?1:columns)&&c<8&&at<250;++c)
            {
                item[2]=c;item[5]=(I)text;item[6]=260;text[0]=0;query(to,code[1],(U)i,item);
                if(c){copy(row.text+at,at<250?" | ":"",sizeof row.text-(U)at);while(row.text[at])++at;}
                copy(row.text+at,text,sizeof row.text-(U)at);while(row.text[at])++at;
            }
            if(query(to,0x102c,(U)i,(void*)2))row.flags|=AH_ROW_SELECTED;
            place[0]=1;                                                                /* LVIR_ICON */
        }
        else if(kind==AH_ROWS_TREE)
        {
            if(chosen){query(to,0x110b,9,(void*)node);break;}
            item[0]=0x59;item[1]=node;item[3]=0x20;item[4]=(I)text;item[5]=260;query(to,code[1],0,item);
            if(node==current)row.flags|=AH_ROW_SELECTED;
            if(item[8]&&!(item[2]&0x20))row.flags|=AH_ROW_CLOSED;
            for(I up=node;row.parent<64&&(up=query(to,0x110a,3,(void*)up))!=0;)++row.parent;
            place[0]=node;
        }
        else if(kind==AH_ROWS_TABS)
        {
            if(chosen){query(to,0x1330,(U)i,0);break;}                                 /* TCM_SETCURFOCUS tells the program */
            item[0]=1;item[3]=(I)text;item[4]=260;query(to,code[1],(U)i,item);
            if(i==current)row.flags|=AH_ROW_SELECTED;
        }
        else if(kind==AH_ROWS_TOOLBAR)
        {
            query(to,0x417,(U)i,item);command=item[1];
            const U state=(U)item[2]&0xff,shape=(U)item[2]>>8&0xff;
            hidden=state&8||shape&1;                                                   /* a separator */
            if(!hidden&&query(to,code[1],(U)command,text)<0)text[0]=0;
            if(!(state&4))row.flags|=AH_ROW_DISABLED;
            if(state&1)row.flags|=AH_ROW_SELECTED;
        }
        else if(kind==AH_ROWS_STATUS){if((query(to,0x403,(U)i,0)&0xffff)<1000)query(to,code[1],(U)i,text);}
        else
        {
            const U id=(U)GetWindowLongA(to,-12)&0xffff,combo=kind==AH_ROWS_COMBO;
            if(chosen){query(to,combo?0x14e:0x186,(U)i,0);PostMessageA(GetParent(to),0x111,1u<<16|id,(I)to);break;} /* and the program hears of it */
            if(!drawn&&(U)query(to,combo?0x149:0x18a,(U)i,0)<1000)query(to,code[1],(U)i,text);
            if(combo?i==current:query(to,0x187,(U)i,0)>0)row.flags|=AH_ROW_SELECTED;
        }
        if(kind!=AH_ROWS_LISTVIEW)copy(row.text,text,sizeof row.text);
        if(code[2]&&query(to,code[2],kind==AH_ROWS_TREE?1:(U)i,place)&&answers){row.x=place[0];row.y=place[1];row.w=place[2]-place[0];row.h=place[3]-place[1];}
        if(kind==AH_ROWS_TREE)node=query(to,0x110a,6,(void*)node);                     /* the next that is not in a closed one */
        if(!hidden&&answers&&!exchange(&row))return;
    }
    memset(&row,0,sizeof row);row.op=AH_DESK_ROWS_END;row.flags=answers!=0;exchange(&row);
}
static void receive(void)
{
    /* A drop gets the messages of this window too; what they bring waits for it. */
    while(!dropping)
    {
        memset(&in,0,sizeof in);in.op=AH_DESK_NEXT;
        if(!exchange(&in)||!in.op)return;
        if(in.op==AH_DESK_WINDOW)show_window();
        else if(in.op==AH_DESK_WINDOW_GONE)drop_window(in.id);
        else if(in.op==AH_DESK_TRAY)show_icon();
        else if(in.op==AH_DESK_TRAY_GONE)drop_icon(in.id);
        else if(in.op==AH_DESK_MENU_ITEM)add_item();
        else if(in.op==AH_DESK_SWITCH)switch_step(in.x);
        else if(in.op==AH_DESK_SWITCH_END)switch_end(in.id);
        else if(in.op==AH_DESK_DROP_FILE){if(drop_count<256)copy(dropped[drop_count++],in.text,260);}
        else if(in.op==AH_DESK_DROP)drop_files();
        else if(in.op==AH_DESK_BEEP&&in.id)PlaySoundA(in.id==2?"C:\\WINDOWS\\MEDIA\\NOTIFY.WAV":"C:\\WINDOWS\\MEDIA\\START.WAV",0,0x20000|1|2); /* the robot is done, or clicks as Explorer does */
        else if(in.op==AH_DESK_BEEP)MessageBeep(0);
        else if(in.op==AH_DESK_ROWS)read_rows((H)in.hwnd,in.id,in.parent,in.flags&1,in.flags&2);
        else if(in.op==AH_DESK_NOTICE)show_notice();
        else if(in.op==AH_DESK_PERMIT)ask_permit(in.id);
        else if(in.op==AH_DESK_FILE_DIALOG)start_dialog(in.id);
        else if(in.op==AH_DESK_MENU_SHOW)show_menu(in.id,in.x,in.y);
    }
}
/* The dots of SHELL32 behind Log Off and Shut Down, by its rules: they go when another
   program comes to the front, as theirs do for the question below. The host dims the
   Linux windows for a window of this class. */
static H dots;
static I __stdcall dots_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg==0x6&&!(wp&0xffff)&&!(lp&&GetWindow((H)lp,4)==hwnd)){ShowWindow(hwnd,0);PostMessageA(hwnd,0x10,0,0);} /* WM_ACTIVATE, WM_CLOSE */
    if(msg==0x2)dots=0;
    if(msg==0xf||msg==0x14||msg==0x85){if(msg==0xf){PAINT paint;BeginPaint(hwnd,&paint);EndPaint(hwnd,&paint);}return 1;} /* what is there stays */
    return DefWindowProcA(hwnd,msg,wp,lp);
}
static void dot_screen(void)
{
    static const unsigned short pattern[8]={0x55,0xaa,0x55,0xaa,0x55,0xaa,0x55,0xaa};
    const I wide=GetSystemMetrics(0),high=GetSystemMetrics(1);
    dots=CreateWindowExA(0x88,"FakeDesktopWClass","",0x80000000u,0,0,wide,high,0,0,GetModuleHandleA(0),0);
    if(!dots)return;
    ShowWindow(dots,5);SetForegroundWindow(dots);
    H dc=GetDC(dots),bits=CreateBitmap(8,8,1,1,pattern),brush=CreatePatternBrush(bits),old=SelectObject(dc,brush);
    PatBlt(dc,0,0,wide,high,0xa0329);
    SelectObject(dc,old);DeleteObject(brush);DeleteObject(bits);ReleaseDC(dots,dc);
}
static I __stdcall agent_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg==WAKE){receive();return 0;}
    if(msg==0x113&&wp==NOTICE_TIMER){in.text[0]=0;show_notice();return 0;}
    if(msg==TRAY_EVENT)
    {
        const U button=lp==0x202?1:lp==0x205?2:lp==0x208?3:0; /* left, right, middle, released */
        if(button)tell(AH_DESK_TRAY_CLICK,wp,button);
        return 0;
    }
    if(msg==taskbar_created&&msg)
    {for(U i=0;i<64;++i)if(icons[i].used)Shell_NotifyIconA(0,&icons[i].data);return 0;}
    if(msg==0x11) /* WM_QUERYENDSESSION: Linux programs get no question of their own */
        for(U i=0;i<256;++i)if(proxies[i].id&&tell(AH_DESK_LEAVING,0,0))
        {
            if(!dots)dot_screen();
            const I answer=MessageBoxA(dots?dots:hwnd,"Linux programs are still open. If you continue, they are closed and you lose any unsaved work in them.\n\nDo you want to continue?",
                                       "Memphix",0x4|0x30|0x100|0x10000);
            if(answer!=6&&dots)DestroyWindow(dots);
            return answer==6;
        }
    if(msg==0x16&&!wp&&dots)DestroyWindow(dots); /* WM_ENDSESSION: another program said no */
    return DefWindowProcA(hwnd,msg,wp,lp);
}
/* What follows the program's name on the command line. */
/* A file or an address, with the Linux program of that name (.exe or not), "" the default one. */
static I open_in_linux(S name,S leaf)
{
    AH_Desktop ask;I sent;
    do /* an address longer than the record goes in parts */
    {
        char *program=(char*)ask.pixels,*end=program;
        memset(&ask,0,sizeof ask);ask.op=AH_DESK_OPEN;
        copy(ask.text,name,sizeof ask.text);copy(program,leaf,sizeof ask.pixels);
        while(*end)++end;
        while(end>program&&*end!='.')--end;
        *end=0;
        for(U n=0;*name&&n<sizeof ask.text-1;++n)++name;
        ask.flags=*name!=0;
        sent=bridge!=(H)~0u&&exchange(&ask);
    }while(sent&&*name);
    return sent;
}
/* The addresses that programs of Windows open, as browsers of the time took them (ddeexec of http). */
static H __stdcall linked(U type,U format,H conversation,H topic,H service,H data,U a,U b)
{
    static char address[4096];
    if(type==0x1062)return (H)1; /* XTYP_CONNECT */
    if(type!=0x4050)return 0;    /* XTYP_EXECUTE */
    memset(address,0,sizeof address);DdeGetData(data,address,sizeof address-1,0);
    S at=address;char *end=address;
    if(*at=='"'){++at;++end;}
    while(*end&&*end!='"')++end;
    *end=0;
    return open_in_linux(at,"")?(H)0x8000:0;
}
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
    S name=argument(),leaf=own;
    GetModuleFileNameA(0,own,sizeof own);
    for(S at=own;*at;++at)if(*at==92)leaf=at+1; /* a backslash */
    const I copied=!same(leaf,"LINUX.EXE");
    static const char dialog[]="/dialog ";
    U n=0;while(dialog[n]&&name[n]==dialog[n])++n;
    if(!dialog[n])
    {
        U id=0;for(S p=name+n;*p>='0'&&*p<='9';++p)id=id*10+(U)(*p-'0');
        file_dialog(id);
        ExitProcess(0);
    }
    if(*name||copied)
    {
        if(copied&&*name=='"'){char *end=(char*)++name;while(*end&&*end!='"')++end;*end=0;}
        I sent=1;
        if(copied)sent=open_in_linux(name,leaf);
        else{memset(&out,0,sizeof out);out.op=AH_DESK_RUN;copy(out.text,name,sizeof out.text);sent=bridge!=(H)~0u&&exchange(&out);}
        if(!sent)MessageBoxA(0,"The Linux program could not be started.",own,0x10);
        ExitProcess(0);
    }
    CreateMutexA(0,0,"MemphixDesktop");
    if(GetLastError()==183||bridge==(H)~0u)ExitProcess(0);
    taskbar_created=RegisterWindowMessageA("TaskbarCreated");
    CLASS c={0,agent_proc,0,0,instance,0,LoadCursorA(0,(S)32512),(H)16,0,"MemphixDesktop"};RegisterClassA(&c);
    c.proc=proxy_proc;c.name="MemphixProxy";c.icon=LoadIconA(0,(S)32512);RegisterClassA(&c);
    c.proc=switch_proc;c.name="MemphixSwitch";RegisterClassA(&c);
    c.proc=permit_proc;c.name="MemphixPermit";RegisterClassA(&c);
    c.proc=dots_proc;c.name="FakeDesktopWClass";c.brush=0;RegisterClassA(&c);
    agent=CreateWindowExA(0x80,"MemphixDesktop","Memphix",0x80000000u,0,0,0,0,0,0,instance,0);
    U dde=0;if(!DdeInitializeA(&dde,linked,0,0))DdeNameService(dde,DdeCreateStringHandleA(dde,"Memphix",1004),0,1);
    void *folder=0;memset(&out,0,sizeof out);out.op=AH_DESK_READY;out.hwnd=(U)agent;
    if(!SHGetSpecialFolderLocation(0,2,&folder))SHGetPathFromIDListA(folder,out.text); /* CSIDL_PROGRAMS */
    if(!exchange(&out))ExitProcess(0);
    receive();
    MSG m;while(GetMessageA(&m,0,0,0)>0)if(!permit||!IsDialogMessageA(permit,&m)){TranslateMessage(&m);DispatchMessageA(&m);}
    for(U i=0;i<64;++i)if(icons[i].used)Shell_NotifyIconA(2,&icons[i].data);
    ExitProcess(0);
}
