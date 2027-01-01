/* SPDX-License-Identifier: GPL-2.0-or-later */
/* "LINUX.EXE /window id": a window of the toolkit (docs/TOOLKIT.md), in a process
   of its own. It is a dialog of Windows, and all in it are controls of Windows.
   The host (tools/host_window_linux.h) has read the description and tells the
   parts one by one; this lays them out, tells what the user does, and takes changes. */
typedef struct { U kind,parent,flags;I low,high,wide,lines;H hwnd;I w,h; RECT at; } PART;
enum { PARTS=200, FIRST=100, GAP=7, MARGIN=11, WIDEST=330 };
static PART parts[PARTS+1];            /* 0 is the window */
static U part_count,window_id,setting,moved;
static char words[1024];
static I gui(U op,U part,U flags){memset(&in,0,sizeof in);in.op=op;in.id=window_id;in.parent=part;in.flags=flags;return exchange(&in);}
static void say_value(U i,S value)
{
    memset(&out,0,sizeof out);out.op=AH_DESK_GUI_CHANGED;out.id=window_id;out.parent=i;
    copy((char*)out.pixels,value,sizeof out.pixels);exchange(&out);
}
static void say_number(U i,I value)
{
    char digits[12];U n=12,left=value<0?(U)-value:(U)value;
    digits[--n]=0;do digits[--n]=(char)('0'+left%10);while(left/=10);
    if(value<0)digits[--n]='-';
    say_value(i,digits+n);
}
static I number_of(S s){I n=0,minus=*s=='-';if(minus)++s;while(*s>='0'&&*s<='9')n=n*10+(*s++-'0');return minus?-n:n;}
static I holds(U kind){return kind==AH_GUI_WINDOW||kind==AH_GUI_ROW||kind==AH_GUI_COLUMN||kind==AH_GUI_GROUP;}
/* Takes the width it is given; the others keep their own. */
static I grows(U i)
{
    const U kind=parts[i].kind;
    if(kind==AH_GUI_BUTTON||kind==AH_GUI_ICON)return 0;
    if(parts[parts[i].parent].kind!=AH_GUI_ROW)return 1;
    return parts[i].flags&AH_GUI_WIDE||kind==AH_GUI_EDIT||kind==AH_GUI_LIST||kind==AH_GUI_COMBO||kind==AH_GUI_SLIDER||kind==AH_GUI_PROGRESS||
           kind==AH_GUI_COLUMN||kind==AH_GUI_GROUP||kind==AH_GUI_ROW;
}
static I lines_high(H hwnd,I wide,I *widest)
{
    static char text[1024];RECT r={0,0,wide,0};
    H dc=GetDC(hwnd),old=SelectObject(dc,GetStockObject(17));
    GetWindowTextA(hwnd,text,sizeof text);
    if(!text[0])copy(text," ",2);
    DrawTextA(dc,text,-1,&r,0x410); /* DT_CALCRECT, DT_WORDBREAK */
    SelectObject(dc,old);ReleaseDC(hwnd,dc);
    if(widest)*widest=r.right;
    return r.bottom;
}
static void measure(U i)
{
    PART *p=parts+i;I w=0,h=0,count=0;
    const I across=p->kind==AH_GUI_ROW;
    if(holds(p->kind))
    {
        for(U c=i+1;c<=part_count;++c)if(parts[c].parent==i)
        {
            measure(c);
            if(across){w+=parts[c].w+(count?GAP:0);if(parts[c].h>h)h=parts[c].h;}
            else{h+=parts[c].h+(count?GAP:0);if(parts[c].w>w)w=parts[c].w;}
            ++count;
        }
        if(p->kind==AH_GUI_GROUP)
        {
            I title=0;lines_high(p->hwnd,2000,&title);
            if(w<title)w=title;
            w+=2*MARGIN;h+=18+MARGIN;
        }
    }
    else if(p->kind==AH_GUI_TEXT)h=lines_high(p->hwnd,p->wide?p->wide:WIDEST,&w);
    else if(p->kind==AH_GUI_CHECK||p->kind==AH_GUI_RADIO){lines_high(p->hwnd,2000,&w);w+=20;h=16;}
    else if(p->kind==AH_GUI_BUTTON){lines_high(p->hwnd,2000,&w);w+=16;if(w<75)w=75;h=23;}
    else if(p->kind==AH_GUI_EDIT){w=150;h=p->lines>1?p->lines*13+8:21;}
    else if(p->kind==AH_GUI_COMBO){w=150;h=21;}
    else if(p->kind==AH_GUI_LIST){w=200;h=p->lines*13+4;}
    else if(p->kind==AH_GUI_SLIDER){w=200;h=30;}
    else if(p->kind==AH_GUI_PROGRESS){w=200;h=15;}
    else if(p->kind==AH_GUI_ICON)w=h=32;
    else if(p->kind==AH_GUI_LINE){w=20;h=2;}
    p->w=p->wide>w||(p->wide&&p->kind!=AH_GUI_TEXT)?p->wide:w;p->h=h;
}
static void place(U i,I x,I y,I wide,I high)
{
    PART *p=parts+i;
    if(p->hwnd&&i&&(p->at.left!=x||p->at.top!=y||p->at.right!=wide||p->at.bottom!=high)) /* the last two are its size */
    {
        p->at.left=x;p->at.top=y;p->at.right=wide;p->at.bottom=high;moved=1;
        MoveWindow(p->hwnd,x,y,wide,p->kind==AH_GUI_COMBO?high+13*8+6:high,1);
    }
    if(!holds(p->kind))return;
    if(p->kind==AH_GUI_GROUP){x+=MARGIN;y+=18;wide-=2*MARGIN;}
    const I across=p->kind==AH_GUI_ROW;I growing=0,free=wide,count=0,buttons=1;
    if(across)
    {
        for(U c=i+1;c<=part_count;++c)if(parts[c].parent==i){growing+=grows(c);free-=parts[c].w+(count++?GAP:0);if(parts[c].kind!=AH_GUI_BUTTON)buttons=0;}
        if(!growing&&p->flags&AH_GUI_CENTER)x+=free/2;
        else if(!growing&&buttons)x+=free; /* as in the dialogs of Windows */
    }
    for(U c=i+1;c<=part_count;++c)if(parts[c].parent==i)
    {
        I w=parts[c].w;const I h=parts[c].h;
        if(across)
        {
            if(grows(c)&&growing){const I more=free/growing--;w+=more;free-=more;}
            /* A text is level with the field or button beside it. */
            const I down=parts[c].kind==AH_GUI_TEXT||parts[c].kind==AH_GUI_CHECK||parts[c].kind==AH_GUI_RADIO||parts[c].kind==AH_GUI_LINE?(high-h)/2:0;
            place(c,x,y+(down>0&&high<40?down:0),w,h);x+=w+GAP;
        }
        else{place(c,x,y,grows(c)?wide:w,h);y+=h+GAP;}
    }
}
/* It never gets smaller: a text that changes does not make the window jump. */
static void lay_out(void)
{
    static I least_w=170,least_h;RECT r={0,0,0,0},now;PART *p=parts;
    measure(0);
    if(p->w>least_w)least_w=p->w;
    if(p->h>least_h)least_h=p->h;
    moved=0;place(0,MARGIN,MARGIN,least_w,least_h);
    if(moved)RedrawWindow(p->hwnd,0,0,0x85); /* each took along the picture of what it lay over on its way */
    r.right=least_w+2*MARGIN;r.bottom=least_h+2*MARGIN;
    AdjustWindowRectEx(&r,(U)GetWindowLongA(p->hwnd,-16),0,(U)GetWindowLongA(p->hwnd,-20));
    GetWindowRect(p->hwnd,&now);
    const I w=r.right-r.left,h=r.bottom-r.top;
    if(w==now.right-now.left&&h==now.bottom-now.top)return;
    if(IsWindowVisible(p->hwnd)){SetWindowPos(p->hwnd,0,0,0,w,h,0x16);return;} /* not moved, no other order or focus */
    RECT desk={0,0,GetSystemMetrics(0),GetSystemMetrics(1)};
    SystemParametersInfoA(0x30,0,&desk,0);                                    /* SPI_GETWORKAREA */
    const H owner=GetWindow(p->hwnd,4);
    if(owner&&!IsIconic(owner)&&GetWindowRect(owner,&now)){r=now;}else r=desk;
    I x=r.left+(r.right-r.left-w)/2,y=r.top+(r.bottom-r.top-h)/2;
    if(x+w>desk.right)x=desk.right-w;
    if(y+h>desk.bottom)y=desk.bottom-h;
    SetWindowPos(p->hwnd,0,x<desk.left?desk.left:x,y<desk.top?desk.top:y,w,h,0x14);
}
static void fill(U i)
{
    const H to=parts[i].hwnd;const I combo=parts[i].kind==AH_GUI_COMBO;
    SendMessageA(to,combo?0x14b:0x184,0,0);                                   /* RESETCONTENT */
    for(I n=0;n<4000&&gui(AH_DESK_GUI_ITEM,i,(U)n);++n)SendMessageA(to,combo?0x143:0x180,0,(I)in.pixels);
}
static void set_value(U i,S value)
{
    const PART *p=parts+i;const I n=number_of(value);
    setting=1;
    if(p->kind==AH_GUI_CHECK||p->kind==AH_GUI_RADIO)
    {
        if(p->kind==AH_GUI_RADIO&&n)for(U c=1;c<=part_count;++c)if(parts[c].kind==AH_GUI_RADIO&&parts[c].parent==p->parent)SendMessageA(parts[c].hwnd,0xf1,0,0);
        SendMessageA(p->hwnd,0xf1,n!=0,0);                                    /* BM_SETCHECK */
    }
    else if(p->kind==AH_GUI_EDIT)SetWindowTextA(p->hwnd,value);
    else if(p->kind==AH_GUI_LIST)SendMessageA(p->hwnd,0x186,(U)n,0);
    else if(p->kind==AH_GUI_COMBO)SendMessageA(p->hwnd,0x14e,(U)n,0);
    else if(p->kind==AH_GUI_SLIDER)SendMessageA(p->hwnd,0x405,1,n);
    else if(p->kind==AH_GUI_PROGRESS)SendMessageA(p->hwnd,0x402,(U)n,0);
    else if(p->kind==AH_GUI_ICON)SendMessageA(p->hwnd,0x170,(U)LoadIconA(0,(S)n),0); /* STM_SETICON */
    setting=0;
}
static void finish(U button)
{
    gui(AH_DESK_GUI_END,button,0);
    PostQuitMessage(0);
}
static void press(U i)
{
    if(!i||!IsWindowEnabled(parts[i].hwnd))return;
    if(parts[i].flags&AH_GUI_STAYS)say_value(i,"");
    else finish(i);
}
static U with(U flag){for(U i=1;i<=part_count;++i)if(parts[i].kind==AH_GUI_BUTTON&&parts[i].flags&flag)return i;return 0;}
/* Windows leaves the keyboard with a control that was disabled, which hears nothing. */
static void keep_focus(void)
{
    static H parked;const H now=GetFocus();
    if(now&&now!=parked&&IsWindowEnabled(now))return;
    U i=with(AH_GUI_DEFAULT);
    if(!i||!IsWindowEnabled(parts[i].hwnd)){i=with(AH_GUI_CANCEL);parked=i?parts[i].hwnd:0;}else parked=0;
    if(i&&parts[i].hwnd!=now&&GetActiveWindow()==parts[0].hwnd)SetFocus(parts[i].hwnd);
}
static I __stdcall window_proc(H hwnd,U msg,U wp,I lp)
{
    if(msg==WAKE)
    {
        I again=0;
        while(gui(AH_DESK_GUI_NEXT,0,0))
        {
            const U i=in.parent,what=in.flags;
            if(!what){if(again)lay_out();keep_focus();return 1;}
            if(i>part_count)continue;
            copy(words,(char*)in.pixels,sizeof words);
            if(what==AH_GUI_SET_LABEL){SetWindowTextA(parts[i].hwnd,words);again=1;InvalidateRect(parts[i].hwnd,0,1);}
            else if(what==AH_GUI_SET_VALUE)set_value(i,words);
            else if(what==AH_GUI_SET_ENABLED)EnableWindow(parts[i].hwnd,number_of(words));
            else if(what==AH_GUI_SET_ITEMS){setting=1;fill(i);setting=0;}
        }
        PostQuitMessage(0);return 1; /* the host has closed it */
    }
    if(msg==0x114||msg==0x115)                                                /* WM_HSCROLL, WM_VSCROLL */
    {
        for(U i=1;i<=part_count;++i)if(parts[i].hwnd==(H)lp&&parts[i].kind==AH_GUI_SLIDER)
        {
            const I now=SendMessageA((H)lp,0x400,0,0);
            if(now!=parts[i].lines){parts[i].lines=now;say_number(i,now);}
        }
        return 1;
    }
    if(msg!=0x111)return 0;
    const U id=wp&0xffff,code=wp>>16;
    if(id==2){const U no=with(AH_GUI_CANCEL);if(no)press(no);else finish(0);return 1;} /* Escape and the close button */
    if(id==1){press(with(AH_GUI_DEFAULT));return 1;}
    const U i=id-FIRST;
    if(setting||i<1||i>part_count)return 0;
    const PART *p=parts+i;
    if(p->kind==AH_GUI_BUTTON&&!code)press(i);
    else if((p->kind==AH_GUI_CHECK||p->kind==AH_GUI_RADIO)&&!code)
    {
        const I on=SendMessageA(p->hwnd,0xf0,0,0);
        if(on||p->kind==AH_GUI_CHECK)say_number(i,on); /* the focus alone clicks a radio button too */
    }
    else if(p->kind==AH_GUI_EDIT&&code==0x300){GetWindowTextA(p->hwnd,words,sizeof words);say_value(i,words);}
    else if(p->kind==AH_GUI_LIST&&code==1)say_number(i,SendMessageA(p->hwnd,0x188,0,0));
    else if(p->kind==AH_GUI_LIST&&code==2)press(with(AH_GUI_DEFAULT));
    else if(p->kind==AH_GUI_COMBO&&code==1)say_number(i,SendMessageA(p->hwnd,0x147,0,0));
    else return 0;
    return 1;
}
static void make(U i)
{
    static const struct { S name;U style,extra; } how[AH_GUI_KINDS]={
        [AH_GUI_TEXT]={"STATIC",0,0},[AH_GUI_ICON]={"STATIC",3,0},[AH_GUI_LINE]={"STATIC",0x10,0},[AH_GUI_GROUP]={"BUTTON",7,0},
        [AH_GUI_BUTTON]={"BUTTON",0x10000,0},[AH_GUI_CHECK]={"BUTTON",0x10003,0},[AH_GUI_RADIO]={"BUTTON",9,0},
        [AH_GUI_EDIT]={"EDIT",0x10080,0x200},[AH_GUI_LIST]={"LISTBOX",0x210141,0x200},[AH_GUI_COMBO]={"COMBOBOX",0x210003,0},
        [AH_GUI_SLIDER]={"msctls_trackbar32",0x10001,0},[AH_GUI_PROGRESS]={"msctls_progress32",0,0}};
    PART *p=parts+i;
    if(!how[p->kind].name)return;
    U style=0x50000000u|how[p->kind].style;
    const U first=p->kind!=AH_GUI_RADIO||parts[i-1].kind!=AH_GUI_RADIO||parts[i-1].parent!=p->parent;
    if(first)style|=0x20000;                                                  /* WS_GROUP: the arrow keys stay in one group of buttons */
    if(p->kind==AH_GUI_RADIO&&first)style|=0x10000;
    if(p->kind==AH_GUI_BUTTON&&p->flags&AH_GUI_DEFAULT)style|=1;
    if(p->kind==AH_GUI_TEXT&&p->flags&AH_GUI_RIGHT)style|=2;
    if(p->kind==AH_GUI_EDIT&&p->lines>1)style=(style&~0x80u)|0x201044;        /* several lines, Enter is a new one */
    if(p->flags&AH_GUI_PASSWORD)style|=0x20;
    if(p->flags&AH_GUI_READONLY)style|=0x800;
    if(p->flags&AH_GUI_DISABLED)style|=0x8000000;
    p->hwnd=CreateWindowExA(how[p->kind].extra,how[p->kind].name,p->kind==AH_GUI_EDIT?"":words,style,0,0,10,10,parts[0].hwnd,(H)(FIRST+i),instance,0);
    SendMessageA(p->hwnd,0x30,(U)GetStockObject(17),0);
    if(p->kind==AH_GUI_EDIT)SendMessageA(p->hwnd,0xc5,1023,0);                /* EM_LIMITTEXT */
    if(p->kind==AH_GUI_LIST||p->kind==AH_GUI_COMBO)fill(i);
    if(p->kind==AH_GUI_SLIDER)
    {
        SendMessageA(p->hwnd,0x407,0,p->low);SendMessageA(p->hwnd,0x408,0,p->high); /* TBM_SETRANGEMIN and MAX */
        SendMessageA(p->hwnd,0x414,(U)((p->high-p->low)/10?(p->high-p->low)/10:1),0);
        p->lines=p->low-1;
    }
    if(p->kind==AH_GUI_PROGRESS)SendMessageA(p->hwnd,0x406,(U)p->low,p->high);
}
static void toolkit_window(U id)
{
    static const struct { U style,extra;unsigned short rest[9]; } empty={0x80c80004u,1,{0}}; /* a popup with a title bar without an icon, grey */
    window_id=id;
    if(!gui(AH_DESK_GUI_PART,0,0))return;
    const U flags=in.flags,count=in.id<PARTS?in.id:PARTS;const H owner=IsWindow((H)in.hwnd)?(H)in.hwnd:0;
    parts[0].kind=AH_GUI_WINDOW;parts[0].wide=in.w;parts[0].parent=~0u;
    copy(words,(char*)in.pixels,sizeof words);
    InitCommonControls();
    const H window=parts[0].hwnd=CreateDialogIndirectParamA(instance,&empty,owner,window_proc,0);
    if(!window){gui(AH_DESK_GUI_END,0,0);return;}
    SetWindowTextA(window,words);
    for(U i=1;i<=count&&gui(AH_DESK_GUI_PART,i,0);++i)
    {
        PART *p=parts+i;
        p->kind=in.id;p->parent=(U)in.hwnd;p->flags=in.flags;p->low=in.x;p->high=in.y;p->wide=in.w;p->lines=in.h;
        static char value[260];copy(value,in.text,sizeof value);
        copy(words,(char*)in.pixels,sizeof words);
        part_count=i;make(i);
        if(p->kind==AH_GUI_EDIT)set_value(i,words);
        else if(value[0])set_value(i,value);
    }
    lay_out();
    memset(&in,0,sizeof in);in.op=AH_DESK_GUI_OPENED;in.id=id;in.hwnd=(U)window;
    if(!exchange(&in)){DestroyWindow(window);return;}
    if(flags&AH_GUI_QUIET){SetWindowPos(window,(H)~0u,0,0,0,0,0x53);MessageBeep(0x20);} /* shown in front of all, but what is being typed goes on elsewhere */
    else
    {
        ShowWindow(window,5);SetForegroundWindow(window);
        H first=GetNextDlgTabItem(window,0,0);
        if(first)SendMessageA(window,0x28,(U)first,1);                        /* WM_NEXTDLGCTL */
    }
    PostMessageA(window,WAKE,0,0);
    MSG m;while(GetMessageA(&m,0,0,0)>0)if(!IsDialogMessageA(window,&m)){TranslateMessage(&m);DispatchMessageA(&m);}
    DestroyWindow(window);
}
