// SPDX-License-Identifier: GPL-2.0-or-later
// What the programs of NT 4.0 use beyond those of NT 3.51: the functions of
// Windows 95's shell and controls in Unicode, and a few of NT's own.

#include <ddeml.h>
BOOL WINAPI SetShellWindow(HWND);

// ----------------------------------------------------------- windows, menus
ATOM WINAPI N_RegisterClassExW(const WNDCLASSEXW *c)
{
    WNDCLASSEXA a;
    memcpy(&a, c, sizeof a);
    a.lpfnWndProc = (WNDPROC)ANSI_OF(c->lpfnWndProc);
    a.lpszMenuName = Narrow((W *)c->lpszMenuName);
    a.lpszClassName = Narrow((W *)c->lpszClassName);
    const ATOM r = RegisterClassExA(&a);
    const U e = GetLastError();
    Drop(a.lpszMenuName); Drop(a.lpszClassName);
    SetLastError(e);
    return r;
}
BOOL WINAPI N_GetClassInfoExW(HINSTANCE i, const W *name, WNDCLASSEXW *c)
{
    char *t = Narrow(name);
    const BOOL r = GetClassInfoExA(i, t, (WNDCLASSEXA *)c);
    Drop(t);
    if (!r) return 0;
    c->lpfnWndProc = (WNDPROC)WIDE_OF(c->lpfnWndProc);
    c->lpszClassName = (LPCWSTR)name;
    c->lpszMenuName = (LPCWSTR)Widen((const char *)c->lpszMenuName);
    return r;
}
HWND WINAPI N_FindWindowExW(HWND p, HWND after, const W *c, const W *t)
{
    char *ca = Narrow(c), *ta = Narrow(t);
    HWND r = FindWindowExA(p, after, ca, ta);
    Drop(ca); Drop(ta);
    return r;
}
BOOL WINAPI N_SendMessageCallbackW(HWND h, UINT m, WPARAM w, LPARAM l, SENDASYNCPROC p, DWORD d) { return SendMessageCallbackA(h, m, w, l, p, d); }
long WINAPI N_BroadcastSystemMessageW(DWORD f, DWORD *to, UINT m, WPARAM w, LPARAM l) { return BroadcastSystemMessageA(f, to, m, w, l); }
int WINAPI N_MessageBoxIndirectW(const MSGBOXPARAMSW *p)
{
    MSGBOXPARAMSA a;
    memcpy(&a, p, sizeof a);
    a.lpszText = Narrow((W *)p->lpszText); a.lpszCaption = Narrow((W *)p->lpszCaption); a.lpszIcon = Narrow((W *)p->lpszIcon);
    const int r = MessageBoxIndirectA(&a);
    Drop(a.lpszText); Drop(a.lpszCaption); Drop(a.lpszIcon);
    return r;
}
static BOOL ItemText(const MENUITEMINFOW *i) { return (i->fMask & MIIM_TYPE) && !(i->fType & (MFT_BITMAP | MFT_OWNERDRAW | MFT_SEPARATOR)); }
#define MENU_ITEM(name) BOOL WINAPI N_##name##W(HMENU m, UINT at, BOOL pos, const MENUITEMINFOW *i) \
{ \
    MENUITEMINFOA a; \
    memcpy(&a, i, sizeof a); \
    if (ItemText(i)) a.dwTypeData = Narrow((W *)i->dwTypeData); \
    const BOOL r = name##A(m, at, pos, &a); \
    if (ItemText(i)) Drop(a.dwTypeData); \
    return r; \
}
MENU_ITEM(InsertMenuItem)
MENU_ITEM(SetMenuItemInfo)
BOOL WINAPI N_GetMenuItemInfoW(HMENU m, UINT at, BOOL pos, MENUITEMINFOW *i)
{
    W *to = (W *)i->dwTypeData;
    const U room = i->cch;
    if (!(i->fMask & MIIM_TYPE)) return GetMenuItemInfoA(m, at, pos, (MENUITEMINFOA *)i);
    char *t = to ? Take(room + 1) : 0;
    i->dwTypeData = (LPWSTR)t;
    const BOOL r = GetMenuItemInfoA(m, at, pos, (MENUITEMINFOA *)i);
    if (r && ItemText(i))
    {
        i->dwTypeData = (LPWSTR)to;
        if (to) WideCopy(to, t, room);
    }
    else if (!r) i->dwTypeData = (LPWSTR)to;
    Drop(t);
    return r;
}
int WINAPI N_CopyAcceleratorTableW(HACCEL h, ACCEL *a, int n)
{
    n = CopyAcceleratorTableA(h, a, n);
    for (int i = 0; a && i < n; ++i) if (!(a[i].fVirt & FVIRTKEY)) a[i].key = (WORD)CharW(a[i].key);
    return n;
}
int WINAPI N_DrawTextExW(HDC d, W *s, int n, RECT *r, UINT f, DRAWTEXTPARAMS *p)
{
    char *t = NarrowN(s, n < 0 ? LenW(s) : (U)n);
    n = DrawTextExA(d, t, Len(t) < (U)n ? (U)n : Len(t), r, f, p);
    Drop(t);
    return n;
}
BOOL WINAPI N_DrawStateW(HDC d, HBRUSH b, DRAWSTATEPROC p, LPARAM l, WPARAM w, int x, int y, int cx, int cy, UINT f)
{
    if ((f & 15) != DST_TEXT && (f & 15) != DST_PREFIXTEXT) return DrawStateA(d, b, p, l, w, x, y, cx, cy, f);
    char *t = NarrowN((W *)l, w ? w : LenW((W *)l));
    const BOOL r = DrawStateA(d, b, p, (LPARAM)t, Len(t), x, y, cx, cy, f);
    Drop(t);
    return r;
}
BOOL WINAPI DrawCaptionTempA(HWND, HDC, const RECT *, HFONT, HICON, const char *, UINT);
BOOL WINAPI N_DrawCaptionTempW(HWND h, HDC d, const RECT *r, HFONT f, HICON i, const W *s, UINT u)
{
    char *t = Narrow(s);
    const BOOL ok = DrawCaptionTempA(h, d, r, f, i, t, u);
    Drop(t);
    return ok;
}

