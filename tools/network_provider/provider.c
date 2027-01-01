/* SPDX-License-Identifier: GPL-2.0-or-later */
/* NEO98NP.DLL, the network provider of Neo98.

   MPR.DLL loads the providers that the registry names and asks them for
   everything about the network: the Network Neighborhood, Map Network Drive,
   \\SERVER in the Run dialog, passwords. This one asks the host through the
   device \\.\NEO98NET (src/network_shares.h); the host speaks SMB with the
   servers. An answer is polled for, so Windows goes on while a server takes
   its time.

   The functions of a provider of Windows 95 and 98 have numbers, not names:
   MPR looks them up by ordinal, except NPGetCaps. */
#include "../../src/network_shares_abi.h"
typedef unsigned U;typedef int I;typedef void *H;typedef const char *S;typedef unsigned short W;
typedef struct {U scope,type,display,usage;char *local,*remote,*comment,*provider;} RESOURCE;
#define API(dll,ret,name,args) __declspec(dllimport) ret __stdcall name args
API(KERNEL32,H,CreateFileA,(S,U,U,void*,U,U,H));
API(KERNEL32,I,CloseHandle,(H));
API(KERNEL32,I,DeviceIoControl,(H,U,void*,U,void*,U,U*,void*));
API(KERNEL32,U,GetLastError,(void));
API(KERNEL32,void,Sleep,(U));
API(KERNEL32,H,LocalAlloc,(U,U));
API(KERNEL32,H,LocalFree,(H));
API(USER32,H,LoadCursorA,(H,S));
API(USER32,H,SetCursor,(H));
API(USER32,I,DialogBoxIndirectParamA,(H,const void*,H,void*,I));
API(USER32,I,EndDialog,(H,I));
API(USER32,H,GetDlgItem,(H,I));
API(USER32,U,GetDlgItemTextA,(H,I,char*,I));
API(USER32,I,SetDlgItemTextA,(H,I,S));
API(USER32,I,SendDlgItemMessageA,(H,I,U,U,I));
API(USER32,U,IsDlgButtonChecked,(H,I));
API(USER32,H,SetFocus,(H));
API(USER32,I,GetWindowRect,(H,void*));
API(USER32,I,GetSystemMetrics,(I));
API(USER32,I,SetWindowPos,(H,H,I,I,I,I,U));
API(USER32,I,SetForegroundWindow,(H));
API(ADVAPI32,I,RegOpenKeyExA,(H,S,U,U,H*));
API(ADVAPI32,I,RegQueryValueExA,(H,S,U*,U*,void*,U*));
API(ADVAPI32,I,RegCloseKey,(H));
API(MPR,U,WNetCachePassword,(S,U,S,U,U,U));
API(MPR,U,WNetGetCachedPassword,(S,U,char*,W*,U));
API(MPR,U,WNetRemoveCachedPassword,(S,U,U));
#undef API
#define NP U __stdcall
enum { ACCESS_DENIED=5, NOT_SUPPORTED=50, BAD_NETPATH=53, BAD_DEV_TYPE=66, BAD_NET_NAME=67, INVALID_PASSWORD=86, INVALID_PARAMETER=87,
       MORE_DATA=234, NO_MORE_ITEMS=259, BAD_DEVICE=1200, CANCELLED=1223, NOT_AUTHENTICATED=1244, LOGON_FAILURE=1326, NOT_CONNECTED=2250 };
enum { SCOPE_CONNECTED=1, SCOPE_GLOBAL=2, SCOPE_CONTEXT=5 };
enum { DISPLAY_DOMAIN=1, DISPLAY_SERVER=2, DISPLAY_SHARE=3, DISPLAY_NETWORK=6 };
enum { CONNECTABLE=1, CONTAINER=2 };
enum { INTERACTIVE=8, PROMPT=16, LOCAL_NAME_LESS=0x40 };
static const char network[]="Microsoft Network";
static H instance;

/* The compiler makes calls of these out of plain loops and assignments. */
void *memset(void *p,I c,unsigned n){unsigned char *b=p;while(n--)*b++=(unsigned char)c;return p;}
void *memcpy(void *p,const void *q,unsigned n){unsigned char *b=p;const unsigned char *s=q;while(n--)*b++=*s++;return p;}
static U length(S s){U n=0;while(s&&s[n])++n;return n;}
/* As much of the text as fits, with its end; the length of what is there. */
static U copy(char *to,U room,S from){U n=0;while(from&&from[n]&&n+1<room){to[n]=from[n];++n;}to[n]=0;return n;}
static void wipe(void *p,U n){volatile unsigned char *b=p;while(n--)*b++=0;}
static U answer(char *to,U *room,S text)
{
    const U n=length(text)+1;
    if(!room)return INVALID_PARAMETER;
    if(!to||*room<n){*room=n;return MORE_DATA;}
    memcpy(to,text,n);return 0;
}

