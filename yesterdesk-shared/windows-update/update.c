/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YDESKU.DLL, the control behind the pages of Windows Update: the class, the
   interface and the calls of the Wuv3is control that version 3.1 of the site
   used, so that its pages and any others work with it. It only carries the
   calls: the answers come from server, over the
   connection the pages come by (WINDOWS-UPDATE.md). */
#include "guest_win32.h" /* of yesterdesk-9x/tools/host_devices */
#define HOST "windowsupdate.microsoft.com"
#define SITE_ADDRESS 0x0402000au /* 10.0.2.4 in network order: HostNet::UpdateSite */
typedef unsigned short W;typedef unsigned char B;
typedef struct {U a;W b,c;B d[8];} GUID;
typedef struct {W type,pad[3];union {I number;void *pointer;W *text;short flag;};U high;} VARIANT;
typedef struct {VARIANT *values;I *named;U count,names;} PARAMETERS;
typedef struct {U count;I lower;} BOUND;
typedef struct {W family,port;U address;B zero[8];} ADDRESS;
typedef struct {U count;U socket;} SET;
typedef struct {I seconds,micro;} TIME;
#define API(dll,ret,name,args) __declspec(dllimport) ret __stdcall name args
API(KERNEL32,void*,HeapAlloc,(H,U,U));
API(KERNEL32,void*,HeapReAlloc,(H,U,void*,U));
API(KERNEL32,I,HeapFree,(H,U,void*));
API(KERNEL32,H,GetProcessHeap,(void));
API(KERNEL32,void,Sleep,(U));
API(USER32,H,GetActiveWindow,(void));
API(USER32,I,ExitWindowsEx,(U,U));
API(USER32,I,DialogBoxParamA,(H,S,H,void*,I));
API(USER32,I,EndDialog,(H,I));
API(USER32,I,SetWindowLongA,(H,I,I));
API(KERNEL32,H,GetModuleHandleA,(S));
API(OLEAUT32,W*,SysAllocString,(const W*));
API(OLEAUT32,void,SysFreeString,(W*));
API(OLEAUT32,I,VariantClear,(VARIANT*));
API(OLEAUT32,I,VariantChangeType,(VARIANT*,VARIANT*,W,W));
API(OLEAUT32,void*,SafeArrayCreate,(W,U,BOUND*));
API(OLEAUT32,I,SafeArrayPutElement,(void*,I*,void*));
API(OLEAUT32,I,SafeArrayGetElement,(void*,I*,void*));
API(OLEAUT32,I,SafeArrayGetUBound,(void*,U,I*));
API(OLEAUT32,U,SafeArrayGetDim,(void*));
API(WSOCK32,I,WSAStartup,(U,void*));
API(WSOCK32,U,socket,(I,I,I));
API(WSOCK32,I,connect,(U,const void*,I));
API(WSOCK32,I,send,(U,const void*,I,I));
API(WSOCK32,I,recv,(U,void*,I,I));
API(WSOCK32,I,select,(I,void*,void*,void*,void*));
API(WSOCK32,I,closesocket,(U));
enum {FAILED=(I)0x80004005,NO_INTERFACE=(I)0x80004002,NOT_IMPLEMENTED=(I)0x80004001,NO_MEMBER=(I)0x80020006,DENIED=(I)0x80070005,NO_MEMORY=(I)0x8007000e};
static H module;static I objects;
static const GUID unknown={0,0,0,{0xc0,0,0,0,0,0,0,0x46}},dispatch={0x20400,0,0,{0xc0,0,0,0,0,0,0,0x46}},factory={1,0,0,{0xc0,0,0,0,0,0,0,0x46}},
    safety={0xcb5bdc81,0x93c1,0x11cf,{0x8f,0x20,0,0x80,0x5f,0x2c,0xd0,0x64}},with_site={0xfc4801a3,0x2ba9,0x11cf,{0xa2,0x29,0,0xaa,0,0x3d,0x73,0x52}},
    provider={0x6d5140c1,0x7436,0x11ce,{0x80,0x34,0,0xaa,0,0x60,0x09,0xfa}},browser_service={0x2df05,0,0,{0xc0,0,0,0,0,0,0,0x46}},
    browser={0xd30c1661,0xcdaf,0x11d0,{0x8a,0x3e,0,0xc0,0x4f,0xc9,0xe2,0x6e}};