// ---------------------------------------------------------------- the shell
// NT has one desktop here and no window that stands still for its keeper.
static HWND progman, taskman;
BOOL WINAPI N_IsHungAppWindow(HWND h) { (void)h; return FALSE; }
BOOL WINAPI N_SetShellWindowEx(HWND h, HWND list) { (void)list; return SetShellWindow(h); }
BOOL WINAPI N_SetProgmanWindow(HWND h) { progman = h; return TRUE; }
HWND WINAPI N_GetProgmanWindow(void) { return progman; }
BOOL WINAPI N_SetTaskmanWindow(HWND h) { taskman = h; return TRUE; }
HWND WINAPI N_GetTaskmanWindow(void) { return taskman; }
HKL WINAPI N_LoadKeyboardLayoutEx(HKL old, const W *name, UINT f) { (void)old; return (HKL)N_LoadKeyboardLayoutW((U)name, f); }
// The shell's window hears of new, gone and active windows by the message
// SHELLHOOK, as on Windows 98: 1 a listener more, 0 a listener less.
static BOOL ShellHook(HWND h, U on)
{
    BOOL (WINAPI *f)(HWND, U) = (void *)GetProcAddress(GetModuleHandleA("USER32.DLL"), "RegisterShellHook");
    return f && f(h, on);
}
BOOL WINAPI N_RegisterShellHookWindow(HWND h) { return ShellHook(h, 1); }
BOOL WINAPI N_DeregisterShellHookWindow(HWND h) { return ShellHook(h, 0); }