/* One question to the host, and its answer. */
static U ask(NS_Request *request,NS_Answer *out)
{
    U ticket=0,done=0,error=0,nap=5;
    H bridge=CreateFileA("\\\\.\\NEO98NET",0xc0000000u,3,0,3,0,0),before=0;
    if(bridge==(H)-1)return 1222; /* ERROR_NO_NETWORK */
    request->version=NS_VERSION;
    if(!DeviceIoControl(bridge,NS_IOCTL_BEGIN,request,sizeof *request,&ticket,4,&done,0)){error=GetLastError();CloseHandle(bridge);return error?error:59;}
    before=SetCursor(LoadCursorA(0,(S)32514)); /* IDC_WAIT */
    for(;;)
    {
        if(DeviceIoControl(bridge,NS_IOCTL_RESULT,&ticket,4,out,sizeof *out,&done,0)){error=out->error;break;}
        error=GetLastError();
        if(error!=NS_PENDING)break;
        Sleep(nap);if(nap<40)nap+=5;
    }
    SetCursor(before);CloseHandle(bridge);return error;
}
/* The same without a list in the answer. */
static U tell(NS_Request *request)
{
    NS_Answer *out=LocalAlloc(0x40,sizeof *out);U error;
    if(!out)return 8;
    error=ask(request,out);LocalFree(out);return error;
}
static I letter(S name){return name&&name[0]&&name[1]==':'&&!name[2]&&(name[0]|32)>='a'&&(name[0]|32)<='z'?name[0]&0xdf:0;}
/* "\\SERVER" or "\\SERVER\SHARE", with anything behind it: how many of the
   two parts there are, and what follows them. */
static U split(S remote,NS_Request *out,S *rest)
{
    U n=0;
    if(!remote||remote[0]!='\\'||remote[1]!='\\')return 0;
    remote+=2;
    while(remote[n]&&remote[n]!='\\'){if(n+1>=sizeof out->server)return 0;out->server[n]=remote[n];++n;}
    if(!n)return 0;
    out->server[n]=0;remote+=n;
    if(remote[0]!='\\'||!remote[1]){if(rest)*rest=remote[0]?remote+1:remote;out->share[0]=0;return 1;}
    ++remote;n=0;
    while(remote[n]&&remote[n]!='\\'){if(n+1>=sizeof out->share)return 0;out->share[n]=remote[n];++n;}
    if(!n)return 0;
    out->share[n]=0;if(rest)*rest=remote+n;
    return 2;
}
static void registry(S key,S name,char *out,U room)
{
    H h=0;U type=0,size=room-1;
    out[0]=0;
    if(RegOpenKeyExA((H)0x80000002u,key,0,0x20019,&h))return;
    if(RegQueryValueExA(h,name,0,&type,out,&size)||type!=1)out[0]=0;else out[size]=0;
    RegCloseKey(h);
}
static void workgroup(char *out,U room)
{
    registry("System\\CurrentControlSet\\Services\\VxD\\VNETSUP","Workgroup",out,room);
    if(!out[0])copy(out,room,"WORKGROUP");
}
static void whoami(char *out,U room){registry("Network\\Logon","username",out,room);}

/* ---- Who are you? ---------------------------------------------------------
   A server of today knows people by name and password, so the dialog asks for
   both; the one of Windows 98 asks for the password alone. */
