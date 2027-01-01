/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Turns the view with the mouse the way the shooters of 1998 do: every frame it
 * asks for the pointer, takes the distance from the middle and puts the pointer
 * back there. Z starts a measurement, P ends it, Q ends the program. The state
 * is in C:\LOOK.TXT: a word, the way to the right and down, the frames with a
 * movement to the right or down, and those with one to the left or up. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API U RegisterClassA(const void *);
API U CreateWindowExA(U,const char *,const char *,U,int,int,int,int,U,U,U,U);
API U DefWindowProcA(U,U,U,U);
API U PeekMessageA(void *,U,U,U,U);
API U DispatchMessageA(const void *);
API U SetCursorPos(int,int);
API U GetCursorPos(int *);
API U ShowCursor(U);
API U GetModuleHandleA(const char *);
API U CreateFileA(const char *,U,U,U,U,U,U);
API U WriteFile(U,const void *,U,U *,U);
API U CloseHandle(U);
API void Sleep(U);
API void ExitProcess(U);
static int way[2],forth,back;
static char *number(char *s,int n) {
    char digits[12]; int count=0;
    *s++=' ';
    if(n<0){*s++='-';n=-n;}
    do{digits[count++]=(char)('0'+n%10);n/=10;}while(n);
    while(count)*s++=digits[--count];
    return s;
}
static void say(const char *word) {
    char text[80],*p=text; U file,done;
    while(*word)*p++=*word++;
    p=number(p,way[0]);p=number(p,way[1]);p=number(p,forth);p=number(p,back);
    *p++='\n';
    file=CreateFileA("C:\\LOOK.TXT",0x40000000,1,0,2,0x80,0);
    WriteFile(file,text,(U)(p-text),&done,0);
    CloseHandle(file);
}
static U __stdcall proc(U h,U m,U w,U l) {
    if(m==0x100 && w=='Z'){way[0]=way[1]=forth=back=0;say("ready");}
    if(m==0x100 && w=='P')say("result");
    if(m==0x100 && w=='Q')ExitProcess(0);
    if(m==2)ExitProcess(0);
    return DefWindowProcA(h,m,w,l);
}
void mainCRTStartup(void){
    U c[10]={0},msg[8],h;
    int at[2],i;
    c[1]=(U)proc;c[4]=GetModuleHandleA(0);c[9]=(U)"HOST_MOUSE_POLL";
    if(!RegisterClassA(c))ExitProcess(2);
    h=CreateWindowExA(0,(const char *)c[9],"Look",0x90000000,0,0,800,600,0,0,c[4],0);
    if(!h)ExitProcess(3);
    ShowCursor(0);
    SetCursorPos(400,300);
    say("start");
    for(;;){
        while(PeekMessageA(msg,0,0,0,1))DispatchMessageA(msg);
        GetCursorPos(at);
        at[0]-=400;at[1]-=300;
        for(i=0;i<2;++i){way[i]+=at[i];if(at[i]>0)++forth;if(at[i]<0)++back;}
        SetCursorPos(400,300);
        Sleep(10);
    }
}