// The icons of a file: an .ICO, a program of 32 bits or one of 16.
static HICON IconOf(const BYTE *dir, const BYTE *file, U size, U ne, U shift, HMODULE m, int cx, int cy, UINT *id)
{
    const int n = LookupIconIdFromDirectoryEx((BYTE *)dir, TRUE, cx, cy, LR_DEFAULTCOLOR);
    if (!n) return 0;
    if (id) *id = n;
    if (m)
    {
        HRSRC r = FindResourceA(m, MAKEINTRESOURCEA(n), (LPCSTR)RT_ICON);
        return r ? CreateIconFromResourceEx(LoadResource(m, r), SizeofResource(m, r), TRUE, 0x30000, cx, cy, 0) : 0;
    }
    for (U t = ne; t + 8 <= size && *(W *)(file + t); t += 8 + *(W *)(file + t + 2) * 12)
        if (*(W *)(file + t) == 0x8003)
            for (U i = 0; i < *(W *)(file + t + 2) && t + 20 + i * 12 <= size; ++i)
            {
                const W *r = (const W *)(file + t + 8 + i * 12);
                const U at = (U)r[0] << shift, len = (U)r[1] << shift;
                if (r[3] == (0x8000 | n) && at < size && len <= size - at) return CreateIconFromResourceEx((BYTE *)file + at, len, TRUE, 0x30000, cx, cy, 0);
            }
    return 0;
}
typedef struct { int skip, want; U total; char *names[1]; } Groups;
static BOOL CALLBACK Group(HMODULE m, const char *type, char *name, LONG_PTR l)
{
    (void)m; (void)type;
    Groups *g = (Groups *)l;
    const int i = (int)g->total++ - g->skip;
    if (i >= 0 && i < g->want) { char *t = name; if (HERE(name)) { t = Take(Len(name) + 1); memcpy(t, name, Len(name)); } g->names[i] = t; }
    return TRUE;
}
static U FileIcons(const char *path, const BYTE *f, U size, int at, int cx, int cy, HICON *icons, UINT *ids, U n)
{
    U got = 0;
    if (size > 22 && !*(W *)f && *(W *)(f + 2) == 1)
    {
        if (!icons) return 1;
        icons[0] = at ? 0 : LoadImageA(0, path, IMAGE_ICON, cx, cy, LR_LOADFROMFILE);
        if (ids) ids[0] = 0;
        return icons[0] ? 1 : 0;
    }
    const U head = size > 64 && *(W *)f == 0x5a4d ? *(U *)(f + 60) : size;
    if (head > size - 64) return 0;
    if (*(U *)(f + head) == 0x4550)
    {
        HMODULE m = LoadLibraryExA(path, 0, LOAD_LIBRARY_AS_DATAFILE);
        if (!m) return 0;
        Groups *g = (Groups *)Take(sizeof *g + n * 4);
        // A negative number is the name of one icon, not a place in the list.
        g->skip = at < 0 ? 0 : at; g->want = at < 0 ? 0 : (int)n;
        EnumResourceNamesA(m, (LPCSTR)RT_GROUP_ICON, Group, (LONG_PTR)g);
        if (at < 0) { g->names[0] = (char *)(U)-at; g->want = 1; }
        for (int i = 0; icons && i < g->want; ++i)
        {
            HRSRC r = g->names[i] ? FindResourceA(m, g->names[i], (LPCSTR)RT_GROUP_ICON) : 0;
            if (r && (icons[i] = IconOf(LoadResource(m, r), 0, 0, 0, 0, m, cx, cy, ids ? ids + i : 0))) got = i + 1;
            if (at >= 0) Drop(g->names[i]);
        }
        if (!icons) got = g->total;
        Drop(g);
        FreeLibrary(m);
        return got;
    }
    if (*(W *)(f + head) != 0x454e) return 0;
    const U table = head + *(W *)(f + head + 36), shift = table + 2 <= size ? *(W *)(f + table) : 0;
    if (shift > 15) return 0;
    for (U t = table + 2; t + 8 <= size && *(W *)(f + t); t += 8 + *(W *)(f + t + 2) * 12)
    {
        const U count = *(W *)(f + t + 2);
        if (*(W *)(f + t) != 0x800e) continue;
        if (!icons) return count;
        for (U i = 0, found = 0; i < count && t + 20 + i * 12 <= size && found < n; ++i)
        {
            const W *r = (const W *)(f + t + 8 + i * 12);
            const U from = (U)r[0] << shift;
            if (at < 0 ? r[3] != (0x8000 | (W)-at) : (int)i < at) continue;
            if (from < size && (icons[found] = IconOf(f + from, f, size, table + 2, shift, 0, cx, cy, ids ? ids + found : 0))) got = found + 1;
            ++found;
        }
    }
    return got;
}
UINT WINAPI PrivateExtractIconsA(const char *file, int at, int cx, int cy, HICON *icons, UINT *ids, UINT n, UINT f)
{
    char path[MAX_PATH], full[MAX_PATH], *leaf;
    U r = 0;
    (void)f;
    if (icons) memset(icons, 0, n * sizeof *icons);
    if (!ExpandEnvironmentStringsA(file, path, sizeof path)) return 0;
    if (!SearchPathA(0, path, ".exe", sizeof full, full, &leaf)) return 0;
    HANDLE h = CreateFileA(full, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    const U size = GetFileSize(h, 0);
    HANDLE m = size > 22 ? CreateFileMappingA(h, 0, PAGE_READONLY, 0, 0, 0) : 0;
    const BYTE *p = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : 0;
    if (p) { r = FileIcons(full, p, size, at, cx & 0xffff, cy & 0xffff, icons, ids, n); UnmapViewOfFile(p); }
    if (m) CloseHandle(m);
    CloseHandle(h);
    return r;
}
UINT WINAPI N_PrivateExtractIconsA(const char *file, int at, int cx, int cy, HICON *icons, UINT *ids, UINT n, UINT f) { return PrivateExtractIconsA(file, at, cx, cy, icons, ids, n, f); }
UINT WINAPI N_PrivateExtractIconsW(const W *file, int at, int cx, int cy, HICON *icons, UINT *ids, UINT n, UINT f)
{
    char *t = Narrow(file);
    const UINT r = PrivateExtractIconsA(t, at, cx, cy, icons, ids, n, f);
    Drop(t);
    return r;
}
UINT WINAPI N_PrivateExtractIconExA(const char *file, int at, HICON *large, HICON *small, UINT n)
{
    if (at == -1 || (!large && !small)) return PrivateExtractIconsA(file, 0, 0, 0, 0, 0, 0, 0);
    UINT r = 0;
    if (large) r = PrivateExtractIconsA(file, at, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), large, 0, n, 0);
    if (small) r = PrivateExtractIconsA(file, at, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), small, 0, n, 0);
    return r;
}
UINT WINAPI N_PrivateExtractIconExW(const W *file, int at, HICON *large, HICON *small, UINT n)
{
    char *t = Narrow(file);
    const UINT r = N_PrivateExtractIconExA(t, at, large, small, n);
    Drop(t);
    return r;
}