/* ICV3 by the numbers of its type library, and what WU Restored's own control adds. */
static const struct {I id;S name;} calls[]={{1,"GetCatalog"},{2,"ChangeItemState"},{3,"InstallSelectedItems"},{5,"GetInstallMetrics"},{6,"GetEula"},{7,"GetInstallHistory"},
    {8,"GetDependencyList"},{9,"GetCatalogItem"},{10,"RemoveSelectedItems"},{11,"IsCatalogAvailable"},{12,"FinalizeInstall"},{13,"SetStrings"},{14,"IsWinUpdDisabled"},{14,"IsDisabled"}, /* of WUPDINFO.DLL, which Windows 98 has itself */
    {15,"GetCatalogHTML"},{16,"IsReady"},{17,"FixCompatRollbackKey"},{18,"GetContentURL"},{19,"GetReadThisPage"},{20,"GetPrintAllPage"},
    {101,"CheckForWUOriginalInventories"},{102,"BackupOriginalWUInventories"}};
typedef struct {void **dispatch,**safety,**site;I references;void *page;} CONTROL;
/* A method of another object, by its place, with none to three pointers. */
#define SLOT(object,index,...) ((I (__stdcall*)(void*,##__VA_ARGS__))(*(void***)(object))[index])
#define CALL(object,index) SLOT(object,index)(object)
#define CALL1(object,index,a) SLOT(object,index,void*)(object,a)
#define CALL2(object,index,a,b) SLOT(object,index,const void*,void*)(object,a,b)
#define CALL3(object,index,a,b,c) SLOT(object,index,const void*,const void*,void*)(object,a,b,c)

void *memset(void *to,I value,U count){B *p=to;while(count--)*p++=(B)value;return to;}
void *memcpy(void *to,const void *from,U count){B *p=to;const B *q=from;while(count--)*p++=*q++;return to;}
static I equal(const GUID *a,const GUID *b){const U *x=(const U*)a,*y=(const U*)b;return x[0]==y[0]&&x[1]==y[1]&&x[2]==y[2]&&x[3]==y[3];}

