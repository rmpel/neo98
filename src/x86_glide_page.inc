// SPDX-License-Identifier: GPL-2.0-or-later
// GLIDEPAG.DLL, the pages "3D Tools" and "3D Info" of the display properties. A card vendor added its pages to DESK.CPL as a shell
// extension: the handler under Controls Folder\Display\shellex\
// PropertySheetHandlers names a CLSID, its InprocServer32 a DLL, and the
// shell asks that DLL's DllGetClassObject for an object with IShellExtInit
// and IShellPropSheetExt. This is that DLL, next to the driver it sets:
// the class factory and the extension are guest memory whose method tables
// are gates of this module, the pages are dialog templates built here, and
// the page procedure writes the settings into the key the driver reads
// (GlideRegistryString). tools/win98_glide_driver.py registers the handler the
// way the driver's setup did. NEO98_SCALE and NEO98_ANTIALIAS count when a
// program opens its Glide window; the others are in Gpu::preferences and in
// front of the screen at once, and again at the next start of Windows
// (Application::Load3DSettings).
#include "x86_glide_banner.h"
namespace
{
// {5B0D7C3E-9A41-4F26-8E13-3DF6A2C98B51}
const unsigned char GlidePageClass[16] = {0x3e, 0x7c, 0x0d, 0x5b, 0x41, 0x9a, 0x26, 0x4f,
                                          0x8e, 0x13, 0x3d, 0xf6, 0xa2, 0xc9, 0x8b, 0x51};
// IUnknown, IClassFactory, IShellExtInit, IShellPropSheetExt: xxxxxxxx-0000-0000-C000-000000000046.
constexpr unsigned IidUnknown = 0x00000000, IidClassFactory = 0x00000001, IidShellExtInit = 0x000214e8,
                   IidShellPropSheetExt = 0x000214e9;
constexpr unsigned SOk = 0, SFalse = 1, ENoInterface = 0x80004002u, ENotImpl = 0x80004001u,
                   ClassENoAggregation = 0x80040110u, ClassENotAvailable = 0x80040111u, EOutOfMemory = 0x8007000eu;

// The module's entries: name, stack words. The method tables list them in
// the order of the interfaces.
struct PageEntry
{
    const char *name;
    unsigned words;
};
const PageEntry PageEntries[] = {
    {"DllGetClassObject", 3}, {"DllCanUnloadNow", 0},
    // IClassFactory
    {"FactoryQueryInterface", 3}, {"FactoryAddRef", 1}, {"FactoryRelease", 1}, {"FactoryCreateInstance", 4},
    {"FactoryLockServer", 2},
    // IShellExtInit, at offset 0 of the extension
    {"InitQueryInterface", 3}, {"InitAddRef", 1}, {"InitRelease", 1}, {"InitInitialize", 4},
    // IShellPropSheetExt, at offset 4
    {"SheetQueryInterface", 3}, {"SheetAddRef", 1}, {"SheetRelease", 1}, {"SheetAddPages", 3},
    {"SheetReplacePage", 4},
    // the DLGPROC of the page
    {"GlidePageProc", 4},
};
enum : unsigned
{
    PageGetClassObject, PageCanUnloadNow, FactoryQuery, FactoryAddRef, FactoryRelease, FactoryCreate, FactoryLock,
    InitQuery, InitAddRef, InitRelease, InitInitialize, SheetQuery, SheetAddRef, SheetRelease, SheetAddPages,
    SheetReplacePage, PageProc, PageEntryCount
};
static_assert(sizeof PageEntries / sizeof PageEntries[0] == PageEntryCount, "entry table");
constexpr unsigned PageEntryBase = 0x1000;

// The controls of the pages.
constexpr unsigned IdScale = 101, IdSmooth = 102, IdFilter = 103, IdShaders = 104, IdBrightness = 105, IdFrameRate = 106,
                   IdDefaults = 107, IdBanner = 108, IdInfoCard = 201, IdInfo = 202;
constexpr unsigned WmInitDialog = 0x0110, WmCommand = 0x0111, WmNotify = 0x004e, WmDrawItem = 0x002b;
constexpr unsigned CbAddString = 0x143, CbGetCurSel = 0x147, CbSetCurSel = 0x14e;
constexpr unsigned BmGetCheck = 0xf0, BmSetCheck = 0xf1;
constexpr unsigned PsmChanged = 0x468, PsnApply = 0xffffff36u;
const char *const ScaleChoices[] = {"Automatic, as large as the window allows",
                                    "1 x, the program's own resolution",
                                    "2 x", "3 x", "4 x", "5 x", "6 x", "7 x", "8 x"};
const char *const FilterChoices[] = {"As the program asks", "2 x", "4 x", "8 x", "16 x, the sharpest"};
const int FilterValues[] = {0, 2, 4, 8, 16};
const char *const ShaderChoices[] = {"Pixel shaders 1.4 and vertex shaders 1.1", "None, as on a GeForce 2"};
const char *const BrightnessChoices[] = {"Darker (0.8)", "Slightly darker (0.9)", "Normal", "Slightly brighter (1.1)", "Brighter (1.25)",
                                         "Much brighter (1.5)"};
const int BrightnessValues[] = {80, 90, 100, 110, 125, 150};
template <unsigned N> unsigned ChoiceOf(const int (&values)[N], int value, unsigned fallback)
{
    for (unsigned i = 0; i < N; ++i)
        if (values[i] == value) return i;
    return fallback;
}

// A DLGTEMPLATE with DS_SETFONT and its items, in the 32-bit form.
struct TemplateWriter
{
    std::vector<unsigned char> bytes;
    void Word(unsigned v) { bytes.push_back(v & 0xff); bytes.push_back((v >> 8) & 0xff); }
    void Long(unsigned v) { Word(v & 0xffff); Word(v >> 16); }
    void Text(const char *s) { for (; *s; ++s) Word((unsigned char)*s); Word(0); }
    void Align() { while (bytes.size() & 3) bytes.push_back(0); }
    void Item(unsigned style, int x, int y, int cx, int cy, unsigned id, unsigned atom, const char *text)
    {
        Align();
        Long(style | 0x50000000u); // WS_CHILD | WS_VISIBLE
        Long(0);
        Word(x); Word(y); Word(cx); Word(cy); Word(id);
        Word(0xffff); Word(atom);
        Text(text);
        Word(0);
    }
};
// The head of a page: WS_CHILD | WS_CAPTION | WS_DISABLED | DS_SETFONT, the
// style of the pages of DESK.CPL; the caption is the tab's text.
TemplateWriter PageHead(const char *caption, unsigned items)
{
    TemplateWriter t;
    t.Long(0x48c00040u);
    t.Long(0);
    t.Word(items);
    t.Word(0); t.Word(0); t.Word(246); t.Word(212);
    t.Word(0); t.Word(0);
    t.Text(caption);
    t.Word(8);
    t.Text("MS Sans Serif");
    return t;
}
constexpr unsigned Button = 0x80, Static = 0x82, Combo = 0x85;
constexpr unsigned GroupBox = 0x7, OwnerDraw = 0xd /* SS_OWNERDRAW */, List = 0x00210003u /* CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP */,
                   CheckBox = 0x00010003u /* BS_AUTOCHECKBOX | WS_TABSTOP */, PushButton = 0x00010000u;
std::vector<unsigned char> GlidePageTemplate()
{
    TemplateWriter t = PageHead("3D Tools", 17);
    t.Item(OwnerDraw, 7, 7, 120, 27, IdBanner, Static, "");
    t.Item(0x0, 134, 9, 105, 24, 0xffff, Static, "How NeoNT35 draws programs with 3D graphics.");
    t.Item(GroupBox, 7, 38, 232, 82, 0xffff, Button, "Direct3D and OpenGL");
    t.Item(0x0, 16, 53, 60, 8, 0xffff, Static, "&Texture filter:");
    t.Item(List, 78, 51, 152, 80, IdFilter, Combo, "");
    t.Item(0x0, 78, 65, 152, 8, 0xffff, Static, "Anisotropic: floors and walls stay sharp far away.");
    t.Item(0x0, 16, 80, 60, 8, 0xffff, Static, "Direct3D s&haders:");
    t.Item(List, 78, 78, 152, 60, IdShaders, Combo, "");
    t.Item(0x0, 78, 92, 152, 8, 0xffff, Static, "Counts from the next start of a program.");
    t.Item(CheckBox, 16, 106, 214, 10, IdFrameRate, Button, "Show the &frame rate in the title of the window");
    t.Item(GroupBox, 7, 124, 232, 46, 0xffff, Button, "3dfx Glide (counts from the next start of a program)");
    t.Item(0x0, 16, 139, 60, 8, 0xffff, Static, "&Resolution:");
    t.Item(List, 78, 137, 152, 120, IdScale, Combo, "");
    t.Item(CheckBox, 16, 155, 214, 10, IdSmooth, Button, "&Smooth edges with four samples per pixel");
    t.Item(0x0, 16, 179, 60, 8, 0xffff, Static, "Screen &brightness:");
    t.Item(List, 78, 177, 152, 80, IdBrightness, Combo, "");
    t.Item(PushButton, 175, 194, 64, 14, IdDefaults, Button, "&Defaults");
    return t.bytes;
}
std::vector<unsigned char> GlideInfoTemplate()
{
    TemplateWriter t = PageHead("3D Info", 7);
    t.Item(OwnerDraw, 7, 7, 120, 27, IdBanner, Static, "");
    t.Item(0x0, 134, 9, 105, 24, 0xffff, Static, "What programs with 3D graphics find in NeoNT35.");
    t.Item(GroupBox, 7, 38, 232, 94, 0xffff, Button, "Graphics card and driver");
    t.Item(0x0, 16, 52, 72, 8, 0xffff, Static, "Graphics card:");
    t.Item(0x80 /* SS_NOPREFIX */, 90, 52, 142, 17, IdInfoCard, Static, "");
    t.Item(0x0, 16, 75, 72, 50, 0xffff, Static, "Direct3D:\nShaders:\nOpenGL:\n3dfx Glide:\nCompressed textures:\nTexture filter:");
    t.Item(0x80, 90, 75, 142, 50, IdInfo, Static, "");
    return t.bytes;
}
} // namespace