// ------------------------------------------------- the display, the desktops
// A DEVMODE has two names of 32 characters: at 0 and, after 38 bytes, at 70.
static void ModeW(DEVMODEW *w, const DEVMODEA *a)
{
    const U size = w->dmSize, rest = sizeof *a - 70;
    WideCopy((W *)w->dmDeviceName, (char *)a->dmDeviceName, 32);
    memcpy((char *)w + 64, (char *)a + 32, 38);
    WideCopy((W *)w->dmFormName, (char *)a->dmFormName, 32);
    memcpy((char *)w + 166, (char *)a + 102, size >= 166 + rest - 32 ? rest - 32 : size > 166 ? size - 166 : 18);
    w->dmSize = size ? size : 184;
}
static void ModeA(DEVMODEA *a, const DEVMODEW *w)
{
    memset(a, 0, sizeof *a);
    ToA((char *)a->dmDeviceName, 31, (W *)w->dmDeviceName, 31);
    memcpy((char *)a + 32, (char *)w + 64, 38);
    ToA((char *)a->dmFormName, 31, (W *)w->dmFormName, 31);
    const U rest = w->dmSize > 166 ? w->dmSize - 166 : 0;
    memcpy((char *)a + 102, (char *)w + 166, rest < sizeof *a - 102 ? rest : sizeof *a - 102);
    a->dmSize = sizeof *a;
    a->dmDriverExtra = 0;
}
BOOL WINAPI N_EnumDisplaySettingsW(const W *s, DWORD i, DEVMODEW *w)
{
    DEVMODEA a;
    memset(&a, 0, sizeof a);
    a.dmSize = sizeof a;
    char *t = Narrow(s);
    const BOOL r = EnumDisplaySettingsA(t, i, &a);
    Drop(t);
    // The core leaves the refresh rate empty; NT's Settings page calls that
    // "0 Hertz, Interlaced".
    if (r && !a.dmDisplayFrequency) { a.dmDisplayFrequency = 60; a.dmFields |= DM_DISPLAYFREQUENCY; }
    // A mode of the list speaks of size, colours, flags and refresh rate only;
    // the Settings page of Windows 2000 calls anything else invalid.
    if (r && i < 0xfffffffe) { a.dmFields &= 0x7c0000; a.dmDisplayFlags &= 4; }
    if (r) ModeW(w, &a);
    return r;
}
// The Display panel of Windows 2000 asks with CDS_RAWMODE (40h), a flag that
// Windows 98 refuses; the core's list of modes has nothing hidden.
LONG WINAPI N_ChangeDisplaySettingsExA(const char *s, DEVMODEA *a, HWND h, DWORD f, void *p) { return ChangeDisplaySettingsExA(s, a, h, f & ~0x40u, p); }
LONG WINAPI N_ChangeDisplaySettingsA(DEVMODEA *a, DWORD f) { return ChangeDisplaySettingsA(a, f & ~0x40u); }
LONG WINAPI N_ChangeDisplaySettingsExW(const W *s, DEVMODEW *w, HWND h, DWORD f, void *p)
{
    DEVMODEA a;
    char *t = Narrow(s);
    if (w) ModeA(&a, w);
    const LONG r = N_ChangeDisplaySettingsExA(t, w ? &a : 0, h, f, p);
    Drop(t);
    return r;
}
LONG WINAPI N_ChangeDisplaySettingsW(DEVMODEW *w, DWORD f) { return N_ChangeDisplaySettingsExW(0, w, 0, f, 0); }
BOOL WINAPI N_EnumDisplayDevicesW(const W *of, DWORD i, DISPLAY_DEVICEW *w, DWORD f)
{
    const U room = w->cb;
    DISPLAY_DEVICEA a;
    if (of)
    {
        // The monitors of a display: one.
        if (i) return FALSE;
        WideCopy((W *)w->DeviceName, "\\\\.\\DISPLAY1\\Monitor0", 32);
        WideCopy((W *)w->DeviceString, "Default Monitor", 128);
        w->StateFlags = 3; // active, attached
    }
    else
    {
        memset(&a, 0, sizeof a);
        a.cb = sizeof a;
        if (!EnumDisplayDevicesA(0, i, &a, f)) return FALSE;
        WideCopy((W *)w->DeviceName, a.DeviceName, 32);
        WideCopy((W *)w->DeviceString, a.DeviceString, 128);
        w->StateFlags = a.StateFlags;
    }
    if (room >= 584) *(W *)w->DeviceID = 0;
    if (room >= 840) WideCopy((W *)w->DeviceKey, "\\Registry\\Machine\\System\\CurrentControlSet\\Services\\neont4\\Device0", 128);
    return TRUE;
}
// One window station and one desktop; their handles are those of the core.
HDESK WINAPI N_OpenDesktopW(const W *s, DWORD f, BOOL in, DWORD a) { (void)s; (void)f; (void)in; (void)a; return GetThreadDesktop(GetCurrentThreadId()); }
HDESK WINAPI N_CreateDesktopW(const W *s, const W *d, void *m, DWORD f, DWORD a, void *p) { (void)s; (void)d; (void)m; (void)f; (void)a; (void)p; return GetThreadDesktop(GetCurrentThreadId()); }
HWINSTA WINAPI N_OpenWindowStationW(const W *s, BOOL in, DWORD a) { (void)s; (void)in; (void)a; return GetProcessWindowStation(); }
HWINSTA WINAPI N_CreateWindowStationW(const W *s, DWORD f, DWORD a, void *p) { (void)s; (void)f; (void)a; (void)p; return GetProcessWindowStation(); }
typedef BOOL (CALLBACK *NameFound)(const W *, LPARAM);
BOOL WINAPI N_EnumWindowStationsW(NameFound p, LPARAM l) { return p((const W *)L"WinSta0", l); }
BOOL WINAPI N_EnumDesktopsW(HWINSTA h, NameFound p, LPARAM l) { (void)h; return p((const W *)L"Default", l); }
BOOL WINAPI N_SetUserObjectInformationW(HANDLE h, int what, void *b, DWORD n) { (void)h; (void)what; (void)b; (void)n; return TRUE; }

