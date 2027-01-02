// SPDX-License-Identifier: GPL-2.0-or-later
#include "x86_app.h"
#include "keyboard_files.h"
#include "win98_keyboard_layout.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
namespace X86 {
namespace {
// One layout as the host names it: two letters for the seven of the runtime
// itself, the eight digits Windows has in HKCU\Keyboard Layout\Preload, or
// those and, behind "=", the ones of the layout that stands in for it
// (HKCU\Keyboard Layout\Substitutes). 0 for anything else and for a layout
// without its file.
unsigned NamedLayout(const char *name,unsigned length)
{
    static const struct {const char *map;unsigned language;} known[]={
        {"DE",0x407},{"US",0x409},{"ES",0x40a},{"LA",0x80a},{"NO",0x414},{"FR",0x40c},{"RU",0x419}};
    if(length==2){
        for(const auto &one:known)if(!strncmp(name,one.map,2))return one.language|one.language<<16;
        return 0;
    }
    if(length!=8&&(length!=17||name[8]!='='))return 0;
    unsigned numbers[2]={};
    for(unsigned i=0;i<length;++i){
        if(i==8)continue;
        const char c=name[i];
        const int digit=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
        if(digit<0)return 0;
        numbers[i/9]=numbers[i/9]<<4|unsigned(digit);
    }
    const unsigned number=length==8?numbers[0]:numbers[1];
    return numbers[0]&&KeyboardFiles::Find(number)?KeyboardFiles::Handle(numbers[0],number):0;
}
Win98KeyboardLayout::Entry LayoutEntry(unsigned hkl)
{
    const auto script=KeyboardFiles::ScriptOf(hkl);
    return {hkl,script.signature,script.charset};
}
} // namespace
bool Application::ConfigureKeyboardLayout(const char *map)
{
    // One layout or several ("RU,US"), the one a program starts with first.
    if(cpu || !map)return false;
    KeyboardFiles::Install();
    Win98KeyboardLayout::State state;state.enabled=1;
    for(const char *name=map;;){
        const unsigned length=unsigned(strcspn(name,","));
        const unsigned hkl=NamedLayout(name,length);
        if(!hkl||state.count==16)return false;
        state.entries[state.count++]=LayoutEntry(hkl);
        if(!name[length])break;
        name+=length+1;
    }
    keyboard_layout_state=state;
    return true;
}
// KEYBOARD.DRV has one table of layouts for the whole system: what one
// program loads or unloads, every process has.
void Application::ShareKeyboardLayouts()
{
    for(Application *process:session_processes)
        if(process&&process!=this)process->keyboard_layout_state=keyboard_layout_state;
    User::SetKeyboardLanguage(keyboard_layout_state.entries[0].layout,true);
}
// USER asks for the layouts of any thread of the session (src/user.cpp).
unsigned Application::KeyboardAnswer(unsigned thread,User::KeyboardQuestion question,unsigned language)
{
    Application *app=HookThreadOwner(thread);
    if(!app||app->keyboard_layout_state.count<2)return 0;
    const auto &layouts=app->keyboard_layout_state;
    if(question==User::KeyboardQuestion::Toggle){
        // HKCU\keyboard layout\toggle, which the Keyboard applet writes; none is 1.
        unsigned key=0;bool created=false;const Registry::Value *value=nullptr;auto &store=Registry::System();
        if(store.Open(store.roots[1],"keyboard layout\\toggle",false,key,created)||store.Query(key,"",value)||!value||!value->data||!value->size)return 1;
        return value->data[0]>='0'&&value->data[0]<='9'?value->data[0]-'0':1;
    }
    unsigned current=0;
    for(const auto &t:app->threads)if(t.id==thread)current=t.keyboard_layout;
    if(question==User::KeyboardQuestion::Layout)return current;
    if(question==User::KeyboardQuestion::Next){
        const unsigned next=Win98KeyboardLayout::Neighbor(layouts,current,1);
        return next==~0u?0:layouts.entries[next].layout;
    }
    for(unsigned i=0;i<layouts.count;++i)
        if((layouts.entries[i].layout&65535)==language)return layouts.entries[i].layout==current?0:layouts.entries[i].layout;
    return 0;
}
struct Application::KeyboardLayoutEnvironment {
    Application &app;
    unsigned temporary_name=0,snapshot_count=0,snapshot[User::WindowCapacity]{};
    bool metadata_open=false,valid=true;
    unsigned number=0; // of the layout LoadKeyboardLayout opened
    explicit KeyboardLayoutEnvironment(Application&a):app(a){}
    ~KeyboardLayoutEnvironment(){if(temporary_name)app.Free(temporary_name);}
    unsigned CurrentTask(){return app.ThreadId();}
    // The language indicator asks for the thread of any program.
    Thread *Task(unsigned id){
        if(Application *owner=HookThreadOwner(id))for(auto&t:owner->threads)if(t.id==id)return &t;
        for(auto&t:app.threads)if(t.id==id)return &t;
        return nullptr;
    }
    unsigned ResolveThread(unsigned id){const auto*t=Task(id);return t&&!t->done&&t->fiber?id:0;}
    unsigned ThreadLayout(unsigned task){const auto*t=Task(task);return t?t->keyboard_layout:0;}
    void SetThreadLayout(unsigned task,unsigned hkl){if(auto*t=Task(task))t->keyboard_layout=hkl;}
    void StoreLayout(unsigned p,unsigned hkl){app.Write32(p,hkl);}
    unsigned FirstWindow(){return User::GetTopWindow(0);}
    Win98KeyboardLayout::Window ReadWindow(unsigned h){
        const auto w=User::ActivationWindow(h);
        return {w.next,w.owner,w.popup,w.task,w.style,User::ClassAccess(h,-32,0,0)};
    }
    unsigned ExcludedWindow(){return User::GetDesktopWindow();}
    unsigned ExcludedClass(){return 0;} // The original excluded class has no native registration.
    unsigned Focus(unsigned){return User::GetFocus();}
    bool ValidWindow(unsigned h){return User::IsWindow(h);}
    // HSHELL_LANGUAGE for the WH_SHELL hooks, the language indicator's
    // (INTERNAT.EXE) among them.
    bool ShellInterested(){return app.keyboard_layout_state.count>1;}
    void ShellNotify(unsigned window,unsigned hkl){app.ShellHook(8,window,hkl);}
    bool Installed(unsigned hkl){return Win98KeyboardLayout::Find(app.keyboard_layout_state,hkl)!=~0u;}
    void DriverActivate(unsigned hkl){
        // Only a layout with its tables enters the installed-layout table.
        if(!Installed(hkl))app.Fail("Keyboard driver layout is unavailable");
    }
    void LanguageMessage(unsigned h,unsigned charset,unsigned hkl){app.Send(h,0x51,charset,hkl);}
    void HexName(unsigned p,unsigned value){char name[9];for(unsigned i=0;i<8;++i)name[i]="0123456789abcdef"[(value>>(28-i*4))&15];name[8]=0;app.Store(p,name,sizeof name);}
    unsigned Read8(unsigned p){unsigned char c=0;if(!app.Read(p,&c,1))valid=false;return c;}
    bool LoaderAvailable(){return true;}
    unsigned ParseName(unsigned p){return Win98KeyboardLayout::HexValue(*this,p);}
    unsigned NameLength(unsigned p){return strlen(app.ReadString(p));}
    unsigned SubstituteName(unsigned p){
        unsigned key=0,node=0;bool created=false;
        if(app.registry.Open(0x80000001,"keyboard layout\\substitutes",false,key,created))return p;
        const Registry::Value *value=nullptr;
        if(!app.registry.Key(key,node) && !app.registry.store.Query(node,app.ReadString(p),value) && value->size>1 && value->size<=10){
            temporary_name=app.Allocate(value->size+1);
            if(temporary_name){app.Store(temporary_name,value->data,value->size);const unsigned char zero=0;app.Store(temporary_name+value->size,&zero,1);p=temporary_name;}
            else {valid=false;app.last_error=8;}
        }
        app.registry.Close(key);return p;
    }
    // The key of the layout in the registry and its file. The Keyboard applet
    // has just copied the file when it loads a layout it added.
    bool OpenLayoutMetadata(unsigned p){
        KeyboardFiles::Refresh();
        number=valid?Win98KeyboardLayout::HexValue(*this,p):0;
        metadata_open=valid&&number!=~0u&&KeyboardFiles::Find(number);
        if(!metadata_open)app.last_error=50;
        return metadata_open;
    }
    bool LayoutVariant(unsigned&variant){variant=KeyboardFiles::Variant(number);return variant!=0;}
    unsigned LayoutFile(){return metadata_open?1:0;} // Token for the tables, not a guest DLL handle.
    void CloseLayoutMetadata(){metadata_open=false;}
    bool LoadDriver(unsigned file,unsigned hkl){const bool ok=file==1&&Win98KeyboardTranslate::FindLayout(hkl);if(!ok)app.last_error=50;return ok;}
    bool UnloadDriver(unsigned){return true;}
    bool ResizeLayoutTable(unsigned n){if(n<=16)return true;app.last_error=8;return false;}
    bool LocaleMetadata(unsigned language,unsigned&signature,unsigned&charset){
        const auto script=KeyboardFiles::ScriptOf(language);
        signature=script.signature;charset=script.charset;return true;
    }
    void DefaultMetadata(unsigned&signature,unsigned&charset){signature=1;charset=0;}
    bool SuppressShell(){return false;}
    bool HasWindows(){return User::GetTopWindow(0)!=0;}
    unsigned Snapshot(){return User::WindowSnapshot(0,snapshot,User::WindowCapacity,snapshot_count)?1:0;}
    unsigned SnapshotEnd(){return ~0u;}
    unsigned SnapshotWindow(unsigned,unsigned i){return i<snapshot_count?snapshot[i]:SnapshotEnd();}
    void ConsumeSnapshot(unsigned,unsigned i){if(i<snapshot_count)snapshot[i]=0;}
    void FreeSnapshot(unsigned){snapshot_count=0;}
    void DriverSelect(unsigned hkl){DriverActivate(hkl);}
    unsigned VariantName(unsigned variant,unsigned output){
        const unsigned found=KeyboardFiles::NumberOfVariant(variant,ThreadLayout(CurrentTask())&65535);
        if(!found){app.last_error=50;return 0;}
        HexName(output,found);return 1;
    }
};
unsigned Application::KeyboardLayoutApi(ApiName name,const unsigned *a)
{
    KeyboardLayoutEnvironment e(*this);
    switch (name.id)
    {
    API_CASE("GetKeyboardLayout")return Win98KeyboardLayout::Get(e,keyboard_layout_state,a[0]);
    API_CASE("GetKeyboardLayoutList")return Win98KeyboardLayout::List(e,keyboard_layout_state,a[0],a[1]);
    API_CASE("GetKeyboardLayoutNameA")return Win98KeyboardLayout::Name(e,keyboard_layout_state,a[0]);
    API_CASE("ActivateKeyboardLayout"){
        const unsigned first=keyboard_layout_state.entries[0].layout;
        const unsigned previous=Win98KeyboardLayout::Activate(e,keyboard_layout_state,a[0],a[1]);
        if(keyboard_layout_state.entries[0].layout!=first)ShareKeyboardLayouts(); // KLF_REORDER
        return previous;
    }
    API_CASE("LoadKeyboardLayoutA"){
        // The original public USER entry validates the input string before
        // entering the keyboard-driver bookkeeping body.
        ReadString(a[0]);if(state==Failed)return 0;
        const unsigned hkl=Win98KeyboardLayout::Load(e,keyboard_layout_state,a[0],a[1]);
        if(hkl)ShareKeyboardLayouts();
        return hkl;
    }
    API_CASE("UnloadKeyboardLayout"){
        const unsigned gone=Win98KeyboardLayout::Unload(e,keyboard_layout_state,a[0]);
        if(gone)ShareKeyboardLayouts();
        return gone;
    }
    default:
        break;
    }
    Fail("Unknown keyboard-layout entry");return 0;
}
} // namespace X86