const char *Application::GlidePageModule() { return "GLIDEPAG.DLL"; }

unsigned Application::GlidePageEntry(const char *name)
{
    for (unsigned i = 0; i < PageEntryCount; ++i)
        if (!strcmp(PageEntries[i].name, name)) return PageEntryBase + i;
    return ~0u;
}

unsigned Application::GlidePageArgumentCount(const char *name)
{
    for (const auto &e : PageEntries)
        if (!strcmp(e.name, name)) return e.words;
    return ~0u;
}

// One method table per interface in guest memory, filled with the gates of
// this module, made once per process.
unsigned Application::GlidePageTables()
{
    if (glide->page_tables) return glide->page_tables;
    const unsigned tables = Allocate(4 * PageEntryCount);
    if (!tables) return 0;
    for (unsigned i = 0; i < PageEntryCount; ++i)
    {
        unsigned address = 0;
        if (!NativeProcedure(GlidePageModule(), PageEntries[i].name, 0, &address, false)) return 0;
        Write32(tables + 4 * i, address);
    }
    glide->page_tables = tables;
    return tables;
}

bool Application::GlidePageStore(const char *const *names, const int *values, unsigned count)
{
    const unsigned text = Allocate(600);
    if (!text) return false;
    PutString(text, "System\\CurrentControlSet\\Services\\3Dfx\\Device0\\glide");
    const unsigned create[] = {0x80000002u, text, 0, 0, 0, 0xf003f, 0, text + 400, text + 404};
    bool stored = false;
    if (!Api("RegCreateKeyExA", create))
    {
        const unsigned key = Read32(text + 400);
        stored = true;
        for (unsigned i = 0; i < count; ++i)
        {
            char number[16];
            snprintf(number, sizeof number, "%d", values[i]);
            PutString(text + 300, names[i]);
            PutString(text + 340, number);
            const unsigned value[] = {key, text + 300, 0, 1, text + 340, unsigned(strlen(number) + 1)};
            stored = !Api("RegSetValueExA", value) && stored;
        }
        const unsigned close[] = {key};
        Api("RegCloseKey", close);
    }
    Free(text);
    return stored;
}