// ---------------------------------------------------------------------- DDE
UINT WINAPI N_DdeInitializeW(DWORD *id, PFNCALLBACK p, DWORD f, DWORD z) { return DdeInitializeA(id, p, f, z); }
HSZ WINAPI N_DdeCreateStringHandleW(DWORD id, const W *s, int page)
{
    (void)page;
    char *t = Narrow(s);
    HSZ r = DdeCreateStringHandleA(id, t, CP_WINANSI);
    Drop(t);
    return r;
}
DWORD WINAPI N_DdeQueryStringW(DWORD id, HSZ h, W *b, DWORD n, int page)
{
    (void)page;
    const DWORD k = DdeQueryStringA(id, h, 0, 0, CP_WINANSI);
    if (!b || !n) return k;
    char *t = Take(k + 1);
    DdeQueryStringA(id, h, t, k + 1, CP_WINANSI);
    WideCopy(b, t, n);
    Drop(t);
    return k < n ? k : n - 1;
}

// -------------------------------------------------------------- fonts, files
typedef struct { FONTENUMPROCW next; LPARAM l; } FontsEx;
static int CALLBACK FontFoundEx(const LOGFONTA *a, const TEXTMETRICA *m, DWORD type, LPARAM l)
{
    // ENUMLOGFONTEX has the name of the script after the style; a TrueType
    // font's NEWTEXTMETRICEX its signature.
    FontsEx *f = (FontsEx *)l;
    const ENUMLOGFONTEXA *x = (const ENUMLOGFONTEXA *)a;
    ENUMLOGFONTEXW w;
    NEWTEXTMETRICEXW t;
    memset(&w, 0, sizeof w); memset(&t, 0, sizeof t);
    FontW(&w.elfLogFont, a);
    WideCopy((W *)w.elfFullName, (char *)x->elfFullName, 64);
    WideCopy((W *)w.elfStyle, (char *)x->elfStyle, 32);
    WideCopy((W *)w.elfScript, (char *)x->elfScript, 32);
    MetricsW((TEXTMETRICW *)&t, m);
    if (type & TRUETYPE_FONTTYPE)
    {
        const NEWTEXTMETRICEXA *n = (const NEWTEXTMETRICEXA *)m;
        memcpy(&t.ntmTm.ntmFlags, &n->ntmTm.ntmFlags, 16);
        memcpy(&t.ntmFontSig, &n->ntmFontSig, sizeof t.ntmFontSig);
    }
    return f->next(&w.elfLogFont, (TEXTMETRICW *)&t, type, f->l);
}
int WINAPI N_EnumFontFamiliesExW(HDC d, const LOGFONTW *w, FONTENUMPROCW p, LPARAM l, DWORD z)
{
    FontsEx f = {p, l};
    LOGFONTA a;
    FontA(&a, w);
    return EnumFontFamiliesExA(d, &a, FontFoundEx, (LPARAM)&f, z);
}
HDC WINAPI N_CreateEnhMetaFileW(HDC d, const W *file, const RECT *r, const W *about)
{
    // Two strings and an empty one: the program and the picture.
    char *t = Narrow(file), *b = 0;
    if (about) { const U n = LenW(about) + 1, k = LenW(about + n) + 2; b = NarrowN(about, n + k); }
    HDC h = CreateEnhMetaFileA(d, t, r, b);
    Drop(t); Drop(b);
    return h;
}
BOOL WINAPI N_CopyFileExW(const W *a, const W *b, void *progress, void *l, BOOL *stop, DWORD f)
{
    // Without the reports on the way.
    (void)progress; (void)l; (void)stop;
    return N_CopyFileW((U)a, (U)b, f & 1);
}
BOOL WINAPI N_GetStringTypeExW(LCID l, DWORD type, const W *s, int n, W *out) { (void)l; return N_GetStringTypeW(type, s, n, out); }
BOOL WINAPI N_DefineDosDeviceW(DWORD f, const W *s, const W *path)
{
    char *t = Narrow(s), *p = Narrow(path);
    const BOOL r = DefineDosDeviceA(f, t, p);
    Drop(t); Drop(p);
    return r;
}