typedef struct { S resource,problem;char *user,*password;U save,tried; } LOGIN;
enum { ID_PROBLEM=100, ID_RESOURCE, ID_USER, ID_PASSWORD, ID_SAVE };
static W *text(W *p,S s){do *p++=(unsigned char)*s;while(*s++);return p;}
static W *item(W *p,U style,I x,I y,I w,I h,U id,U kind,S title)
{
    if((U)p&2)++p;
    *(U*)p=0x50000000u|style;p+=2;*(U*)p=0;p+=2;
    *p++=(W)x;*p++=(W)y;*p++=(W)w;*p++=(W)h;*p++=(W)id;
    *p++=0xffff;*p++=(W)kind;p=text(p,title);*p++=0;
    return p;
}
static I __stdcall dialog(H window,U message,U wide,I data)
{
    static LOGIN *login; /* one dialog at a time: it is modal in the thread that connects */
    if(message==0x110)
    {
        I box[4];
        login=(LOGIN*)data;
        SetDlgItemTextA(window,ID_PROBLEM,login->problem);SetDlgItemTextA(window,ID_RESOURCE,login->resource);SetDlgItemTextA(window,ID_USER,login->user);
        SendDlgItemMessageA(window,ID_USER,0xc5,126,0);SendDlgItemMessageA(window,ID_PASSWORD,0xc5,126,0);
        if(GetWindowRect(window,box))
            SetWindowPos(window,0,(GetSystemMetrics(0)-box[2]+box[0])/2,(GetSystemMetrics(1)-box[3]+box[1])/3,0,0,5);
        SetForegroundWindow(window);
        /* The name of the logon to Windows is a proposal, one that was tried is not. */
        SendDlgItemMessageA(window,ID_USER,0xb1,0,-1);
        SetFocus(GetDlgItem(window,login->tried?ID_PASSWORD:ID_USER));
        return 0;
    }
    if(message!=0x111)return 0;
    if((wide&0xffff)==1)
    {
        GetDlgItemTextA(window,ID_USER,login->user,128);GetDlgItemTextA(window,ID_PASSWORD,login->password,128);
        login->save=IsDlgButtonChecked(window,ID_SAVE);EndDialog(window,1);return 1;
    }
    if((wide&0xffff)==2){EndDialog(window,0);return 1;}
    return 0;
}
static I question(H owner,LOGIN *login)
{
    W *memory=LocalAlloc(0x40,2048),*p=memory;I result;
    if(!memory)return 0;
    /* A modal frame with a caption, in the font of the dialogs of Windows. */
    *(U*)p=0x80c800c0u;p+=2;*(U*)p=0;p+=2;*p++=9;*p++=0;*p++=0;*p++=230;*p++=103;*p++=0;*p++=0;p=text(p,"Enter Network Password");*p++=8;p=text(p,"MS Sans Serif");
    p=item(p,0x20000,7,7,154,18,ID_PROBLEM,0x82,"");
    p=item(p,0,7,30,45,8,0xffff,0x82,"Resource:");
    p=item(p,0x80,55,30,168,8,ID_RESOURCE,0x82,"");
    p=item(p,0,7,47,45,8,0xffff,0x82,"&User name:");
    p=item(p,0x810080,55,45,106,12,ID_USER,0x81,"");
    p=item(p,0,7,64,45,8,0xffff,0x82,"&Password:");
    p=item(p,0x8100a0,55,62,106,12,ID_PASSWORD,0x81,"");
    p=item(p,0x10003,7,86,170,10,ID_SAVE,0x80,"&Save this password in your password list");
    p=item(p,0x10001,173,7,50,14,1,0x80,"OK");
    memory[4]=10;
    item(p,0x10000,173,24,50,14,2,0x80,"Cancel");
    result=DialogBoxIndirectParamA(instance,memory,owner,(void*)dialog,(I)login);
    LocalFree(memory);return result==1;
}
static I refused(U error){return error==ACCESS_DENIED||error==INVALID_PASSWORD||error==LOGON_FAILURE;}
/* The password list keeps "NAME\0PASSWORD" for "\\SERVER". */
enum { LIST_TYPE=4 };
static U connect(H owner,NS_Request *request,S user,S password,U flags)
{
    char resource[72],kept[260];LOGIN login;U error,n;W size=sizeof kept;
    request->operation=request->share[0]?NS_CONNECT:NS_SHARES;
    request->flags=0;
    n=copy(resource,sizeof resource,"\\\\");copy(resource+n,sizeof resource-n,request->server);
    for(n=0;resource[n];++n)if(resource[n]>='a'&&resource[n]<='z')resource[n]-=32;
    if(user&&*user)copy(request->user,sizeof request->user,user);
    if(password&&*password)
    {
        if(!request->user[0])whoami(request->user,sizeof request->user);
        copy(request->password,sizeof request->password,password);request->flags=NS_LOGIN;
    }
    error=flags&PROMPT?LOGON_FAILURE:tell(request);
    if(!refused(error))goto done;
    /* Windows names the user alone when it brings back a drive at the logon. */
    if(!(flags&PROMPT)&&!request->flags&&!WNetGetCachedPassword(resource,n,kept,&size,LIST_TYPE)&&size>1&&size<=sizeof kept)
    {
        U at=0;
        kept[size-1]=0;
        while(at<size&&kept[at])++at;
        copy(request->user,sizeof request->user,kept);
        copy(request->password,sizeof request->password,at+1<size?kept+at+1:"");
        request->flags=NS_LOGIN;error=tell(request);
    }
    if(!request->user[0])whoami(request->user,sizeof request->user);
    login.resource=resource;login.user=request->user;login.password=request->password;login.save=0;login.tried=request->flags;
    login.problem="Type your user name and password for this computer.";
    if(request->flags)login.problem="The user name or the password is not correct. Type them again.";
    while(refused(error)&&flags&INTERACTIVE)
    {
        wipe(request->password,sizeof request->password);
        if(!question(owner,&login)){error=CANCELLED;break;}
        request->flags=NS_LOGIN;login.tried=1;
        error=tell(request);
        if(!error&&login.save)
        {
            U a=copy(kept,128,request->user)+1,b=copy(kept+a,128,request->password)+1;
            WNetCachePassword(resource,n,kept,a+b,LIST_TYPE,0);
        }
        login.problem=error==ACCESS_DENIED?"This user may not open the folder. Type another user name and password."
                                          :"The user name or the password is not correct. Type them again.";
    }
done:
    wipe(kept,sizeof kept);wipe(request->password,sizeof request->password);
    return error;
}