// WM_DRAWITEM of the banner: the picture in the size of its control.
void Application::GlidePageBanner(unsigned item)
{
    using namespace GlideBanner;
    const unsigned dc = Read32(item + 24), left = Read32(item + 28), top = Read32(item + 32), right = Read32(item + 36), bottom = Read32(item + 40);
    const unsigned memory = Allocate(40 + sizeof Pixels);
    if (!memory) return;
    const unsigned header[10] = {40, Width, Height, 0x00180001u, 0, sizeof Pixels, 0, 0, 0, 0};
    Store(memory, header, sizeof header);
    Store(memory + 40, Pixels, sizeof Pixels);
    const unsigned stretch[] = {dc, left, top, right - left, bottom - top, 0, 0, Width, Height, memory + 40, memory, 0, 0x00cc0020u /* SRCCOPY */};
    Api("StretchDIBits", stretch);
    Free(memory);
}

// The texts of the page "3D Info".
void Application::GlidePageInfo(unsigned card, unsigned label)
{
    const auto &gpu = *gpu_backend;
    char filter[32] = "as the program asks", text[320];
    if (Gpu::preferences.anisotropy > 1) snprintf(filter, sizeof filter, "anisotropic, %u x", Gpu::preferences.anisotropy);
    snprintf(text, sizeof text, "DirectX 5 to 9%s\n%s\nOPENGL32.DLL, version 1.1\nGlide 2 (GLIDE2X.DLL)\n%s\n%s",
             gpu.TransformAndLight() ? ", lighting on the card" : "",
             gpu.PixelShaders() && gpu.VertexShaders() ? "pixel shaders 1.4, vertex shaders 1.1"
             : gpu.PixelShaders() ? "pixel shaders 1.4" : gpu.VertexShaders() ? "vertex shaders 1.1" : "none",
             gpu.CompressedTextures() ? "DXT1 to DXT5" : "none", filter);
    const unsigned memory = Allocate(sizeof text);
    if (!memory) return;
    auto set = [&](unsigned control, const char *value) {
        char part[sizeof text];
        snprintf(part, sizeof part, "%s", value);
        PutString(memory, part);
        const unsigned args[] = {control, memory};
        Api("SetWindowTextA", args);
    };
    set(card, gpu.Name());
    set(label, text);
    Free(memory);
}