// The lists of the country settings give each text to a function; that of the
// caller stands in a variable of the thread's stack, found through the slot.
typedef BOOL (CALLBACK *TextFound)(const W *);
static DWORD slot = TLS_OUT_OF_INDEXES;
static BOOL CALLBACK TextA(char *s)
{
    W *t = Widen(s);
    const BOOL r = ((TextFound)TlsGetValue(slot))(t);
    Drop(t);
    return r;
}
static void *Before(TextFound p)
{
    if (slot == TLS_OUT_OF_INDEXES) slot = TlsAlloc();
    void *was = TlsGetValue(slot);
    TlsSetValue(slot, p);
    return was;
}
#define LISTED(name, pars, args) BOOL WINAPI N_##name##W pars { void *was = Before(p); const BOOL r = name##A args; TlsSetValue(slot, was); return r; }
LISTED(EnumDateFormats, (TextFound p, LCID l, DWORD f), (TextA, l, f))
LISTED(EnumTimeFormats, (TextFound p, LCID l, DWORD f), (TextA, l, f))
LISTED(EnumCalendarInfo, (TextFound p, LCID l, CALID c, CALTYPE t), (TextA, l, c, t))
LISTED(EnumSystemLocales, (TextFound p, DWORD f), (TextA, f))
typedef struct { ENUMRESNAMEPROCW next; LONG l; } Names;
static BOOL CALLBACK NameA(HMODULE m, const char *type, char *name, LONG_PTR l)
{
    Names *n = (Names *)l;
    W *a = Widen(type), *b = Widen(name);
    const BOOL r = n->next(m, (LPCWSTR)a, (LPWSTR)b, n->l);
    Drop(a); Drop(b);
    return r;
}
BOOL WINAPI N_EnumResourceNamesW(HMODULE m, const W *type, ENUMRESNAMEPROCW p, LONG l)
{
    Names n = {p, l};
    char *t = Narrow(type);
    const BOOL r = EnumResourceNamesA(m, t, NameA, (LONG_PTR)&n);
    Drop(t);
    return r;
}