/* What goes to the helper and comes back: texts in UTF-16, each ended by a zero. */
typedef struct {B *data;U used,room;} BYTES;
static I put(BYTES *b,const void *data,U count)
{
    if(b->used+count>b->room)
    {
        const U room=(b->used+count)*2+1024;
        B *grown=b->data?HeapReAlloc(GetProcessHeap(),0,b->data,room):HeapAlloc(GetProcessHeap(),0,room);
        if(!grown)return 0;
        b->data=grown;b->room=room;
    }
    memcpy(b->data+b->used,data,count);b->used+=count;return 1;
}
static void put_text(BYTES *b,S text){W c;do{c=(B)*text;put(b,&c,2);}while(*text++);}
static void put_wide(BYTES *b,const W *text){U n=0;while(text&&text[n])++n;const W end=0;put(b,text,n*2);put(b,&end,2);}
static void put_variant(BYTES *b,VARIANT *value)
{
    VARIANT text={0};
    if(value->type==0x400c)value=value->pointer;
    if(value->type&0x2000) /* the texts of SetStrings */
    {
        void *array=value->type&0x4000?*(void**)value->pointer:value->pointer;I last=-1;
        if((value->type&0xfff)!=12||!array||SafeArrayGetDim(array)!=1||SafeArrayGetUBound(array,1,&last))return;
        for(I i=0;i<=last;++i)
        {
            VARIANT item={0};
            if(!SafeArrayGetElement(array,&i,&item)&&item.type<0x2000)put_variant(b,&item);
            VariantClear(&item);
        }
        return;
    }
    if(!VariantChangeType(&text,value,0,8))put_wide(b,text.text);else put_text(b,"");
    VariantClear(&text);
}
#ifdef YESTERDESK_NT /* update-site.c of yesterdesk-nt/session */
U update_connection(void);
I update_class(const GUID *type,const GUID *id,void **out);
void update_loaded(H module);
#else
static U update_connection(void)
{
    static I started;B data[400];if(!started&&WSAStartup(0x101,data))return ~0u;
    started=1;
    const U s=socket(2,1,0);const ADDRESS to={2,0x5000,SITE_ADDRESS,{0}};
    if(s==~0u||!connect(s,&to,sizeof to))return s;
    closesocket(s);return ~0u;
}
#endif
static void free_bytes(BYTES *b){if(b->data)HeapFree(GetProcessHeap(),0,b->data);b->data=0;}
/* Asks and waits; what is on the screen is still painted in the meantime. */
static I exchange(const BYTES *ask,BYTES *answer)
{
    char head[256];U n=0;B part[2048];I got=0,sent=0;
    for(S p="POST /yesterdesk-control HTTP/1.0\r\nHost: " HOST "\r\nX-Yesterdesk-Control: 1\r\nContent-Length: ";*p;++p)head[n++]=*p;
    char digits[12];U d=0,size=ask->used;do digits[d++]=(char)('0'+size%10);while(size/=10);
    while(d)head[n++]=digits[--d];
    for(S p="\r\n\r\n";*p;++p)head[n++]=*p;
    const U s=update_connection();if(s==~0u)return 0;
    if(send(s,head,(I)n,0)==(I)n)
        for(;sent<(I)ask->used;sent+=got)if((got=send(s,ask->data+sent,(I)ask->used-sent,0))<=0)break;
    if(sent==(I)ask->used)for(;;)
    {
        SET set={1,s};const TIME wait={0,50000};MSG m;
        const I ready=select(0,&set,0,0,(void*)&wait);
        if(ready<0)break;
        if(!ready){while(PeekMessageA(&m,0,15,15,1))DispatchMessageA(&m);continue;}
        if((got=recv(s,part,sizeof part,0))<=0)break;
        if(!put(answer,part,(U)got))break;
    }
    closesocket(s);
    /* past the head, whose first line ends in "200 OK" */
    U at=0;while(at+4<=answer->used&&!(answer->data[at]==13&&answer->data[at+1]==10&&answer->data[at+2]==13))++at;
    if(at+4>answer->used||answer->data[9]!='2')return 0;
    const W end=0;
    answer->used-=at+4;for(U i=0;i<answer->used;++i)answer->data[i]=answer->data[at+4+i];
    return put(answer,&end,2)&&put(answer,&end,2);
}
static const W *next(BYTES *b,U *at)
{
    static const W none[1]={0};
    if(*at+2>b->used)return none;
    const W *text=(const W*)(b->data+*at);
    while(*at+2<=b->used&&*(const W*)(b->data+*at))*at+=2;
    *at+=2;return text;
}
static I number(const W *text){I value=0,minus=*text=='-';if(minus)++text;while(*text>='0'&&*text<='9')value=(I)((U)value*10+(U)(*text++-'0'));return minus?-value:value;}
static void narrow(const W *text,char *to,I size){if(!WideCharToMultiByte(0,0,text,-1,to,size,0,0))*to=0;to[size-1]=0;}
/* The first letter tells what an answer is: Empty, a Boolean, a Text, a Number,
   a List, a table (rows and columns first), or the error eXception. */
static I result(BYTES *b,VARIANT *out)
{
    U at=0;const W *head=next(b,&at);const W kind=*head++;
    VARIANT value={0};
    if(kind=='X')return number(head);
    if(kind=='B'){value.type=11;value.flag=*head=='1'?-1:0;}
    else if(kind=='T'){value.type=8;value.text=SysAllocString(head);}
    else if(kind=='N'){value.type=3;value.number=number(head);}
    else if(kind=='L'||kind=='A')
    {
        BOUND size[2]={{(U)number(head),0},{1,0}};
        if(kind=='A')size[1].count=(U)number(next(b,&at));
        value.type=0x200c;value.pointer=SafeArrayCreate(12,kind=='A'?2:1,size);
        if(!value.pointer)return NO_MEMORY;
        for(I row=0;row<(I)size[0].count;++row)for(I column=0;column<(I)size[1].count;++column)
        {
            const W *text=next(b,&at);I where[2]={row,column};VARIANT item={0};
            if(*text=='N'){item.type=3;item.number=number(text+1);}else{item.type=8;item.text=SysAllocString(*text?text+1:text);}
            SafeArrayPutElement(value.pointer,where,&item);VariantClear(&item);
        }
    }
    else if(kind!='E')return FAILED;
    if(out)*out=value;else VariantClear(&value);
    return 0;
}

/* The window over a running installation, laid out as the original's (its dialog
   102, in units of MS Sans Serif 8). Internet Explorer waits, but paints. */