/* ---- The functions of a provider ------------------------------------------ */
I __stdcall DllMain(H module,U reason,void *reserved){(void)reserved;if(reason==1)instance=module;return 1;}
NP NPGetCaps(U index)
{
    switch(index)
    {
    case 1:return 0x40001;   /* the version of this interface */
    case 2:return 0x20000;   /* a LAN Manager network */
    case 3:return 0x10000;   /* our version */
    case 4:return 1;         /* user: the name of the user */
    case 6:return 0xf;       /* connection: add, cancel, get, and with a window */
    case 8:return 0x980;     /* dialogs: names for display, information about a resource */
    case 11:return 7;        /* enumeration: the network, the connections, the neighbourhood */
    case 12:return 1;        /* started */
    case 14:return 0x36;
    }
    return 0;
}
NP NPGetConnection(S local,char *remote,U *room)
{
    NS_Request request;NS_Answer *out;U error,i;const I drive=letter(local);
    if(!drive)return local&&*local?NOT_CONNECTED:BAD_DEVICE;
    if(!(out=LocalAlloc(0x40,sizeof *out)))return 8;
    memset(&request,0,sizeof request);request.operation=NS_CONNECTIONS;
    error=ask(&request,out);
    if(!error)
    {
        error=NOT_CONNECTED;
        for(i=0;i<out->count;++i)if(out->item[i].letter==(U)drive)error=answer(remote,room,out->item[i].name);
    }
    LocalFree(out);return error;
}
NP NPGetUser(S name,char *user,U *room)
{
    NS_Request request;NS_Answer *out;U error,i,j;const I drive=letter(name);char me[128];
    if(!name||!*name){whoami(me,sizeof me);return answer(user,room,me);}
    if(!(out=LocalAlloc(0x40,sizeof *out)))return 8;
    memset(&request,0,sizeof request);request.operation=NS_CONNECTIONS;
    error=ask(&request,out);
    if(!error)
    {
        error=NOT_CONNECTED;
        for(i=0;i<out->count&&error==NOT_CONNECTED;++i)
        {
            for(j=0;name[j]&&(name[j]|32)==(out->item[i].name[j]|32);)++j;
            if((drive&&out->item[i].letter==(U)drive)||(!name[j]&&!out->item[i].name[j]))error=answer(user,room,out->item[i].comment);
        }
    }
    LocalFree(out);return error;
}
NP NPAddConnection(H owner,RESOURCE *resource,S password,S user,U flags,char *access,U *room,U *result)
{
    NS_Request request;U parts,error;S rest=0;
    if(!resource||!resource->remote)return BAD_NET_NAME;
    memset(&request,0,sizeof request);
    if(!(parts=split(resource->remote,&request,&rest)))return BAD_NET_NAME;
    if(resource->local&&*resource->local)
    {
        if(!(request.letter=(U)letter(resource->local)))return resource->type==2?BAD_DEV_TYPE:BAD_DEVICE;
        if(parts<2)return BAD_NET_NAME;
    }
    error=connect(owner,&request,user,password,flags);
    if(error)return error;
    if(result)*result=request.letter?0:LOCAL_NAME_LESS;
    if(access&&room){error=answer(access,room,request.letter?resource->local:resource->remote);if(error)return error;}
    return 0;
}
NP NPCancelConnection(S name,I force,U flags)
{
    NS_Request request;(void)flags;
    memset(&request,0,sizeof request);
    if(!(request.letter=(U)letter(name))&&split(name,&request,0)!=2)return NOT_CONNECTED;
    request.operation=NS_DISCONNECT;request.flags=force?NS_FORCE:0;
    return tell(&request);
}
/* What an enumeration goes through: the network, its one group, the
   computers, the folders of one of them, or the connections. */