// -------------------------------------------------------------- the console
#define CONSOLE_INPUT(name) BOOL WINAPI N_##name##W(HANDLE h, INPUT_RECORD *b, DWORD n, DWORD *got) \
{ \
    const BOOL r = name##A(h, b, n, got); \
    for (DWORD i = 0; r && i < *got; ++i) \
        if (b[i].EventType == KEY_EVENT) b[i].Event.KeyEvent.uChar.UnicodeChar = (WCHAR)CharW((BYTE)b[i].Event.KeyEvent.uChar.AsciiChar); \
    return r; \
}
CONSOLE_INPUT(PeekConsoleInput)
CONSOLE_INPUT(ReadConsoleInput)
BOOL WINAPI N_ReadConsoleInputExW(HANDLE h, INPUT_RECORD *b, DWORD n, DWORD *got, WORD f)
{
    // 1 leaves the input where it is, 2 does not wait for it.
    if (f & 1) return N_PeekConsoleInputW(h, b, n, got);
    if ((f & 2) && (!N_PeekConsoleInputW(h, b, 1, got) || !*got)) { *got = 0; return TRUE; }
    return N_ReadConsoleInputW(h, b, n, got);
}
BOOL WINAPI N_VerifyConsoleIoHandle(HANDLE h) { DWORD m; return GetConsoleMode(h, &m); }
BOOL WINAPI N_FillConsoleOutputCharacterW(HANDLE h, WCHAR c, DWORD n, COORD at, DWORD *done) { return FillConsoleOutputCharacterA(h, (char)CharA(c), n, at, done); }
BOOL WINAPI N_ScrollConsoleScreenBufferW(HANDLE h, const SMALL_RECT *r, const SMALL_RECT *clip, COORD to, const CHAR_INFO *c)
{
    CHAR_INFO a = *c;
    a.Char.UnicodeChar = 0;
    a.Char.AsciiChar = (char)CharA(c->Char.UnicodeChar);
    return ScrollConsoleScreenBufferA(h, r, clip, to, &a);
}