static I ask_simple(S name,BYTES *answer){BYTES ask={0};put_text(&ask,name);answer->used=0;const I ok=exchange(&ask,answer);free_bytes(&ask);return ok;}
static H part(H parent,S type,U style,U extra,I id,I x,I y,I width,I height)
{
    const H made=CreateWindowExA(extra,type,"",0x50000000u|style,x*6/4,y*13/8,width*6/4,height*13/8,parent,(H)id,module,0);
    SendMessageA(made,0x30,(U)GetStockObject(17),1);return made;
}
static I stopping;
static I __stdcall progress_proc(H window,U message,U w,I l)
{
    if(message==0x10||(message==0x111&&(w&0xffff)==2)){if(IsWindowEnabled(GetDlgItem(window,2)))stopping=1;return 0;} /* WM_CLOSE, Cancel and Escape */
    if(message==0x400)return 0x534b0002; /* DM_GETDEFID */
    return DefWindowProcA(window,message,w,l);
}
/* "Enter Windows Password" is the dialog of Windows itself, 13 in MPRSERV.DLL:
   30 is the name, 31 the password, 202 the text. */
typedef struct {char user[128],*typed;I size;} LOGIN;
static I __stdcall password_proc(H dialog,U message,U w,I l)
{
    static LOGIN *login;
    if(message==0x110)
    {
        const H field=GetDlgItem(dialog,31);
        login=(LOGIN*)l;
        SetWindowTextA(GetDlgItem(dialog,30),login->user);EnableWindow(GetDlgItem(dialog,30),0);
        SetWindowTextA(GetDlgItem(dialog,202),"Type your password to install the updates.");
        SetWindowLongA(field,-16,GetWindowLongA(field,-16)&~0x400); /* not in the letters of MS-DOS, which lack some */
        SetFocus(field);return 0;
    }
    if(message!=0x111||((w&0xffff)!=1&&(w&0xffff)!=2))return 0;
    if((w&0xffff)==1)GetWindowTextA(GetDlgItem(dialog,31),login->typed,login->size);
    SetWindowTextA(GetDlgItem(dialog,31),"");
    EndDialog(dialog,(w&0xffff)==1);return 1;
}
static void ask_password(H owner,const W *user,I times)
{
    char typed[256]={0};W wide[256]={0};LOGIN login={{0},typed,sizeof typed};BYTES ask={0},answer={0};
    narrow(user,login.user,sizeof login.user);
    if(times>1)MessageBoxA(owner,"The password you typed is incorrect. Please try again.","Microsoft Windows Update",0x30);
    const H windows=LoadLibraryExA("MPRSERV.DLL",0,2); /* only for its dialog */
    if(windows&&DialogBoxParamA(windows,(S)13,owner,password_proc,(I)&login)==1)
    {
        MultiByteToWideChar(0,0,typed,-1,wide,256);
        put_text(&ask,"Password");put_wide(&ask,wide);exchange(&ask,&answer);
        memset(ask.data,0,ask.used);
    }
    else ask_simple("Cancel",&answer);
    memset(typed,0,sizeof typed);memset(wide,0,sizeof wide);
    if(windows)FreeLibrary(windows);
    free_bytes(&ask);free_bytes(&answer);
}
static void follow(void)
{
    enum {TEXTS=8};
    BYTES answer={0};char text[256],before[TEXTS][256]={{0}};I asked=0;
    RECT r={0,0,212*6/4,140*13/8};
    const H owner=GetActiveWindow();
    InitCommonControls();stopping=0;
    CLASS c={0,progress_proc,0,0,module,0,LoadCursorA(0,(S)32512),(H)16,0,"YesterdeskUpdate"};RegisterClassA(&c);
    AdjustWindowRectEx(&r,0x80c80000u,0,0x101);
    const I width=r.right-r.left,height=r.bottom-r.top;
    const H window=CreateWindowExA(0x101,"YesterdeskUpdate","",0x80c80000u,(GetSystemMetrics(0)-width)/2,(GetSystemMetrics(1)-height)/2,width,height,owner,0,module,0);
    const H film=part(window,"SysAnimate32",2,0,1004,11,3,189,35);
    /* in the order of the answer to Progress */
    const H lines[TEXTS]={part(window,"STATIC",0,0,1003,11,59,112,8),part(window,"STATIC",0,0,1007,11,81,94,8),part(window,"STATIC",0,0,1005,11,96,83,8),
        part(window,"BUTTON",0x10000,0,2,83,121,44,14),window,part(window,"STATIC",0x4080,0,1002,11,44,192,8), /* one line, with "..." */
        part(window,"STATIC",2,0,1008,121,59,82,8),part(window,"STATIC",2,0,1006,107,81,96,8)};
    const H bars[2]={part(window,"msctls_progress32",0,0,1000,11,69,192,9),part(window,"msctls_progress32",0,0,1001,11,106,192,9)};
    /* The papers that fly into the folder are 161 in the original and in SHELL32. */
    SendMessageA(film,0x464,(U)GetModuleHandleA("SHELL32.DLL"),161);SendMessageA(film,0x465,~0u,(I)0xffff0000);
    if(owner)EnableWindow(owner,0);
    for(I shown=0;ask_simple("Progress",&answer);)
    {
        U at=0;MSG m;
        if(*next(&answer,&at)!='L')break;
        for(U i=0;i<TEXTS;++i)
        {
            const W *line=next(&answer,&at);U same=0;
            narrow(*line?line+1:line,text,sizeof text);
            while(text[same]&&text[same]==before[i][same])++same;
            if(text[same]||before[i][same]){SetWindowTextA(lines[i],text);memcpy(before[i],text,sizeof text);}
        }
        for(U i=0;i<2;++i)SendMessageA(bars[i],0x402,(U)number(next(&answer,&at)+1),0);
        const I over=number(next(&answer,&at)+1),can_stop=number(next(&answer,&at)+1),asks=number(next(&answer,&at)+1);
        const W *user=next(&answer,&at)+1;const I times=number(next(&answer,&at)+1);
        if(over)break;
        if(IsWindowEnabled(lines[3])!=can_stop)EnableWindow(lines[3],can_stop);
        if(!shown){ShowWindow(window,5);SetFocus(lines[3]);shown=1;}
        if(asks&&times!=asked){asked=times;ask_password(window,user,times);continue;}
        for(U until=GetTickCount()+250;(I)(until-GetTickCount())>0&&!stopping;Sleep(20))
            while(PeekMessageA(&m,0,0,0,1))
            {
                if(m.message==0x12){PostQuitMessage((I)m.wparam);ask_simple("Cancel",&answer);goto done;}
                if(!IsDialogMessageA(window,&m)){TranslateMessage(&m);DispatchMessageA(&m);}
            }
        if(stopping){stopping=0;ask_simple("Cancel",&answer);}
    }
done:
    if(owner)EnableWindow(owner,1);
    DestroyWindow(window);
    if(owner)SetForegroundWindow(owner);
    free_bytes(&answer);
}
/* Only the pages of Windows Update may ask; any other page of the Internet can name this class too. */
static I trusted(CONTROL *c)
{
    void *services=0,*window=0;W *address=0;I ok=0;
    static const char start[]="http://" HOST;
    if(!c->page||CALL2(c->page,0,&provider,&services))return 0;
    if(!CALL3(services,3,&browser_service,&browser,&window)&&window)
    {
        if(!CALL1(window,30,&address)&&address) /* get_LocationURL */
        {
            U i=0;while(i<sizeof start-1&&(address[i]|(address[i]>='A'&&address[i]<='Z'?32:0))==(B)start[i])++i;
            ok=i==sizeof start-1&&(address[i]=='/'||!address[i]);
            SysFreeString(address);
        }
        CALL(window,2);
    }
    CALL(services,2);
    return ok;
}