unsigned Application::GlidePageApi(unsigned entry, const unsigned *a)
{
    const unsigned tables = GlidePageTables();
    if (!tables) return EOutOfMemory;
    // The settings the page shows: the value of the driver's key, `fallback`
    // when it is not there.
    auto setting = [&](const char *value, int fallback = 0) {
        char text[32];
        return GlideRegistryString(value, text, sizeof text) ? atoi(text) : fallback;
    };
    const unsigned factory_table = tables + 4 * FactoryQuery, init_table = tables + 4 * InitQuery,
                   sheet_table = tables + 4 * SheetQuery;
    // IID_* differ only in the first long; the rest is C000-000000000046.
    auto interface_is = [&](unsigned iid, unsigned first) {
        unsigned char id[16];
        static const unsigned char tail[12] = {0, 0, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46};
        return Read(iid, id, 16) && Read32(iid) == first && !memcmp(id + 4, tail, 12);
    };
    // The extension: +0 IShellExtInit, +4 IShellPropSheetExt, +8 references.
    auto query = [&](unsigned object, unsigned iid, unsigned out) -> unsigned {
        if (!out) return 0x80004003u; // E_POINTER
        unsigned result = 0;
        if (interface_is(iid, IidUnknown) || interface_is(iid, IidShellExtInit)) result = object;
        else if (interface_is(iid, IidShellPropSheetExt)) result = object + 4;
        Write32(out, result);
        if (!result) return ENoInterface;
        Write32(object + 8, Read32(object + 8) + 1);
        return SOk;
    };
    auto release = [&](unsigned object) -> unsigned {
        const unsigned count = Read32(object + 8) - 1;
        Write32(object + 8, count);
        if (!count) Free(object);
        return count;
    };
    switch (entry - PageEntryBase)
    {
    case PageGetClassObject:
    {
        // (rclsid, riid, ppv)
        if (a[2]) Write32(a[2], 0);
        unsigned char id[16];
        if (!Read(a[0], id, 16) || memcmp(id, GlidePageClass, 16)) return ClassENotAvailable;
        if (!interface_is(a[1], IidClassFactory) && !interface_is(a[1], IidUnknown)) return ENoInterface;
        if (!glide->page_factory)
        {
            glide->page_factory = Allocate(4);
            if (!glide->page_factory) return EOutOfMemory;
            Write32(glide->page_factory, factory_table);
        }
        Write32(a[2], glide->page_factory);
        return SOk;
    }
    case PageCanUnloadNow:
        // The module is native and stays; the shell may keep asking.
        return SFalse;
    case FactoryQuery:
        if (!a[2]) return 0x80004003u;
        Write32(a[2], 0);
        if (!interface_is(a[1], IidClassFactory) && !interface_is(a[1], IidUnknown)) return ENoInterface;
        Write32(a[2], a[0]);
        return SOk;
    case FactoryAddRef:
    case FactoryRelease:
        // The one factory of the process lives as long as the process.
        return 1;
    case FactoryCreate:
    {
        // (this, outer, riid, ppv)
        if (!a[3]) return 0x80004003u;
        Write32(a[3], 0);
        if (a[1]) return ClassENoAggregation;
        const unsigned object = Allocate(12);
        if (!object) return EOutOfMemory;
        Write32(object, init_table);
        Write32(object + 4, sheet_table);
        Write32(object + 8, 1);
        const unsigned result = query(object, a[2], a[3]);
        release(object);
        return result;
    }
    case FactoryLock:
        return SOk;
    case InitQuery: return query(a[0], a[1], a[2]);
    case SheetQuery: return query(a[0] - 4, a[1], a[2]);
    case InitAddRef:
    case SheetAddRef:
    {
        const unsigned object = a[0] - (entry - PageEntryBase == SheetAddRef ? 4 : 0);
        Write32(object + 8, Read32(object + 8) + 1);
        return Read32(object + 8);
    }
    case InitRelease: return release(a[0]);
    case SheetRelease: return release(a[0] - 4);
    case InitInitialize:
        // The display has no folder or data object to look at.
        return SOk;
    case SheetReplacePage:
        return ENotImpl;
    case SheetAddPages:
    {
        // (this, lpfnAddPage, lParam): a PROPSHEETPAGEA with PSP_DLGINDIRECT for each page.
        auto keep = [&](unsigned &slot, const std::vector<unsigned char> &bytes) {
            if (!slot && (slot = Allocate(unsigned(bytes.size())))) Store(slot, bytes.data(), bytes.size());
            return slot != 0;
        };
        if (!keep(glide->page_template, GlidePageTemplate()) || !keep(glide->info_template, GlideInfoTemplate())) return EOutOfMemory;
        unsigned procedure = 0;
        if (!NativeProcedure(GlidePageModule(), PageEntries[PageProc].name, 0, &procedure, false)) return EOutOfMemory;
        const unsigned text = Allocate(64);
        if (!text) return EOutOfMemory;
        PutString(text, GlidePageModule());
        const unsigned module_name[] = {text};
        const unsigned instance = ModuleApi("GetModuleHandleA", module_name);
        PutString(text, "COMCTL32.DLL");
        const unsigned comctl = ModuleApi("GetModuleHandleA", module_name);
        PutString(text, "CreatePropertySheetPageA");
        const unsigned lookup[] = {comctl, text};
        const unsigned create = comctl ? ModuleApi("GetProcAddress", lookup) : 0;
        Free(text);
        if (!create)
        {
            Fail("GLIDEPAG.DLL: the property sheet asked for pages without COMCTL32 loaded");
            return ENotImpl;
        }
        for (const unsigned page_template : {glide->page_template, glide->info_template})
        {
            const unsigned page = Allocate(40);
            if (!page) return EOutOfMemory;
            const unsigned fields[10] = {40, 0x1 /* PSP_DLGINDIRECT */, instance, page_template, 0, 0, procedure, 0, 0, 0};
            Store(page, fields, sizeof fields);
            const unsigned create_args[] = {page};
            const unsigned handle = Call(create, create_args, 1);
            Free(page);
            if (!handle) return EOutOfMemory;
            const unsigned add[] = {handle, a[2]};
            if (Call(a[1], add, 2)) continue;
            // The sheet refused the page; it owns nothing of it yet.
            const unsigned destroy_name = Allocate(32);
            if (destroy_name)
            {
                PutString(destroy_name, "DestroyPropertySheetPage");
                const unsigned find[] = {comctl, destroy_name};
                const unsigned destroy = ModuleApi("GetProcAddress", find);
                Free(destroy_name);
                const unsigned destroy_args[] = {handle};
                if (destroy) Call(destroy, destroy_args, 1);
            }
            break;
        }
        return SOk;
    }
    case PageProc:
    {
        // (hwnd, message, wParam, lParam)
        const unsigned window = a[0], message = a[1], wp = a[2], lp = a[3];
        auto item = [&](unsigned id) {
            const unsigned args[] = {window, id};
            return Api("GetDlgItem", args);
        };
        auto send = [&](unsigned to, unsigned msg, unsigned w, unsigned l) {
            const unsigned args[] = {to, msg, w, l};
            return Api("SendMessageA", args);
        };
        auto changed = [&] {
            const unsigned parent_args[] = {window};
            send(Api("GetParent", parent_args), PsmChanged, window, 0);
        };
        if (message == WmDrawItem && lp && wp == IdBanner)
        {
            GlidePageBanner(lp);
            return 1;
        }
        if (message == WmInitDialog)
        {
            if (const unsigned info = item(IdInfo))
            {
                GlidePageInfo(item(IdInfoCard), info);
                return 1;
            }
            const unsigned text = Allocate(64);
            if (!text) return 1;
            auto fill = [&](unsigned id, const char *const *choices, unsigned count, unsigned chosen) {
                const unsigned combo = item(id);
                for (unsigned i = 0; i < count; ++i)
                {
                    PutString(text, choices[i]);
                    send(combo, CbAddString, 0, text);
                }
                send(combo, CbSetCurSel, chosen, 0);
            };
            const int scale = setting("NEO98_SCALE");
            fill(IdScale, ScaleChoices, 9, unsigned(scale < 0 || scale > 8 ? 0 : scale));
            fill(IdFilter, FilterChoices, 5, ChoiceOf(FilterValues, setting("NEO98_ANISOTROPY"), 0));
            fill(IdShaders, ShaderChoices, 2, setting("NEO98_FIXED_FUNCTION") > 0 ? 1 : 0);
            fill(IdBrightness, BrightnessChoices, 6, ChoiceOf(BrightnessValues, setting("NEO98_BRIGHTNESS", 100), 2));
            Free(text);
            send(item(IdSmooth), BmSetCheck, setting("NEO98_ANTIALIAS") > 0 ? 1 : 0, 0);
            send(item(IdFrameRate), BmSetCheck, setting("NEO98_FRAME_RATE") > 0 ? 1 : 0, 0);
            return 1;
        }
        if (message == WmCommand)
        {
            const unsigned id = wp & 0xffff, code = wp >> 16;
            const bool list = id == IdScale || id == IdFilter || id == IdShaders || id == IdBrightness;
            if (id == IdDefaults && code == 0 /* BN_CLICKED */)
            {
                send(item(IdScale), CbSetCurSel, 0, 0);
                send(item(IdFilter), CbSetCurSel, 0, 0);
                send(item(IdShaders), CbSetCurSel, 0, 0);
                send(item(IdBrightness), CbSetCurSel, 2, 0);
                send(item(IdSmooth), BmSetCheck, 0, 0);
                send(item(IdFrameRate), BmSetCheck, 0, 0);
                changed();
            }
            else if ((list && code == 1 /* CBN_SELCHANGE */) || ((id == IdSmooth || id == IdFrameRate) && code == 0 /* BN_CLICKED */))
                changed();
            return 0;
        }
        if (message == WmNotify && lp && Read32(lp + 8) == PsnApply)
        {
            bool stored = true;
            if (item(IdScale))
            {
                auto choice = [&](unsigned id, unsigned count, unsigned fallback) {
                    const unsigned chosen = send(item(id), CbGetCurSel, 0, 0);
                    return chosen < count ? chosen : fallback;
                };
                auto ticked = [&](unsigned id) { return send(item(id), BmGetCheck, 0, 0) == 1 ? 1 : 0; };
                static const char *const names[] = {"NEO98_SCALE", "NEO98_ANTIALIAS", "NEO98_ANISOTROPY", "NEO98_FIXED_FUNCTION",
                                                    "NEO98_BRIGHTNESS", "NEO98_FRAME_RATE"};
                const int values[] = {int(choice(IdScale, 9, 0)), ticked(IdSmooth), FilterValues[choice(IdFilter, 5, 0)],
                                      int(choice(IdShaders, 2, 0)), BrightnessValues[choice(IdBrightness, 6, 2)], ticked(IdFrameRate)};
                stored = GlidePageStore(names, values, 6);
                Load3DSettings();
            }
            // DWL_MSGRESULT: PSNRET_NOERROR, or PSNRET_INVALID_NOCHANGEPAGE
            // when the key could not be written.
            const unsigned result[] = {window, 0, stored ? 0u : 2u};
            Api("SetWindowLongA", result);
            return 1;
        }
        return 0;
    }
    default:
        Fail("GLIDEPAG.DLL: unknown entry");
        return ENotImpl;
    }
}