#include "usb_keys.h"
#include "win98_keyboard_layouts.h"
#include <stdio.h>
namespace X86 {
unsigned Application::KeyboardGameApi(ApiName name,const unsigned *a){
    unsigned handle=threads[current_thread].keyboard_layout;
    // The layout the caller names, which is loaded.
    if(API_IS(name,"MapVirtualKeyExA")&&a[2])
        for(unsigned i=0;i<keyboard_layout_state.count;++i)
            if((keyboard_layout_state.entries[i].layout&65535)==(a[2]&65535))handle=keyboard_layout_state.entries[i].layout;
    if(!Win98KeyboardTranslate::FindLayout(handle))handle=0x409;
    const auto &tables=*Win98KeyboardTranslate::FindLayout(handle);
    const unsigned language=handle&65535;
    const bool german=language==0x407,spanish=language==0x40a||language==0x80a,french=language==0x40c,
        russian=Win98CodePages::session.ansi->number==1251;
    // The names are those of the KEYBOARD.DRV of each Windows; the Russian one
    // has them for all its layouts.
    const auto name_of=[&](const char *en,const char *de,const char *es,const char *fr,const char *ru){return russian?ru:german?de:spanish?es:french?fr:en;};
    const auto key=[&](unsigned code,bool scan,bool extended){
        UsbKeys::Key found{};
        static const UsbKeys::Key modifiers[]={{0xa0,0x2a,false},{0xa1,0x36,false},{0xa2,0x1d,false},{0xa3,0x1d,true},{0xa4,0x38,false},{0xa5,0x38,true}};
        for(auto k:modifiers)if(scan?k.scan==code&&k.extended==extended:k.vk==code)return k;
        for(unsigned usage=4;usage<256;++usage){auto k=UsbKeys::Map(usage,handle,true);
            if(k.vk&&(scan?k.scan==code&&k.extended==extended:k.vk==code)){found=k;break;}}
        return found;
    };
    switch (name.id)
    {
    API_CASE("SetCursorPos"){
        // Clamp to the guest's own current screen, not to the fixed 800x600
        // canvas of the host window. A program that switched to a smaller
        // mode (DirectDraw exclusive, ChangeDisplaySettingsA) sees
        // SM_CXSCREEN/SM_CYSCREEN and every window rect in that mode's size
        // (ApplyScreenMetrics, src/user_screen.inc); GetCursorPos and
        // SetCursorPos have to agree with that size or a program that
        // recentres on its own screen keeps a fixed bias between the real
        // pointer and the one it draws itself.
        int width=800,height=600,depth=32; User::ScreenMode(width,height,depth);
        int x=(int)a[0],y=(int)a[1];
        if(x<0)x=0;if(width>0&&x>=width)x=width-1;
        if(y<0)y=0;if(height>0&&y>=height)y=height-1;
        // clamps to the ClipCursor rectangle.
        User::ConfinePointer(x,y);
        // A pointer the program places is no movement of the mouse; DINPUT.VXD
        // only reports the mickeys of the hand (src/x86_dinput_vxd.cpp).
        DinputWarp(x,y);
        dinput_warping=true;
        MouseButtons(x,y,User::PhysicalMouseButtons());
        dinput_warping=false;
        // The pointer of the host follows, the way the original moves the real
        // pointer. Without it a program that centres the cursor after every
        // movement, as the mouse emulation of DINPUT does, reads the distance
        // from the centre as its next step. MoveHostCursor gets the
        // same guest-screen coordinates as MouseButtons above; the host's
        // provider converts them to its own fixed canvas
        // (tools/neo98_host.cpp).
        MoveHostCursor(x,y);
        return 1;
    }
    API_CASE("ChangeDisplaySettingsA"){
        // USER hands its two arguments to the same that serves
        // ChangeDisplaySettingsExA, so the mode list and the change are the
        // ones of src/x86_user_session.cpp. Only the argument checks of this
        // narrower entry stay here. USER (USER.620) refuses a flag only in
        // 0FFFFFC0h, as ChangeDisplaySettingsExA: CDS_RESET (40000000h), which
        // Display Properties of Windows 95 sends with CDS_TEST before it
        // changes a mode at once, is one of the flags it takes
        // (tools/test_display_change_host.py).
        if(a[1]&0x0fffffc0u)return ~3u;
        // CDS_VIDEOPARAMETERS needs the parameter of ChangeDisplaySettingsExA.
        if(a[1]&0x20u)return ~4u;
        if(!a[0])return ChangeDisplaySettings(0,a[1]);
        unsigned short size=0;if(!Read(a[0]+36,&size,2)||size<124||!virtual_memory.Access(a[0],size,false))return ~4u;
        const unsigned fields=Read32(a[0]+40);
        // dmDisplayFlags is not display orientation. Win98 accepts Serious
        // Sam's value 4, and the mode chosen by A and ExA is the same for
        // 0, 1, 2, 4, 8 and ~0 (display_flags_fixture.c).
        // Keep the separate check of the refresh rate this driver offers.
        if((fields&0x400000)&&Read32(a[0]+120)>1&&Read32(a[0]+120)!=UsualRefresh&&Read32(a[0]+120)!=RefreshHertz())return ~1u;
        return ChangeDisplaySettings(a[0],a[1]);
    }
    API_CASE("MapVirtualKeyA") API_CASE("MapVirtualKeyExA"){
        unsigned code=a[0];
        if(a[1]==0){if(code==0x10)code=0xa0;if(code==0x11)code=0xa2;if(code==0x12)code=0xa4;return key(code,false,false).scan;}
        if(a[1]==1||a[1]==3){unsigned vk=key(code&255,true,false).vk;
            // MAPVK_VSC_TO_VK prefers navigation keys over numpad aliases.
            static const unsigned navigation[]={0x24,0x26,0x21,0,0x25,0,0x27,0,0x23,0x28,0x22,0x2d,0x2e};
            if((code&255)>=0x47&&(code&255)<=0x53&&navigation[(code&255)-0x47])vk=navigation[(code&255)-0x47];
            if(a[1]==1){if(vk==0xa0||vk==0xa1)vk=0x10;if(vk==0xa2||vk==0xa3)vk=0x11;if(vk==0xa4||vk==0xa5)vk=0x12;}return vk;}
        if(a[1]==2){if((code>='A'&&code<='Z')||(code>='0'&&code<='9')||code==32)return code;
            if(code>=0x60&&code<=0x69)return '0'+code-0x60;
            switch(code){case 0x6a:return '*';case 0x6b:return '+';case 0x6d:return '-';case 0x6e:{
                // A layout has the decimal comma of its country itself.
                const int at=Win98KeyboardTranslate::Find(tables.state[0].keys,tables.state[0].count,code);
                return at<0?'.':tables.state[0].chars[at];}
                case 0x6f:return '/';}
            static const unsigned vk[]={0xba,0xbb,0xbc,0xbd,0xbe,0xbf,0xc0,0xdb,0xdc,0xdd,0xde,0xdf};
            for(unsigned known:vk)if(code==known){
                const auto &plain=tables.state[0];
                const int at=Win98KeyboardTranslate::Find(plain.keys,plain.count,code);
                if(at<0)return 0;
                const unsigned character=plain.chars[at];
                return Win98KeyboardTranslate::IsDeadKey(tables,0,character)?0x80000000u|character:character;
            }
        }return 0;
    }
    API_CASE("GetKeyNameTextA"){
        if((int)a[2]<=0||!virtual_memory.Access(a[1],a[2],true))return 0;
        auto k=key((a[0]>>16)&255,true,(a[0]&(1<<24))!=0);char text[40]={};const char *label=nullptr;
        if(k.vk>='A'&&k.vk<='Z')text[0]=(char)k.vk;
        else if(k.vk>='0'&&k.vk<='9')text[0]=(char)k.vk;
        else if(k.vk>=0x70&&k.vk<=0x7b)snprintf(text,sizeof text,"F%u",k.vk-0x6f);
        else if(k.vk>=0x60&&k.vk<=0x69)snprintf(text,sizeof text,russian?"\xc4\xee\xef. %u":"Num %u",k.vk-0x60);
        else switch(k.vk){
            case 8:label=name_of("Backspace","R\xfc""cktaste","Retroceso","Ret. arr.","Backspace");break;case 9:label=name_of("Tab","Tab","Tabulaci\xf3n","Tabulation","Tab");break;
            case 13:label=name_of("Enter","Eingabe","Entrar","Entr\xe9""e","\xc2\xe2\xee\xe4");break;case 27:label=french?"\xc9""chap":"Esc";break;case 32:label=name_of("Space","Leertaste","Espacio","Espace","\xcf\xf0\xee\xe1\xe5\xeb");break;
            case 0xa0:case 0xa1:label=name_of("Shift","Umschalt","May\xfas","Maj","Shift");break;
            case 0xa2:case 0xa3:label=name_of("Ctrl","Strg","Ctrl","Ctrl","Ctrl");break;case 0xa4:case 0xa5:label="Alt";break;
            case 0x25:label=name_of("Left","Links","Izquierda","Gauche","\xd1\xf2\xf0\xe5\xeb\xea\xe0 \xe2\xeb\xe5\xe2\xee");break;case 0x26:label=name_of("Up","Nach oben","Arriba","Haut","\xd1\xf2\xf0\xe5\xeb\xea\xe0 \xe2\xe2\xe5\xf0\xf5");break;
            case 0x27:label=name_of("Right","Rechts","Derecha","Droite","\xd1\xf2\xf0\xe5\xeb\xea\xe0 \xe2\xef\xf0\xe0\xe2\xee");break;case 0x28:label=name_of("Down","Nach unten","Abajo","Bas","\xd1\xf2\xf0\xe5\xeb\xea\xe0 \xe2\xed\xe8\xe7");break;
            case 0x2d:label=name_of("Insert","Einfg","Ins","Ins\xe8re","Ins");break;case 0x2e:label=name_of("Delete","Entf","Supr","Suppr","Del");break;
            case 0x24:label=name_of("Home","Pos1","Inicio","Orig.","Home");break;case 0x23:label=name_of("End","Ende","Fin","Fin","End");break;
            default:{unsigned args[]={k.vk,2};text[0]=(char)KeyboardGameApi("MapVirtualKeyA",args);break;}
        }
        if(label)strcpy(text,label);unsigned n=strlen(text);if(n>=a[2])n=a[2]-1;Store(a[1],text,n);const char zero=0;Store(a[1]+n,&zero,1);return n;
    }
    default:
        break;
    }
    return 0;
}
}