static I __stdcall query(CONTROL *c,const GUID *id,void **out)
{
    *out=equal(id,&unknown)||equal(id,&dispatch)?(void*)&c->dispatch:equal(id,&safety)?(void*)&c->safety:equal(id,&with_site)?(void*)&c->site:0;
    if(!*out)return NO_INTERFACE;
    ++c->references;return 0;
}
static I __stdcall add(CONTROL *c){return ++c->references;}
static I __stdcall release(CONTROL *c)
{
    if(--c->references)return c->references;
    if(c->page)CALL(c->page,2);
    HeapFree(GetProcessHeap(),0,c);--objects;return 0;
}
static I __stdcall type_count(CONTROL *c,U *count){*count=0;return 0;}
static I __stdcall type_info(CONTROL *c,U index,U language,void **out){*out=0;return NOT_IMPLEMENTED;}
static I __stdcall names(CONTROL *c,const GUID *id,W **name,U count,U language,I *ids)
{
    for(U i=0;i<count;++i)ids[i]=-1;
    for(U i=0;count&&i<sizeof calls/sizeof *calls;++i)
    {
        U n=0;while(calls[i].name[n]&&(name[0][n]|32)==(calls[i].name[n]|32))++n;
        if(!calls[i].name[n]&&!name[0][n]){ids[0]=calls[i].id;return count==1?0:NO_MEMBER;}
    }
    return NO_MEMBER;
}
static I __stdcall invoke(CONTROL *c,I id,const GUID *none,U language,W flags,PARAMETERS *p,VARIANT *out,void *exception,U *wrong)
{
    U i=0;while(i<sizeof calls/sizeof *calls&&calls[i].id!=id)++i;
    if(i==sizeof calls/sizeof *calls||!(flags&3))return NO_MEMBER;
    if(!trusted(c))return DENIED;
    BYTES ask={0},answer={0};
    put_text(&ask,calls[i].name);
    for(U n=p->count;n--;)put_variant(&ask,p->values+n);
    I error=exchange(&ask,&answer)?0:FAILED;
    if(!error&&id==3){follow();if(!ask_simple("InstallResults",&answer))error=FAILED;}
    if(!error&&id==12&&*(W*)answer.data=='L') /* the title and the question of a restart */
    {
        char title[128],text[400];U at=0;next(&answer,&at);
        narrow(next(&answer,&at)+1,title,sizeof title);narrow(next(&answer,&at)+1,text,sizeof text);
        if(MessageBoxA(GetActiveWindow(),text,title,0x24)==6)ExitWindowsEx(2,0);
        if(out)out->type=0;
    }
    else if(!error)error=result(&answer,out);
    free_bytes(&ask);free_bytes(&answer);
    return error;
}
#define THUNKS(name,member) \
    static CONTROL *name(void *p){return (CONTROL*)((char*)p-__builtin_offsetof(CONTROL,member));} \
    static I __stdcall name##_query(void *p,const GUID *id,void **out){return query(name(p),id,out);} \
    static I __stdcall name##_add(void *p){return add(name(p));} \
    static I __stdcall name##_release(void *p){return release(name(p));}