enum { NOTHING, NETWORK, GROUP, COMPUTERS, FOLDERS, CONNECTIONS };
typedef struct { U kind,scope,type,at,count;char server[72];NS_Answer answer; } ENUM;
NP NPOpenEnum(U scope,U type,U usage,RESOURCE *resource,H *handle)
{
    NS_Request request;ENUM *e;U error=0;char group[64];(void)usage;
    if(!handle)return INVALID_PARAMETER;
    if(scope!=SCOPE_CONNECTED&&scope!=SCOPE_GLOBAL&&scope!=SCOPE_CONTEXT)return NOT_SUPPORTED;
    if(!(e=LocalAlloc(0x40,sizeof *e)))return 8;
    memset(&request,0,sizeof request);
    e->scope=scope;e->type=type;e->count=1;
    if(scope==SCOPE_CONNECTED)e->kind=CONNECTIONS;
    else if(scope==SCOPE_CONTEXT)e->kind=COMPUTERS;
    else if(!resource)e->kind=NETWORK;
    else if(!resource->remote||!*resource->remote)e->kind=GROUP;
    else if(resource->remote[0]=='\\')e->kind=split(resource->remote,&request,0)==1?FOLDERS:NOTHING;
    else
    {
        U i=0;
        workgroup(group,sizeof group);
        while(group[i]&&(group[i]|32)==(resource->remote[i]|32))++i;
        e->kind=!group[i]&&!resource->remote[i]?COMPUTERS:NOTHING;
    }
    if(e->kind==NOTHING)error=BAD_NETPATH;
    if(e->kind>=COMPUTERS)
    {
        request.operation=e->kind==COMPUTERS?NS_SERVERS:e->kind==FOLDERS?NS_SHARES:NS_CONNECTIONS;
        copy(e->server,sizeof e->server,request.server);
        error=ask(&request,&e->answer);e->count=e->answer.count;
        /* Who asks connects with a name and a password then, and asks again. */
        if(e->kind==FOLDERS&&refused(error))error=NOT_AUTHENTICATED;
    }
    if(error){LocalFree(e);return error;}
    *handle=e;return 0;
}
/* The network itself has no name, only a provider: there Windows stops asking
   for what is above. */