// ---------------------------------------------------------------- the sound
BOOL WINAPI N_PlaySoundW(const W *s, HMODULE m, DWORD f)
{
    // A sound in memory or a number is no name.
    char *t = f & SND_MEMORY || (f & SND_RESOURCE) == SND_RESOURCE ? (char *)s : Narrow(s);
    const BOOL r = PlaySoundA(t, m, f);
    if (t != (char *)s) Drop(t);
    return r;
}
// The names of a mixer: of the device, of a line and its target, of a control.
UINT WINAPI N_mixerGetDevCapsW(UINT id, MIXERCAPSW *w, UINT n)
{
    MIXERCAPSA a;
    MIXERCAPSW t;
    const UINT r = mixerGetDevCapsA(id, &a, sizeof a);
    if (r) return r;
    memset(&t, 0, sizeof t);
    t.wMid = a.wMid; t.wPid = a.wPid; t.vDriverVersion = a.vDriverVersion;
    WideCopy((W *)t.szPname, a.szPname, 32);
    t.fdwSupport = a.fdwSupport; t.cDestinations = a.cDestinations;
    memcpy(w, &t, n < sizeof t ? n : sizeof t);
    return 0;
}
UINT WINAPI N_mixerGetLineInfoW(HMIXEROBJ h, MIXERLINEW *w, DWORD f)
{
    MIXERLINEA a;
    memset(&a, 0, sizeof a);
    memcpy(&a, w, 48);
    a.cbStruct = sizeof a;
    a.Target.dwType = w->Target.dwType;
    a.Target.wMid = w->Target.wMid; a.Target.wPid = w->Target.wPid; a.Target.vDriverVersion = w->Target.vDriverVersion;
    ToA(a.Target.szPname, 31, (W *)w->Target.szPname, 31);
    const UINT r = mixerGetLineInfoA(h, &a, f);
    if (r) return r;
    memcpy((char *)w + 4, (char *)&a + 4, 44);
    WideCopy((W *)w->szShortName, a.szShortName, 16);
    WideCopy((W *)w->szName, a.szName, 64);
    memcpy(&w->Target, &a.Target, 16);
    WideCopy((W *)w->Target.szPname, a.Target.szPname, 32);
    return 0;
}
UINT WINAPI N_mixerGetLineControlsW(HMIXEROBJ h, MIXERLINECONTROLSW *w, DWORD f)
{
    MIXERLINECONTROLSA a;
    memcpy(&a, w, sizeof a);
    a.cbmxctrl = sizeof(MIXERCONTROLA);
    MIXERCONTROLA *c = (MIXERCONTROLA *)Take(a.cControls * sizeof *c);
    a.pamxctrl = c;
    const UINT r = mixerGetLineControlsA(h, &a, f);
    if (!r)
    {
        w->dwLineID = a.dwLineID; w->cControls = a.cControls;
        for (U i = 0; i < a.cControls; ++i)
        {
            MIXERCONTROLW *o = (MIXERCONTROLW *)((char *)w->pamxctrl + i * w->cbmxctrl);
            memcpy(o, c + i, 20);
            o->cbStruct = sizeof *o;
            WideCopy((W *)o->szShortName, c[i].szShortName, 16);
            WideCopy((W *)o->szName, c[i].szName, 64);
            memcpy(&o->Bounds, &c[i].Bounds, sizeof o->Bounds + sizeof o->Metrics);
        }
    }
    Drop(c);
    return r;
}
UINT WINAPI N_mixerGetControlDetailsW(HMIXEROBJ h, MIXERCONTROLDETAILS *w, DWORD f)
{
    if ((f & MIXER_GETCONTROLDETAILSF_QUERYMASK) != MIXER_GETCONTROLDETAILSF_LISTTEXT) return mixerGetControlDetailsA(h, w, f);
    MIXERCONTROLDETAILS a = *w;
    const U n = (w->cChannels ? w->cChannels : 1) * (w->cMultipleItems ? w->cMultipleItems : 1);
    MIXERCONTROLDETAILS_LISTTEXTA *t = (void *)Take(n * sizeof *t);
    a.cbDetails = sizeof *t; a.paDetails = t;
    const UINT r = mixerGetControlDetailsA(h, &a, f);
    for (U i = 0; !r && i < n; ++i)
    {
        MIXERCONTROLDETAILS_LISTTEXTW *o = (MIXERCONTROLDETAILS_LISTTEXTW *)w->paDetails + i;
        o->dwParam1 = t[i].dwParam1; o->dwParam2 = t[i].dwParam2;
        WideCopy((W *)o->szName, t[i].szName, 64);
    }
    Drop(t);
    return r;
}
// MCI: which of the fields of a command are strings follows from the command
// and its flags. A string comes back only from MCI_INFO.
MCIERROR WINAPI N_mciSendCommandW(MCIDEVICEID id, UINT m, DWORD_PTR f, DWORD_PTR p)
{
    U a[16], text = 0;
    if (!p) return mciSendCommandA(id, m, f, p);
    U *w = (U *)p;
    if (m == MCI_OPEN)
    {
        if ((f & MCI_OPEN_TYPE) && !(f & MCI_OPEN_TYPE_ID)) text |= 4;
        if ((f & MCI_OPEN_ELEMENT) && !(f & MCI_OPEN_ELEMENT_ID)) text |= 8;
        if (f & MCI_OPEN_ALIAS) text |= 16;
    }
    else if (m == MCI_SAVE || m == MCI_LOAD) text = f & 0x100 ? 2 : 0;
    else if (m == MCI_INFO)
    {
        char *t = Take(w[2] + 1);
        a[0] = w[0]; a[1] = (U)t; a[2] = w[2];
        const MCIERROR r = mciSendCommandA(id, m, f, (DWORD_PTR)a);
        if (!r) WideCopy((W *)w[1], t, w[2]);
        Drop(t);
        return r;
    }
    if (!text) return mciSendCommandA(id, m, f, p);
    const U n = m == MCI_OPEN ? 5 : 2;
    memcpy(a, w, n * 4);
    for (U i = 0; i < n; ++i) if (text & 1u << i) a[i] = (U)Narrow((W *)a[i]);
    const MCIERROR r = mciSendCommandA(id, m, f, (DWORD_PTR)a);
    for (U i = 0; i < n; ++i) if (text & 1u << i) Drop((void *)a[i]); else w[i] = a[i];
    return r;
}

// ---------------------------------------------------------------- the rest
U WINAPI RtlNtStatusToDosError(U);
U WINAPI N_LsaNtStatusToWinError(U s) { return RtlNtStatusToDosError(s); }
BOOL WINAPI N_EnumServiceGroupW(U a, U b, U c, U d, U e, U f, U g, U h, U i) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)i; SetLastError(ERROR_CALL_NOT_IMPLEMENTED); return FALSE; }
HANDLE WINAPI N_CreateEventW(SECURITY_ATTRIBUTES *a, BOOL manual, BOOL set, const W *name)
{
    // NT's service manager sets this one when the services run; the shell waits
    // a minute for it. Without a service manager there is nothing to wait for.
    char *t = NarrowObject(name);
    HANDLE h = CreateEventA(a, manual, set || (HERE(t) && !lstrcmpA(t, "ScmCreatedEvent")), t);
    const U e = GetLastError();
    Drop(t);
    SetLastError(e);
    return h;
}