THUNKS(of_safety,safety)
THUNKS(of_site,site)
static I __stdcall get_safety(void *p,const GUID *id,U *supported,U *enabled){*supported=*enabled=3;return 0;}
static I __stdcall set_safety(void *p,const GUID *id,U mask,U enabled){return 0;}
static I __stdcall set_site(void *p,void *page)
{
    CONTROL *c=of_site(p);
    if(page)CALL(page,1);
    if(c->page)CALL(c->page,2);
    c->page=page;return 0;
}
static I __stdcall get_site(void *p,const GUID *id,void **out){CONTROL *c=of_site(p);*out=0;return c->page?CALL2(c->page,0,id,out):FAILED;}
static void *dispatch_calls[]={query,add,release,type_count,type_info,names,invoke},
    *safety_calls[]={of_safety_query,of_safety_add,of_safety_release,get_safety,set_safety},
    *site_calls[]={of_site_query,of_site_add,of_site_release,set_site,get_site};
static I __stdcall factory_query(void *p,const GUID *id,void **out){const I ok=equal(id,&unknown)||equal(id,&factory);*out=ok?p:0;return ok?0:NO_INTERFACE;}
static I __stdcall factory_count(void *p){return 2;}
static I __stdcall create(void *p,void *outer,const GUID *id,void **out)
{
    *out=0;if(outer)return (I)0x80040110;
    CONTROL *c=HeapAlloc(GetProcessHeap(),8,sizeof *c);if(!c)return NO_MEMORY;
    c->dispatch=dispatch_calls;c->safety=safety_calls;c->site=site_calls;c->references=1;++objects;
    const I error=query(c,id,out);release(c);return error;
}
static I __stdcall lock(void *p,I on){objects+=on?1:-1;return 0;}
static void *factory_calls[]={factory_query,factory_count,factory_count,create,lock},**the_factory=factory_calls;
I __stdcall DllGetClassObject(const GUID *type,const GUID *id,void **out)
{
#ifdef YESTERDESK_NT
    const I error=update_class(type,id,out);if(error!=1)return error;
#endif
    return factory_query(&the_factory,id,out);
}
I __stdcall DllCanUnloadNow(void){return objects!=0;}
I __stdcall DllMain(H instance,U reason,void *reserved)
{
    if(reason==1)module=instance;
#ifdef YESTERDESK_NT
    if(reason==1)update_loaded(instance);
#endif
    return 1;
}