static I put(RESOURCE *out,char **end,char *begin,U scope,U display,U usage,U type,U drive,S name,S comment)
{
    const U a=name?length(name)+1:0,b=length(comment)+1,c=sizeof network,d=drive?3:0;char *p=*end;
    if(p<begin||(U)(p-begin)<a+b+c+d)return 0;
    out->scope=scope;out->type=type;out->display=display;out->usage=usage;
    out->remote=0;if(name){p-=a;memcpy(p,name,a);out->remote=p;}
    p-=b;memcpy(p,comment,b);out->comment=p;
    p-=c;memcpy(p,network,c);out->provider=p;
    out->local=0;if(drive){p-=3;p[0]=(char)drive;p[1]=':';p[2]=0;out->local=p;}
    *end=p;return 1;
}
NP NPEnumResource(H handle,U *count,void *buffer,U size,U *left)
{
    ENUM *e=handle;RESOURCE *out=buffer;char *end=(char*)buffer+size,name[160],group[64];U done=0;const U wanted=count?*count:0;
    if(!e||!count||!buffer)return INVALID_PARAMETER;
    *count=0;
    for(;done<wanted&&e->at<e->count;++e->at)
    {
        const NS_Item *i=&e->answer.item[e->at];char *begin=(char*)(out+1);I fits=0;U n;
        if(e->kind==FOLDERS&&e->type&3&&!(e->type&(i->type==NS_PRINTER?2:1)))continue;
        if(e->kind==NETWORK)fits=put(out,&end,begin,e->scope,DISPLAY_NETWORK,CONTAINER,0,0,0,"");
        else if(e->kind==GROUP){workgroup(group,sizeof group);fits=put(out,&end,begin,e->scope,DISPLAY_DOMAIN,CONTAINER,0,0,group,"");}
        else if(e->kind==COMPUTERS){n=copy(name,sizeof name,"\\\\");copy(name+n,sizeof name-n,i->name);fits=put(out,&end,begin,e->scope,DISPLAY_SERVER,CONTAINER,0,0,name,i->comment);}
        else if(e->kind==FOLDERS)
        {
            n=copy(name,sizeof name,"\\\\");n+=copy(name+n,sizeof name-n,e->server);n+=copy(name+n,sizeof name-n,"\\");copy(name+n,sizeof name-n,i->name);
            fits=put(out,&end,begin,e->scope,DISPLAY_SHARE,CONNECTABLE,i->type==NS_PRINTER?2:1,0,name,i->comment);
        }
        else fits=put(out,&end,begin,e->scope,DISPLAY_SHARE,CONNECTABLE,1,i->letter,i->name,"");
        if(!fits){if(!done){if(left)*left=1024;return MORE_DATA;}break;}
        ++done;++out;
    }
    *count=done;if(left)*left=0;
    return done?0:NO_MORE_ITEMS;
}
NP NPCloseEnum(H handle){if(!handle)return 6;LocalFree(handle);return 0;}
/* The container a computer or a folder is in. */
NP NPGetResourceParent(RESOURCE *resource,void *buffer,U *size)
{
    NS_Request request;RESOURCE *out=buffer;char *end,name[72],group[64];U parts,n;
    if(!resource||!size)return INVALID_PARAMETER;
    end=(char*)buffer+*size;
    memset(&request,0,sizeof request);
    parts=split(resource->remote,&request,0);
    if(!parts&&(!resource->remote||!*resource->remote||resource->remote[0]=='\\'))return BAD_NET_NAME;
    workgroup(group,sizeof group);
    n=copy(name,sizeof name,"\\\\");copy(name+n,sizeof name-n,request.server);
    if(!put(out,&end,(char*)(out+1),SCOPE_GLOBAL,parts==2?DISPLAY_SERVER:parts?DISPLAY_DOMAIN:DISPLAY_NETWORK,CONTAINER,0,0,parts==2?name:parts?group:0,"")){*size=1024;return MORE_DATA;}
    return 0;
}
/* What a name is, and the part of it that is a path inside. No question to
   the network: Windows asks this for every step of a path. */
NP NPGetResourceInformation(RESOURCE *resource,void *buffer,U *size,char **inside)
{
    NS_Request request;RESOURCE *out=buffer;char *end,name[160];U parts,n;S rest="";
    if(!resource||!resource->remote||!size)return INVALID_PARAMETER;
    end=(char*)buffer+*size;
    memset(&request,0,sizeof request);
    if(!(parts=split(resource->remote,&request,&rest)))return BAD_NETPATH;
    n=copy(name,sizeof name,"\\\\");n+=copy(name+n,sizeof name-n,request.server);
    if(parts==2){n+=copy(name+n,sizeof name-n,"\\");copy(name+n,sizeof name-n,request.share);}
    if(!put(out,&end,(char*)(out+1),SCOPE_GLOBAL,parts==2?DISPLAY_SHARE:DISPLAY_SERVER,parts==2?CONNECTABLE:CONTAINER,parts==2?1:0,0,name,"")){*size=1024;return MORE_DATA;}
    if(inside)
    {
        n=length(rest)+1;
        if((U)(end-(char*)(out+1))<n){*size=1024+n;return MORE_DATA;}
        end-=n;memcpy(end,rest,n);*inside=end;
    }
    return 0;
}
NP NPFormatNetworkName(S remote,char *buffer,U *room,U flags,U width)
{
    S from=remote?remote:"",p;(void)width;
    if(flags&0x10)for(p=from;*p;++p)if(*p=='\\'&&p[1])from=p+1; /* the last part, for a place where the rest is known */
    return answer(buffer,room,from);
}
/* Logging on to Windows is no business of ours. */
NP NPLogon(U a,U b,U c,U d,U e,U f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return NOT_SUPPORTED;}
NP NPLogoff(U a,U b,U c){(void)a;(void)b;(void)c;return NOT_SUPPORTED;}
NP NPHomeDirectory(U a,U b){(void)a;(void)b;return NOT_SUPPORTED;}
NP NPPropertyText(U a,U b){(void)a;(void)b;return NOT_SUPPORTED;}
NP NPPropertyDialog(U a,U b,U c){(void)a;(void)b;(void)c;return NOT_SUPPORTED;}
