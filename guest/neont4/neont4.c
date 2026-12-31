// SPDX-License-Identifier: GPL-2.0-or-later
// NEONT4.DLL: what Windows NT 4.0 has and the core of Neo98 has not.
// Neo98's KERNEL32, USER32, GDI32 and ADVAPI32 are those of Windows 98, where
// most Unicode functions only answer ERROR_CALL_NOT_IMPLEMENTED. The programs
// of NT are Unicode programs. The loader binds such an import of theirs to the
// function of the same name here, which turns strings into the ANSI code page,
// calls the core and turns the answer back. Characters outside the code page
// are lost on the way.
// NTDLL.DLL stays the original of NT, except for what needs NT's kernel or its
// heap: those functions are here too.
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0501
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <tlhelp32.h>
#include <stdarg.h>
typedef unsigned U;
typedef unsigned short W;
#define HERE(p) ((U)(p) >= 0x10000)
#ifndef STATUS_NOT_IMPLEMENTED
#define STATUS_NOT_IMPLEMENTED 0xc0000002
#endif

void *memset(void *d, int c, size_t n) { char *p = d; while (n--) *p++ = (char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { char *p = d; const char *q = s; while (n--) *p++ = *q++; return d; }
static U Len(const char *s) { U n = 0; while (s[n]) ++n; return n; }
static U LenW(const W *s) { U n = 0; while (s[n]) ++n; return n; }
static char *Take(U n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n ? n : 1); }
static void Drop(const void *p) { if (HERE(p)) HeapFree(GetProcessHeap(), 0, (void *)p); }
static U ToA(char *d, U room, const W *s, U n) { return n ? WideCharToMultiByte(CP_ACP, 0, (LPCWSTR)s, n, d, room, 0, 0) : 0; }
static U ToW(W *d, U room, const char *s, U n) { return n ? MultiByteToWideChar(CP_ACP, 0, s, n, (LPWSTR)d, room) : 0; }
// A string as ANSI; a number in place of a string (a resource, an atom) as it is.
static char *NarrowN(const W *s, U n)
{
    char *t = Take(n * 2 + 2);
    if (t) ToA(t, n * 2 + 1, s, n);
    return t;
}
static char *Narrow(const W *s) { return HERE(s) ? NarrowN(s, LenW(s)) : (char *)s; }
// The name of an event, mutex and the like, without the session Windows 2000
// may put before it: there is only one here.
static char *NarrowObject(const W *s)
{
    char *t = Narrow(s);
    if (!HERE(t)) return t;
    int skip = 0;
    static const char *const place[] = {"Global\\", "Local\\"};
    for (int k = 0; k < 2 && !skip; ++k)
    {
        int i = 0;
        while (place[k][i] && place[k][i] == t[i]) ++i;
        if (!place[k][i]) skip = i;
    }
    if (skip) { int i = 0; do t[i] = t[i + skip]; while (t[i++]); }
    return t;
}
static W *Widen(const char *s)
{
    if (!HERE(s)) return (W *)s;
    const U n = Len(s);
    W *t = (W *)Take(n * 2 + 2);
    if (t) ToW(t, n, s, n);
    return t;
}
static void WideCopy(W *d, const char *s, U room)
{
    if (!room) return;
    U n = Len(s);
    if (n >= room) n = room - 1;
    d[ToW(d, room - 1, s, n)] = 0;
}
// A list of strings with an empty one at its end, or one string: `r` characters.
static void WideList(W *d, const char *s, U room, U r)
{
    U n = r + 2 < room ? r + 2 : room;
    ToW(d, room, s, n);
    if (r < room) d[r] = 0; else d[room - 1] = 0;
}
// The compiler puts a trap in place of a call through another type unless the
// address is a value it knows nothing of.
static inline void *Hidden(void *p) { __asm__("" : "+r"(p)); return p; }
#define Plain(f) Hidden((void *)f)
// An NTSTATUS as a BOOL.
static BOOL Passed(U status)
{
    if (!(status & 0x80000000)) return TRUE;
    SetLastError(status == 0xc0000023 ? ERROR_INSUFFICIENT_BUFFER : status == 0xc0000002 ? ERROR_CALL_NOT_IMPLEMENTED : ERROR_INVALID_PARAMETER);
    return FALSE;
}
#include "simple.inc"

// ------------------------------------------------------------------ windows
// A window procedure of a Unicode program is registered as a few bytes of code
// that push its address and jump to FromAnsi. A procedure of an ANSI class that
// a Unicode program asks for comes back as the same kind of code for ToAnsi.
typedef LRESULT (WINAPI *Proc)(HWND, UINT, WPARAM, LPARAM);
#pragma pack(push, 1)
typedef struct { BYTE pop; BYTE push; U target; BYTE back; BYTE jump; U to; U mark; } Bridge;
#pragma pack(pop)
#define MARK_A 0x4133544eu // the target is a Unicode procedure
#define MARK_W 0x5733544eu // the target is an ANSI procedure
static Bridge *bridges;
static U bridge_count;
static CRITICAL_SECTION guard;
enum { BridgeMax = 65536 / sizeof(Bridge) };
static LRESULT WINAPI FromAnsi(Proc, HWND, UINT, WPARAM, LPARAM);
static LRESULT WINAPI ToAnsi(Proc, HWND, UINT, WPARAM, LPARAM);
static Bridge *IsBridge(U p)
{
    return bridges && p >= (U)bridges && p < (U)(bridges + bridge_count) && !((p - (U)bridges) % sizeof(Bridge)) ? (Bridge *)p : 0;
}
static U Bridged(U target, U mark)
{
    if (!HERE(target)) return target;
    Bridge *b = IsBridge(target);
    if (b) return b->mark == mark ? target : b->target;
    EnterCriticalSection(&guard);
    if (!bridges) bridges = VirtualAlloc(0, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    U i = 0;
    while (i < bridge_count && (bridges[i].target != target || bridges[i].mark != mark)) ++i;
    if (i == bridge_count && bridges && i < BridgeMax)
    {
        b = bridges + i;
        b->pop = 0x58; b->push = 0x68; b->target = target; b->back = 0x50; b->jump = 0xe9;
        b->to = (mark == MARK_A ? (U)FromAnsi : (U)ToAnsi) - (U)&b->mark;
        b->mark = mark;
        FlushInstructionCache(GetCurrentProcess(), b, sizeof *b);
        ++bridge_count;
    }
    LeaveCriticalSection(&guard);
    return bridges && i < bridge_count ? (U)(bridges + i) : target;
}
#define ANSI_OF(p) Bridged((U)(p), MARK_A)
#define WIDE_OF(p) Bridged((U)(p), MARK_W)

// Do the items of this list hold strings, or numbers of the program?
static BOOL Strings(HWND h, UINT m)
{
    const U style = GetWindowLongA(h, GWL_STYLE);
    return !(style & 0x30) || (style & (m >= 0x180 ? LBS_HASSTRINGS : CBS_HASSTRINGS));
}
enum { Raw, In, Out, OutList, OutLine, Char, Create, Mdi };
static int Kind(HWND h, UINT m)
{
    switch (m)
    {
    case WM_SETTEXT: case WM_WININICHANGE: case WM_DEVMODECHANGE: case EM_REPLACESEL: case LB_DIR: case CB_DIR: case 0x196: return In;
    case LB_ADDSTRING: case LB_INSERTSTRING: case LB_SELECTSTRING: case LB_FINDSTRING: case LB_FINDSTRINGEXACT:
    case CB_ADDSTRING: case CB_INSERTSTRING: case CB_FINDSTRING: case CB_SELECTSTRING: case CB_FINDSTRINGEXACT: return Strings(h, m) ? In : Raw;
    case WM_GETTEXT: return Out;
    case LB_GETTEXT: case CB_GETLBTEXT: return Strings(h, m) ? OutList : Raw;
    case EM_GETLINE: return OutLine;
    case WM_CHAR: case WM_DEADCHAR: case WM_SYSCHAR: case WM_SYSDEADCHAR: case WM_CHARTOITEM: case WM_MENUCHAR: return Char;
    case WM_NCCREATE: case WM_CREATE: return Create;
    case WM_MDICREATE: return Mdi;
    }
    return Raw;
}
static U CharA(U w) { char c = 0; W x = (W)w; if ((w & 0xffff) < 128) return w; ToA(&c, 1, &x, 1); return (w & 0xffff0000) | (BYTE)c; }
static U CharW(U w) { W c = 0; char x = (char)w; if ((w & 0xff) < 128) return w; ToW(&c, 1, &x, 1); return (w & 0xffff0000) | c; }
typedef LRESULT (*Next)(void *, HWND, UINT, WPARAM, LPARAM);
// A message of a Unicode program on its way to the core.
static LRESULT Down(Next next, void *c, HWND h, UINT m, WPARAM w, LPARAM l)
{
    LRESULT r;
    switch (HERE(l) || m == WM_CHAR || m == WM_SYSCHAR || m == WM_CHARTOITEM || m == WM_MENUCHAR ? Kind(h, m) : Raw)
    {
    case In: { char *t = Narrow((W *)l); r = next(c, h, m, w, (LPARAM)t); Drop(t); return r; }
    case Out:
    {
        char *t = Take(w + 1);
        r = next(c, h, m, w, (LPARAM)t);
        if (w) WideCopy((W *)l, t, w);
        Drop(t);
        return r;
    }
    case OutList:
    {
        const LRESULT n = next(c, h, m == LB_GETTEXT ? LB_GETTEXTLEN : CB_GETLBTEXTLEN, w, 0);
        if (n < 0) return n;
        char *t = Take(n + 2);
        r = next(c, h, m, w, (LPARAM)t);
        if (r >= 0) WideCopy((W *)l, t, n + 1);
        Drop(t);
        return r;
    }
    case OutLine:
    {
        const U n = *(W *)l;
        char *t = Take(n + 2);
        *(W *)t = (W)n;
        r = next(c, h, m, w, (LPARAM)t);
        if (r > 0) ToW((W *)l, n, t, r);
        if ((U)r < n) ((W *)l)[r] = 0;
        Drop(t);
        return r;
    }
    case Char: return next(c, h, m, CharA(w), l);
    case Create: case Mdi:
    {
        // Name and class stand at 24h and 28h of a CREATESTRUCT, class and
        // title at the start of an MDICREATESTRUCT.
        U s[12];
        const U size = m == WM_MDICREATE ? 36 : 48, at = m == WM_MDICREATE ? 0 : 9;
        memcpy(s, (void *)l, size);
        s[at] = (U)Narrow((W *)s[at]); s[at + 1] = (U)Narrow((W *)s[at + 1]);
        r = next(c, h, m, w, (LPARAM)s);
        Drop((void *)s[at]); Drop((void *)s[at + 1]);
        return r;
    }
    }
    return next(c, h, m, w, l);
}
// A message of the core on its way to a Unicode program.
static LRESULT Up(Next next, void *c, HWND h, UINT m, WPARAM w, LPARAM l)
{
    LRESULT r;
    switch (HERE(l) || m == WM_CHAR || m == WM_SYSCHAR || m == WM_CHARTOITEM || m == WM_MENUCHAR ? Kind(h, m) : Raw)
    {
    case In: { W *t = Widen((char *)l); r = next(c, h, m, w, (LPARAM)t); Drop(t); return r; }
    case Out:
    {
        W *t = (W *)Take(w * 2 + 2);
        r = next(c, h, m, w, (LPARAM)t);
        if (w) { const U n = LenW(t); ((char *)l)[ToA((char *)l, w - 1, t, n < w ? n : w - 1)] = 0; }
        Drop(t);
        return r;
    }
    case OutList:
    {
        const LRESULT n = next(c, h, m == LB_GETTEXT ? LB_GETTEXTLEN : CB_GETLBTEXTLEN, w, 0);
        if (n < 0) return n;
        W *t = (W *)Take(n * 2 + 4);
        r = next(c, h, m, w, (LPARAM)t);
        if (r >= 0) ((char *)l)[ToA((char *)l, n, t, LenW(t))] = 0;
        Drop(t);
        return r;
    }
    case OutLine:
    {
        const U n = *(W *)l;
        W *t = (W *)Take(n * 2 + 4);
        *t = (W)n;
        r = next(c, h, m, w, (LPARAM)t);
        if (r > 0) ToA((char *)l, n, t, r);
        Drop(t);
        return r;
    }
    case Char: return next(c, h, m, CharW(w), l);
    case Create: case Mdi:
    {
        U s[12];
        const U size = m == WM_MDICREATE ? 36 : 48, at = m == WM_MDICREATE ? 0 : 9;
        memcpy(s, (void *)l, size);
        s[at] = (U)Widen((char *)s[at]); s[at + 1] = (U)Widen((char *)s[at + 1]);
        r = next(c, h, m, w, (LPARAM)s);
        Drop((void *)s[at]); Drop((void *)s[at + 1]);
        return r;
    }
    }
    return next(c, h, m, w, l);
}
static LRESULT CallIt(void *p, HWND h, UINT m, WPARAM w, LPARAM l) { return ((Proc)p)(h, m, w, l); }
static LRESULT CallCore(void *p, HWND h, UINT m, WPARAM w, LPARAM l) { return CallWindowProcA((WNDPROC)p, h, m, w, l); }
// A control asks its parent whether it takes ANSI or Unicode notifications.
// The core only knows ANSI windows, so a Unicode one answers here.
#define WM_FORMAT 0x55
#define ASKED_WIDE(m, l) ((m) == WM_FORMAT && (l) == 3)
#define WIDE_ANSWER 2
static LRESULT WINAPI FromAnsi(Proc p, HWND h, UINT m, WPARAM w, LPARAM l)
{
    const LRESULT r = Up(CallIt, p, h, m, w, l);
    // Zero comes from a dialog procedure that leaves it to the dialog.
    if (r || !ASKED_WIDE(m, l) || GetClassLongA(h, GCW_ATOM) != 0x8002) return r;
    SetWindowLongA(h, DWL_MSGRESULT, WIDE_ANSWER);
    return TRUE;
}
static LRESULT WINAPI ToAnsi(Proc p, HWND h, UINT m, WPARAM w, LPARAM l) { return Down(CallCore, p, h, m, w, l); }
LRESULT WINAPI N_CallWindowProcW(Proc p, HWND h, UINT m, WPARAM w, LPARAM l)
{
    Bridge *b = IsBridge((U)p);
    if (b && b->mark == MARK_A) return ((Proc)b->target)(h, m, w, l);
    if (b) return ToAnsi((Proc)b->target, h, m, w, l);
    return CallWindowProcA((WNDPROC)p, h, m, w, l);
}

static LRESULT CallSend(void *c, HWND h, UINT m, WPARAM w, LPARAM l) { (void)c; return SendMessageA(h, m, w, l); }
static LRESULT CallDef(void *c, HWND h, UINT m, WPARAM w, LPARAM l) { (void)c; return DefWindowProcA(h, m, w, l); }
static LRESULT CallDlg(void *c, HWND h, UINT m, WPARAM w, LPARAM l) { (void)c; return DefDlgProcA(h, m, w, l); }
static LRESULT CallMdi(void *c, HWND h, UINT m, WPARAM w, LPARAM l) { (void)c; return DefMDIChildProcA(h, m, w, l); }
static LRESULT CallFrame(void *c, HWND h, UINT m, WPARAM w, LPARAM l) { return DefFrameProcA(h, c, m, w, l); }
typedef struct { U flags, time; DWORD *result; } Timed;
static LRESULT CallTimed(void *c, HWND h, UINT m, WPARAM w, LPARAM l) { Timed *t = c; return SendMessageTimeoutA(h, m, w, l, t->flags, t->time, t->result); }
LRESULT WINAPI N_SendMessageW(HWND h, UINT m, WPARAM w, LPARAM l) { return Down(CallSend, 0, h, m, w, l); }
LRESULT WINAPI N_DefWindowProcW(HWND h, UINT m, WPARAM w, LPARAM l) { return ASKED_WIDE(m, l) ? WIDE_ANSWER : Down(CallDef, 0, h, m, w, l); }
LRESULT WINAPI N_DefDlgProcW(HWND h, UINT m, WPARAM w, LPARAM l) { return ASKED_WIDE(m, l) ? WIDE_ANSWER : Down(CallDlg, 0, h, m, w, l); }
LRESULT WINAPI N_DefMDIChildProcW(HWND h, UINT m, WPARAM w, LPARAM l) { return ASKED_WIDE(m, l) ? WIDE_ANSWER : Down(CallMdi, 0, h, m, w, l); }
LRESULT WINAPI N_DefFrameProcW(HWND h, HWND c, UINT m, WPARAM w, LPARAM l) { return ASKED_WIDE(m, l) ? WIDE_ANSWER : Down(CallFrame, c, h, m, w, l); }
LRESULT WINAPI N_SendDlgItemMessageW(HWND h, int id, UINT m, WPARAM w, LPARAM l)
{
    h = GetDlgItem(h, id);
    return h ? N_SendMessageW(h, m, w, l) : 0;
}
LRESULT WINAPI N_SendMessageTimeoutW(HWND h, UINT m, WPARAM w, LPARAM l, UINT flags, UINT time, DWORD *result)
{
    Timed t = {flags, time, result};
    return Down(CallTimed, &t, h, m, w, l);
}
BOOL WINAPI N_PostMessageW(HWND h, UINT m, WPARAM w, LPARAM l) { return PostMessageA(h, m, m == WM_CHAR || m == WM_SYSCHAR ? CharA(w) : w, l); }
BOOL WINAPI N_PostThreadMessageW(DWORD t, UINT m, WPARAM w, LPARAM l) { return PostThreadMessageA(t, m, w, l); }
BOOL WINAPI N_SendNotifyMessageW(HWND h, UINT m, WPARAM w, LPARAM l) { return SendNotifyMessageA(h, m, w, l); }
static BOOL KeyChar(const MSG *m) { return m->message == WM_CHAR || m->message == WM_SYSCHAR || m->message == WM_DEADCHAR || m->message == WM_SYSDEADCHAR; }
BOOL WINAPI N_GetMessageW(MSG *m, HWND h, UINT a, UINT b)
{
    const BOOL r = GetMessageA(m, h, a, b);
    if (r > 0 && KeyChar(m)) m->wParam = CharW(m->wParam);
    return r;
}
BOOL WINAPI N_PeekMessageW(MSG *m, HWND h, UINT a, UINT b, UINT f)
{
    const BOOL r = PeekMessageA(m, h, a, b, f);
    if (r && KeyChar(m)) m->wParam = CharW(m->wParam);
    return r;
}
LRESULT WINAPI N_DispatchMessageW(const MSG *m)
{
    MSG t = *m;
    if (KeyChar(m)) t.wParam = CharA(t.wParam);
    return DispatchMessageA(&t);
}
BOOL WINAPI N_IsDialogMessageW(HWND h, MSG *m)
{
    MSG t = *m;
    if (KeyChar(m)) t.wParam = CharA(t.wParam);
    return IsDialogMessageA(h, &t);
}
ATOM WINAPI N_RegisterClassW(const WNDCLASSW *c)
{
    WNDCLASSA a;
    memcpy(&a, c, sizeof a);
    a.lpfnWndProc = (WNDPROC)ANSI_OF(c->lpfnWndProc);
    a.lpszMenuName = Narrow((W *)c->lpszMenuName);
    a.lpszClassName = Narrow((W *)c->lpszClassName);
    const ATOM r = RegisterClassA(&a);
    const U e = GetLastError();
    Drop(a.lpszMenuName); Drop(a.lpszClassName);
    SetLastError(e);
    return r;
}
BOOL WINAPI N_GetClassInfoW(HINSTANCE i, const W *name, WNDCLASSW *c)
{
    char *t = Narrow(name);
    const BOOL r = GetClassInfoA(i, t, (WNDCLASSA *)c);
    Drop(t);
    if (!r) return 0;
    c->lpfnWndProc = (WNDPROC)WIDE_OF(c->lpfnWndProc);
    c->lpszClassName = (LPCWSTR)name;
    // The menu's name would have to live as long as the class: leaked once per call.
    c->lpszMenuName = (LPCWSTR)Widen((const char *)c->lpszMenuName);
    return r;
}
HWND WINAPI N_CreateWindowExW(DWORD ex, const W *c, const W *t, DWORD s, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, void *l)
{
    char *ca = Narrow(c), *ta = Narrow(t);
    HWND r = CreateWindowExA(ex, ca, ta, s, x, y, w, h, p, m, i, l);
    const U e = GetLastError();
    Drop(ca); Drop(ta);
    SetLastError(e);
    return r;
}
HWND WINAPI N_CreateMDIWindowW(const W *c, const W *t, DWORD s, int x, int y, int w, int h, HWND p, HINSTANCE i, LPARAM l)
{
    char *ca = Narrow(c), *ta = Narrow(t);
    HWND r = CreateMDIWindowA(ca, ta, s, x, y, w, h, p, i, l);
    Drop(ca); Drop(ta);
    return r;
}
LONG WINAPI N_GetWindowLongW(HWND h, int i)
{
    const LONG r = GetWindowLongA(h, i);
    return i == GWL_WNDPROC ? (LONG)WIDE_OF(r) : r;
}
LONG WINAPI N_SetWindowLongW(HWND h, int i, LONG v)
{
    if (i != GWL_WNDPROC) return SetWindowLongA(h, i, v);
    return (LONG)WIDE_OF(SetWindowLongA(h, i, (LONG)ANSI_OF(v)));
}
DWORD WINAPI N_GetClassLongW(HWND h, int i)
{
    const DWORD r = GetClassLongA(h, i);
    return i == GCL_WNDPROC ? WIDE_OF(r) : r;
}
DWORD WINAPI N_SetClassLongW(HWND h, int i, LONG v)
{
    if (i != GCL_WNDPROC) return SetClassLongA(h, i, v);
    return WIDE_OF(SetClassLongA(h, i, (LONG)ANSI_OF(v)));
}
INT WINAPI N_DialogBoxParamW(HINSTANCE i, const W *n, HWND p, DLGPROC d, LPARAM l)
{
    char *t = Narrow(n);
    const INT r = DialogBoxParamA(i, t, p, (DLGPROC)ANSI_OF(d), l);
    Drop(t);
    return r;
}
HWND WINAPI N_CreateDialogParamW(HINSTANCE i, const W *n, HWND p, DLGPROC d, LPARAM l)
{
    char *t = Narrow(n);
    HWND r = CreateDialogParamA(i, t, p, (DLGPROC)ANSI_OF(d), l);
    Drop(t);
    return r;
}
INT WINAPI N_DialogBoxIndirectParamW(HINSTANCE i, const DLGTEMPLATE *n, HWND p, DLGPROC d, LPARAM l) { return DialogBoxIndirectParamA(i, n, p, (DLGPROC)ANSI_OF(d), l); }
HWND WINAPI N_CreateDialogIndirectParamW(HINSTANCE i, const DLGTEMPLATE *n, HWND p, DLGPROC d, LPARAM l) { return CreateDialogIndirectParamA(i, n, p, (DLGPROC)ANSI_OF(d), l); }
// The last argument: 1 for a Unicode caller, 0 for ANSI.
INT WINAPI N_DialogBoxIndirectParamAorW(HINSTANCE i, const DLGTEMPLATE *n, HWND p, DLGPROC d, LPARAM l, U wide) { return DialogBoxIndirectParamA(i, n, p, wide ? (DLGPROC)ANSI_OF(d) : d, l); }
HWND WINAPI N_CreateDialogIndirectParamAorW(HINSTANCE i, const DLGTEMPLATE *n, HWND p, DLGPROC d, LPARAM l, U wide) { return CreateDialogIndirectParamA(i, n, p, wide ? (DLGPROC)ANSI_OF(d) : d, l); }
HHOOK WINAPI N_SetWindowsHookW(int id, HOOKPROC p) { return SetWindowsHookA(id, p); }
HHOOK WINAPI N_SetWindowsHookExW(int id, HOOKPROC p, HINSTANCE i, DWORD t) { return SetWindowsHookExA(id, p, i, t); }
int WINAPI N_InternalGetWindowText(HWND h, W *b, int n) { return N_GetWindowTextW((U)h, (U)b, n); }
BOOL WINAPI N_RegisterTasklist(HWND h) { (void)h; return TRUE; }
U WINAPI N_GetInternalWindowPos(HWND h, RECT *r, POINT *p)
{
    WINDOWPLACEMENT w;
    w.length = sizeof w;
    if (!GetWindowPlacement(h, &w)) return 0;
    if (r) *r = w.rcNormalPosition;
    if (p) *p = w.ptMinPosition;
    return IsIconic(h) ? SW_SHOWMINIMIZED : IsZoomed(h) ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
}
BOOL WINAPI N_SetInternalWindowPos(HWND h, U show, const RECT *r, const POINT *p)
{
    WINDOWPLACEMENT w;
    w.length = sizeof w;
    if (!GetWindowPlacement(h, &w)) return FALSE;
    w.flags = p ? WPF_SETMINPOSITION : 0;
    w.showCmd = show;
    if (r) w.rcNormalPosition = *r;
    if (p) w.ptMinPosition = *p;
    return SetWindowPlacement(h, &w);
}
// The one window station and the one desktop.
HWINSTA WINAPI N_GetProcessWindowStation(void) { return (HWINSTA)0x20; }
HDESK WINAPI N_GetThreadDesktop(DWORD t) { (void)t; return (HDESK)0x24; }
BOOL WINAPI N_GetUserObjectInformationW(HANDLE h, int what, void *b, DWORD n, DWORD *need)
{
    static const W station[] = L"WinSta0", desktop[] = L"Default", types[2][14] = {L"WindowStation", L"Desktop"};
    const BOOL desk = h == (HANDLE)0x24;
    U flags[3] = {0, 0, desk ? 0 : 1};
    const void *from = what == 1 ? (void *)flags : what == 2 ? (void *)(desk ? desktop : station) : what == 3 ? (void *)types[desk] : 0;
    if (!from) { SetLastError(ERROR_INVALID_PARAMETER); return FALSE; }
    const U size = what == 1 ? sizeof flags : LenW(from) * 2 + 2;
    if (need) *need = size;
    if (n < size) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    memcpy(b, from, size);
    return TRUE;
}
static BOOL MenuText(U flags) { return !(flags & (MF_BITMAP | MF_OWNERDRAW | MF_SEPARATOR)); }
#define MENU(name, pars, args) BOOL WINAPI N_##name##W pars { char *t = MenuText(f) ? Narrow((W *)s) : (char *)s; const BOOL r = name##A args; if (MenuText(f)) Drop(t); return r; }
MENU(AppendMenu, (HMENU m, U f, U id, void *s), (m, f, id, t))
MENU(InsertMenu, (HMENU m, U at, U f, U id, void *s), (m, at, f, id, t))
MENU(ModifyMenu, (HMENU m, U at, U f, U id, void *s), (m, at, f, id, t))

// ----------------------------------------------------------- text and fonts
int WINAPI N_LoadStringW(HINSTANCE i, UINT id, W *b, int n)
{
    if (!b || n < 1) return 0;
    *b = 0;
    HRSRC r = FindResourceA(i, MAKEINTRESOURCEA((id >> 4) + 1), (LPCSTR)RT_STRING);
    const W *p = r ? (const W *)LoadResource(i, r) : 0;
    if (!p) return 0;
    for (id &= 15; id--;) p += *p + 1;
    if (n > *p + 1) n = *p + 1;
    memcpy(b, p + 1, (n - 1) * 2);
    b[n - 1] = 0;
    return n - 1;
}
int WINAPI N_DrawTextW(HDC d, const W *s, int n, RECT *r, UINT f)
{
    char *t = NarrowN(s, n < 0 ? LenW(s) : (U)n);
    n = DrawTextA(d, t, Len(t) < (U)n ? (U)n : Len(t), r, f);
    Drop(t);
    return n;
}
BOOL WINAPI N_GrayStringW(HDC d, HBRUSH b, GRAYSTRINGPROC p, LPARAM l, int n, int x, int y, int w, int h)
{
    if (p) return GrayStringA(d, b, p, l, n, x, y, w, h);
    char *t = NarrowN((W *)l, n ? (U)n : LenW((W *)l));
    n = GrayStringA(d, b, 0, (LPARAM)t, Len(t), x, y, w, h);
    Drop(t);
    return n;
}
static void FontA(LOGFONTA *a, const LOGFONTW *w)
{
    memset(a, 0, sizeof *a);
    memcpy(a, w, 28);
    const U n = LenW((W *)w->lfFaceName);
    ToA(a->lfFaceName, 31, (W *)w->lfFaceName, n < 31 ? n : 31);
}
static void FontW(LOGFONTW *w, const LOGFONTA *a)
{
    memset(w, 0, sizeof *w);
    memcpy(w, a, 28);
    WideCopy((W *)w->lfFaceName, a->lfFaceName, 32);
}
HFONT WINAPI N_CreateFontIndirectW(const LOGFONTW *w) { LOGFONTA a; FontA(&a, w); return CreateFontIndirectA(&a); }
int WINAPI N_GetObjectW(HANDLE h, int n, void *b)
{
    if (GetObjectType(h) != OBJ_FONT) return GetObjectA(h, n, b);
    if (!b) return sizeof(LOGFONTW);
    LOGFONTA a;
    LOGFONTW w;
    if (!GetObjectA(h, sizeof a, &a)) return 0;
    FontW(&w, &a);
    if (n > (int)sizeof w) n = sizeof w;
    memcpy(b, &w, n);
    return n;
}
static void MetricsW(TEXTMETRICW *w, const TEXTMETRICA *a)
{
    memcpy(w, a, 44);
    w->tmFirstChar = a->tmFirstChar; w->tmLastChar = CharW(a->tmLastChar);
    w->tmDefaultChar = CharW(a->tmDefaultChar); w->tmBreakChar = CharW(a->tmBreakChar);
    memcpy(&w->tmItalic, &a->tmItalic, 5);
}
BOOL WINAPI N_GetTextMetricsW(HDC d, TEXTMETRICW *w)
{
    TEXTMETRICA a;
    if (!GetTextMetricsA(d, &a)) return FALSE;
    MetricsW(w, &a);
    return TRUE;
}
BOOL WINAPI N_GetTextExtentExPointW(HDC d, const W *s, int n, int max, int *fit, int *dx, SIZE *size)
{
    char *t = NarrowN(s, n);
    n = GetTextExtentExPointA(d, t, n, max, fit, dx, size);
    Drop(t);
    return n;
}
int WINAPI N_StartDocW(HDC d, const DOCINFOW *w)
{
    DOCINFOA a;
    memset(&a, 0, sizeof a);
    a.cbSize = 12;
    a.lpszDocName = Narrow((W *)w->lpszDocName); a.lpszOutput = Narrow((W *)w->lpszOutput);
    const int r = StartDocA(d, &a);
    Drop(a.lpszDocName); Drop(a.lpszOutput);
    return r;
}
BOOL WINAPI N_SystemParametersInfoW(U what, U p, void *v, U ini)
{
    if (what == SPI_SETDESKWALLPAPER || what == 21)
    {
        char *t = Narrow(v);
        const BOOL r = SystemParametersInfoA(what, p, t, ini);
        Drop(t);
        return r;
    }
    if (what == SPI_GETICONTITLELOGFONT)
    {
        LOGFONTA a;
        if (!SystemParametersInfoA(what, sizeof a, &a, ini)) return FALSE;
        FontW(v, &a);
        return TRUE;
    }
    if (what == SPI_SETICONTITLELOGFONT && v) { LOGFONTA a; FontA(&a, v); return SystemParametersInfoA(what, sizeof a, &a, ini); }
    if (what == SPI_GETNONCLIENTMETRICS || what == SPI_SETNONCLIENTMETRICS)
    {
        // Five fonts, with numbers between them.
        NONCLIENTMETRICSA a;
        NONCLIENTMETRICSW *w = v;
        a.cbSize = sizeof a;
#define EACH(font, num) \
        memcpy(&a.iBorderWidth, &w->iBorderWidth, 20); font(CaptionFont) memcpy(&a.iSmCaptionWidth, &w->iSmCaptionWidth, 8); font(SmCaptionFont) \
        memcpy(&a.iMenuWidth, &w->iMenuWidth, 8); font(MenuFont) font(StatusFont) font(MessageFont)
#define DOWN(f) FontA(&a.lf##f, &w->lf##f);
        if (what == SPI_SETNONCLIENTMETRICS) { EACH(DOWN, 0) return SystemParametersInfoA(what, sizeof a, &a, ini); }
        if (!SystemParametersInfoA(what, sizeof a, &a, ini)) return FALSE;
        memcpy(&w->iBorderWidth, &a.iBorderWidth, 20); memcpy(&w->iSmCaptionWidth, &a.iSmCaptionWidth, 8); memcpy(&w->iMenuWidth, &a.iMenuWidth, 8);
        FontW(&w->lfCaptionFont, &a.lfCaptionFont); FontW(&w->lfSmCaptionFont, &a.lfSmCaptionFont); FontW(&w->lfMenuFont, &a.lfMenuFont);
        FontW(&w->lfStatusFont, &a.lfStatusFont); FontW(&w->lfMessageFont, &a.lfMessageFont);
        return TRUE;
    }
    return SystemParametersInfoA(what, p, v, ini);
}
static W Case(W c, BOOL up)
{
    char a = 0;
    if (c < 128) return up ? (c >= 'a' && c <= 'z' ? c - 32 : c) : c >= 'A' && c <= 'Z' ? c + 32 : c;
    if (!ToA(&a, 1, &c, 1)) return c;
    a = (char)(U)(up ? CharUpperA((LPSTR)(U)(BYTE)a) : CharLowerA((LPSTR)(U)(BYTE)a));
    W r = c;
    ToW(&r, 1, &a, 1);
    return r;
}
U WINAPI N_CharUpperBuffW(W *s, U n) { for (U i = 0; i < n; ++i) s[i] = Case(s[i], TRUE); return n; }
U WINAPI N_CharLowerBuffW(W *s, U n) { for (U i = 0; i < n; ++i) s[i] = Case(s[i], FALSE); return n; }
W *WINAPI N_CharUpperW(W *s) { if (!HERE(s)) return (W *)(U)Case((W)(U)s, TRUE); N_CharUpperBuffW(s, LenW(s)); return s; }
W *WINAPI N_CharLowerW(W *s) { if (!HERE(s)) return (W *)(U)Case((W)(U)s, FALSE); N_CharLowerBuffW(s, LenW(s)); return s; }
W *WINAPI N_CharNextW(const W *s) { return (W *)(*s ? s + 1 : s); }
W *WINAPI N_CharPrevW(const W *b, const W *s) { return (W *)(s > b ? s - 1 : b); }
BOOL WINAPI N_IsCharAlphaW(W c) { return IsCharAlphaA((char)CharA(c)); }
BOOL WINAPI N_IsCharAlphaNumericW(W c) { return IsCharAlphaNumericA((char)CharA(c)); }
BOOL WINAPI N_IsCharUpperW(W c) { return IsCharUpperA((char)CharA(c)); }
BOOL WINAPI N_IsCharLowerW(W c) { return IsCharLowerA((char)CharA(c)); }
W *WINAPI N_lstrcpynW(W *d, const W *s, int n) { int i = 0; if (n < 1) return d; for (; i < n - 1 && s[i]; ++i) d[i] = s[i]; d[i] = 0; return d; }
// wsprintf as USER32 has it, 1023 characters at most.
int WINAPI N_wvsprintfW(W *out, const W *f, va_list v)
{
    U n = 0;
#define PUT(c) do { if (n < 1023) out[n++] = (W)(c); } while (0)
    while (*f)
    {
        if (*f != '%') { PUT(*f); ++f; continue; }
        if (*++f == '%') { PUT('%'); ++f; continue; }
        BOOL left = FALSE, alt = FALSE, narrow = FALSE, wide = FALSE;
        W fill = ' ';
        for (;; ++f) if (*f == '-') left = TRUE; else if (*f == '#') alt = TRUE; else if (*f == '0') fill = '0'; else break;
        U width = 0, limit = ~0u;
        if (*f == '*') { width = va_arg(v, U); ++f; }
        while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == '.') { limit = 0; ++f; if (*f == '*') { limit = va_arg(v, U); ++f; } while (*f >= '0' && *f <= '9') limit = limit * 10 + *f++ - '0'; }
        for (;; ++f) if (*f == 'h') narrow = TRUE; else if (*f == 'l' || *f == 'w') wide = TRUE; else break;
        W text[40];
        const W *s = text;
        W *own = 0;
        U size = 0, pre = 0;
        W head[3];
        const W k = *f;
        if (!k) break;
        ++f;
        if (k == 'c' || k == 'C') { const U c = va_arg(v, U); text[0] = (k == 'C' && !wide) || narrow ? (W)CharW(c & 255) : (W)c; size = 1; }
        else if (k == 's' || k == 'S')
        {
            const void *p = va_arg(v, void *);
            if (!p) p = L"(null)", narrow = FALSE, wide = TRUE;
            if ((k == 'S' && !wide) || narrow) s = own = Widen(p); else s = p;
            while (size < limit && s[size]) ++size;
            fill = ' ';
        }
        else if (k == 'd' || k == 'i' || k == 'u' || k == 'x' || k == 'X' || k == 'p')
        {
            U x = va_arg(v, U);
            if (narrow) x = k == 'd' || k == 'i' ? (U)(short)x : (W)x;
            if ((k == 'd' || k == 'i') && (int)x < 0) { head[pre++] = '-'; x = 0 - x; }
            const U base = k == 'x' || k == 'X' || k == 'p' ? 16 : 10;
            if (alt && base == 16) { head[pre++] = '0'; head[pre++] = k == 'X' ? 'X' : 'x'; }
            if (k == 'p') limit = 8;
            U at = 40;
            do { const U d = x % base; text[--at] = (W)(d < 10 ? '0' + d : (k == 'x' ? 'a' : 'A') + d - 10); x /= base; } while (x);
            while (limit != ~0u && 40 - at < limit && at) text[--at] = '0';
            s = text + at;
            size = 40 - at;
        }
        else { PUT(k); continue; }
        U pad = width > size + pre ? width - size - pre : 0;
        if (fill == '0' && !left) { for (U i = 0; i < pre; ++i) PUT(head[i]); pre = 0; }
        if (!left) while (pad) { PUT(fill); --pad; }
        for (U i = 0; i < pre; ++i) PUT(head[i]);
        for (U i = 0; i < size; ++i) PUT(s[i]);
        while (pad) { PUT(' '); --pad; }
        Drop(own);
    }
    out[n] = 0;
    return n;
}
int WINAPIV N_wsprintfW(W *out, const W *f, ...)
{
    va_list v;
    va_start(v, f);
    const int n = N_wvsprintfW(out, f, v);
    va_end(v);
    return n;
}

// ------------------------------------------------------------------- sound
BOOL WINAPI N_sndPlaySoundW(const W *s, U f)
{
    char *t = f & SND_MEMORY ? (char *)s : Narrow(s);
    const BOOL r = sndPlaySoundA(t, f);
    if (t != (char *)s) Drop(t);
    return r;
}
// The capabilities: 8 bytes, a name of 32 characters, numbers.
#define CAPS(name, tail) MMRESULT WINAPI N_##name##GetDevCapsW(U id, BYTE *b, U n) \
{ \
    BYTE a[8 + 32 + tail], w[8 + 64 + tail]; \
    const MMRESULT r = name##GetDevCapsA(id, (void *)a, sizeof a); \
    if (r) return r; \
    memset(w, 0, sizeof w); memcpy(w, a, 8); WideCopy((W *)(w + 8), (char *)a + 8, 32); memcpy(w + 72, a + 40, tail); \
    memcpy(b, w, n < sizeof w ? n : sizeof w); \
    return 0; \
}
CAPS(waveOut, 12) CAPS(waveIn, 8) CAPS(midiOut, 12) CAPS(midiIn, 4) CAPS(aux, 8)
// ------------------------------------------------------------- more of text
static BOOL Oem(const char *s, char *d) { return CharToOemA(s, d); }
BOOL WINAPI N_CharToOemW(const W *s, char *d) { char *t = Narrow(s); const BOOL r = Oem(t, d); Drop(t); return r; }
BOOL WINAPI N_CharToOemBuffW(const W *s, char *d, U n) { char *t = NarrowN(s, n); const BOOL r = CharToOemBuffA(t, d, n); Drop(t); return r; }
BOOL WINAPI N_OemToCharW(const char *s, W *d) { char *t = Take(Len(s) + 1); OemToCharA(s, t); WideCopy(d, t, Len(t) + 1); Drop(t); return TRUE; }
BOOL WINAPI N_OemToCharBuffW(const char *s, W *d, U n) { char *t = Take(n + 1); OemToCharBuffA(s, t, n); ToW(d, n, t, n); Drop(t); return TRUE; }
SHORT WINAPI N_VkKeyScanW(W c) { return VkKeyScanA((char)CharA(c)); }
typedef struct { FONTENUMPROCW next; LPARAM l; } Fonts;
static int CALLBACK FontFound(const LOGFONTA *a, const TEXTMETRICA *m, DWORD type, LPARAM l)
{
    // ENUMLOGFONT and NEWTEXTMETRIC.
    Fonts *f = (Fonts *)l;
    ENUMLOGFONTW w;
    NEWTEXTMETRICW t;
    memset(&w, 0, sizeof w); memset(&t, 0, sizeof t);
    FontW(&w.elfLogFont, a);
    if (type & TRUETYPE_FONTTYPE) { WideCopy((W *)w.elfFullName, (char *)((ENUMLOGFONTA *)a)->elfFullName, 64); WideCopy((W *)w.elfStyle, (char *)((ENUMLOGFONTA *)a)->elfStyle, 32); }
    MetricsW((TEXTMETRICW *)&t, m);
    if (type & TRUETYPE_FONTTYPE) memcpy(&t.ntmFlags, &((NEWTEXTMETRICA *)m)->ntmFlags, 16);
    return f->next(&w.elfLogFont, (TEXTMETRICW *)&t, type, f->l);
}
int WINAPI N_EnumFontFamiliesW(HDC d, const W *s, FONTENUMPROCW p, LPARAM l)
{
    Fonts f = {p, l};
    char *t = Narrow(s);
    const int r = EnumFontFamiliesA(d, t, FontFound, (LPARAM)&f);
    Drop(t);
    return r;
}
int WINAPI N_EnumFontsW(HDC d, const W *s, FONTENUMPROCW p, LPARAM l)
{
    Fonts f = {p, l};
    char *t = Narrow(s);
    const int r = EnumFontsA(d, t, FontFound, (LPARAM)&f);
    Drop(t);
    return r;
}
// The character in the code page of the font in the DC.
static U FontCharacter(HDC d, U c)
{
    c &= 0xffff;
    const U set = GetTextCharset(d);
    if (c < 0x80 || set == SYMBOL_CHARSET) return c & 0xff;
    CHARSETINFO i;
    const W w = (W)c;
    unsigned char a[2] = {0, 0};
    if (WideCharToMultiByte(TranslateCharsetInfo((DWORD *)set, &i, TCI_SRCCHARSET) ? i.ciACP : CP_ACP, 0, (LPCWSTR)&w, 1,
                            (char *)a, 2, 0, 0) == 2) return (U)a[0] << 8 | a[1];
    return a[0];
}
DWORD WINAPI N_GetGlyphOutlineW(HDC d, U c, U format, GLYPHMETRICS *m, DWORD n, void *to, const MAT2 *by)
{
    return GetGlyphOutlineA(d, format & GGO_GLYPH_INDEX ? c : FontCharacter(d, c), format, m, n, to, by);
}
U WINAPI N_GetOutlineTextMetricsW(HDC d, U n, OUTLINETEXTMETRICW *w)
{
    // Four names follow the structure, their places from its start in the last
    // four members. The members after the text metrics are the same in both.
    const U head = (U)&((OUTLINETEXTMETRICW *)0)->otmFiller, from = (U)&((OUTLINETEXTMETRICA *)0)->otmFiller;
    const U size = GetOutlineTextMetricsA(d, 0, 0);
    if (!size) return 0;
    OUTLINETEXTMETRICA *a = (OUTLINETEXTMETRICA *)Take(size);
    GetOutlineTextMetricsA(d, size, a);
    U *name = (U *)&a->otmpFamilyName, need = sizeof *w;
    for (U i = 0; i < 4; ++i) need += Len((char *)a + name[i]) * 2 + 2;
    // A shorter buffer gets the part that fits (3D Text gives none for the names).
    void *to = w;
    if (w && n && (w = (OUTLINETEXTMETRICW *)Take(need)))
    {
        MetricsW(&w->otmTextMetrics, &a->otmTextMetrics);
        memcpy((char *)w + head, (char *)a + from, (U)name - (U)a - from);
        w->otmSize = need;
        U at = sizeof *w;
        for (U i = 0; i < 4; ++i)
        {
            ((U *)&w->otmpFamilyName)[i] = at;
            const U l = Len((char *)a + name[i]) + 1;
            WideCopy((W *)((char *)w + at), (char *)a + name[i], l);
            at += l * 2;
        }
    }
    if (to)
    {
        if (n < need) need = w ? n : 0;
        if (need) memcpy(to, w, need);
        Drop(w);
    }
    Drop(a);
    return need;
}

// --------------------------------------------------- files and the kernel
static void FoundW(WIN32_FIND_DATAW *w, const WIN32_FIND_DATAA *a)
{
    memcpy(w, a, 44);
    WideCopy((W *)w->cFileName, a->cFileName, 260);
    WideCopy((W *)w->cAlternateFileName, a->cAlternateFileName, 14);
}
HANDLE WINAPI N_FindFirstFileW(const W *s, WIN32_FIND_DATAW *w)
{
    WIN32_FIND_DATAA a;
    char *t = Narrow(s);
    HANDLE h = FindFirstFileA(t, &a);
    const U e = GetLastError();
    Drop(t);
    if (h != INVALID_HANDLE_VALUE) FoundW(w, &a);
    SetLastError(e);
    return h;
}
BOOL WINAPI N_FindNextFileW(HANDLE h, WIN32_FIND_DATAW *w)
{
    WIN32_FIND_DATAA a;
    if (!FindNextFileA(h, &a)) return FALSE;
    FoundW(w, &a);
    return TRUE;
}
static U PathW(U r, char *t, char *leaf, U n, W *b, W **part)
{
    if (r && r < n) { WideCopy(b, t, n); if (part) *part = leaf ? b + (leaf - t) : 0; }
    const U e = GetLastError();
    Drop(t);
    SetLastError(e);
    return r;
}
U WINAPI N_GetFullPathNameW(const W *s, U n, W *b, W **part)
{
    char *t = Take(n + 1), *leaf = 0, *a = Narrow(s);
    const U r = GetFullPathNameA(a, n, t, &leaf);
    Drop(a);
    return PathW(r, t, leaf, n, b, part);
}
U WINAPI N_SearchPathW(const W *path, const W *file, const W *ext, U n, W *b, W **part)
{
    char *t = Take(n + 1), *leaf = 0, *p = Narrow(path), *f = Narrow(file), *x = Narrow(ext);
    const U r = SearchPathA(p, f, x, n, t, &leaf);
    const U e = GetLastError();
    Drop(p); Drop(f); Drop(x);
    SetLastError(e);
    return PathW(r, t, leaf, n, b, part);
}
BOOL WINAPI N_GetComputerNameW(W *b, DWORD *n)
{
    char t[64];
    DWORD k = sizeof t;
    if (!GetComputerNameA(t, &k)) return FALSE;
    if (*n <= k) { *n = k + 1; SetLastError(ERROR_BUFFER_OVERFLOW); return FALSE; }
    WideCopy(b, t, *n);
    *n = k;
    return TRUE;
}
BOOL WINAPI N_GetUserNameW(W *b, DWORD *n)
{
    char t[260];
    DWORD k = sizeof t;
    if (!GetUserNameA(t, &k)) return FALSE;
    k = Len(t) + 1;
    if (*n < k) { *n = k; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    WideCopy(b, t, *n);
    *n = k;
    return TRUE;
}
// NT always names a desktop and a title; without one given, the title is the
// path of the program. RASMAN.DLL searches in it without a look at the pointer.
void WINAPI N_GetStartupInfoA(STARTUPINFOA *s)
{
    static char path[MAX_PATH];
    GetStartupInfoA(s);
    if (!s->lpDesktop) s->lpDesktop = "WinSta0\\Default";
    if (s->lpTitle) return;
    if (!*path) GetModuleFileNameA(0, path, sizeof path);
    s->lpTitle = path;
}
void WINAPI N_GetStartupInfoW(STARTUPINFOW *s)
{
    // The strings live as long as the process; made once.
    static STARTUPINFOW kept;
    static BOOL made;
    if (!made)
    {
        STARTUPINFOA a;
        N_GetStartupInfoA(&a);
        memcpy(&kept, &a, sizeof kept);
        kept.lpReserved = 0;
        kept.lpDesktop = (LPWSTR)Widen(a.lpDesktop);
        kept.lpTitle = (LPWSTR)Widen(a.lpTitle);
        made = TRUE;
    }
    *s = kept;
}
static char *BlockA(const W *e)
{
    U n = 0;
    while (e[n] || e[n + 1]) ++n;
    return NarrowN(e, n + 2);
}
BOOL WINAPI N_CreateProcessW(const W *app, W *line, void *ps, void *ts, BOOL in, DWORD f, void *env, const W *dir, STARTUPINFOW *s, PROCESS_INFORMATION *i)
{
    STARTUPINFOA a;
    memcpy(&a, s, sizeof a);
    a.lpReserved = 0; a.lpReserved2 = 0; a.cbReserved2 = 0;
    a.lpDesktop = 0;
    a.lpTitle = Narrow((W *)s->lpTitle);
    char *p = Narrow(app), *l = Narrow(line), *d = Narrow(dir), *e = env && (f & 0x400) ? BlockA(env) : env;
    const BOOL r = CreateProcessA(p, l, ps, ts, in, f & ~0x400u, e, d, &a, i);
    const U error = GetLastError();
    Drop(p); Drop(l); Drop(d); Drop(a.lpTitle);
    if (e != env) Drop(e);
    SetLastError(error);
    return r;
}
// "Service Pack 4", as the installer wrote it down; the core leaves it empty.
static void ServicePack(char *to)
{
    HKEY key;
    DWORD size = 127;
    memset(to, 0, 128);
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &key)) return;
    if (RegQueryValueExA(key, "CSDVersion", 0, 0, (BYTE *)to, &size)) *to = 0;
    RegCloseKey(key);
}
BOOL WINAPI N_GetVersionExA(OSVERSIONINFOA *v)
{
    const DWORD error = GetLastError();
    if (!GetVersionExA(v)) return FALSE;
    ServicePack(v->szCSDVersion);
    if (v->dwOSVersionInfoSize >= sizeof(OSVERSIONINFOEXA))
    {
        OSVERSIONINFOEXA *x = (void *)v;
        x->wServicePackMajor = *v->szCSDVersion ? v->szCSDVersion[lstrlenA(v->szCSDVersion) - 1] - '0' : 0;
        x->wServicePackMinor = 0; x->wSuiteMask = 0; x->wProductType = 1; x->wReserved = 0;
    }
    SetLastError(error);
    return TRUE;
}
BOOL WINAPI N_GetVersionExW(OSVERSIONINFOW *w)
{
    OSVERSIONINFOA a;
    a.dwOSVersionInfoSize = sizeof a;
    if (!GetVersionExA(&a)) return FALSE;
    ServicePack(a.szCSDVersion);
    memcpy(&w->dwMajorVersion, &a.dwMajorVersion, 16);
    WideCopy((W *)w->szCSDVersion, a.szCSDVersion, 128);
    if (w->dwOSVersionInfoSize >= sizeof(OSVERSIONINFOEXW))
    {
        OSVERSIONINFOEXW *x = (void *)w;
        x->wServicePackMajor = a.szCSDVersion[0] ? a.szCSDVersion[lstrlenA(a.szCSDVersion) - 1] - '0' : 0;
        x->wServicePackMinor = 0; x->wSuiteMask = 0; x->wProductType = 1; x->wReserved = 0;
    }
    return TRUE;
}
W *WINAPI N_GetEnvironmentStringsW(void)
{
    char *e = GetEnvironmentStringsA();
    U n = 0;
    while (e[n] || e[n + 1]) ++n;
    W *t = (W *)Take(n * 2 + 6);
    ToW(t, n + 2, e, n + 2);
    FreeEnvironmentStringsA(e);
    return t;
}
BOOL WINAPI N_FreeEnvironmentStringsW(W *p) { Drop(p); return TRUE; }
BOOL WINAPI N_GetBinaryTypeW(const W *s, DWORD *type)
{
    char *t = Narrow(s);
    BYTE h[64];
    DWORD n = 0, m = 0;
    HANDLE f = CreateFileA(t, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    const U l = Len(t);
    const BOOL com = l > 4 && !lstrcmpiA(t + l - 4, ".com");
    Drop(t);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    if (ReadFile(f, h, 64, &n, 0) && n == 64 && h[0] == 'M' && h[1] == 'Z')
    {
        *type = SCS_DOS_BINARY;
        SetFilePointer(f, *(U *)(h + 60), 0, FILE_BEGIN);
        if (ReadFile(f, &m, 4, &n, 0) && n == 4) { if (m == 0x4550) *type = SCS_32BIT_BINARY; else if ((m & 0xffff) == 0x454e) *type = SCS_WOW_BINARY; }
        CloseHandle(f);
        return TRUE;
    }
    CloseHandle(f);
    if (com) { *type = SCS_DOS_BINARY; return TRUE; }
    SetLastError(ERROR_BAD_EXE_FORMAT);
    return FALSE;
}
BOOL WINAPI N_GetStringTypeW(DWORD type, const W *s, int n, W *out)
{
    if (n < 0) n = LenW(s) + 1;
    char *t = NarrowN(s, n);
    n = GetStringTypeA(GetUserDefaultLCID(), type, t, n, out);
    Drop(t);
    return n;
}
int WINAPI N_LCMapStringW(LCID l, DWORD f, const W *s, int n, W *b, int room)
{
    if (n < 0) n = LenW(s) + 1;
    char *t = NarrowN(s, n);
    int r = LCMapStringA(l, f, t, n, 0, 0);
    if (r && room)
    {
        char *o = Take(r + 1);
        r = LCMapStringA(l, f, t, n, o, r);
        if (f & LCMAP_SORTKEY) { if (r <= room) memcpy(b, o, r); else r = 0; }
        else if (r > room) { r = 0; SetLastError(ERROR_INSUFFICIENT_BUFFER); }
        else ToW(b, room, o, r);
        Drop(o);
    }
    Drop(t);
    return r;
}
int WINAPI N_CompareStringW(LCID l, DWORD f, const W *a, int n, const W *b, int m)
{
    if (!a || !b) { SetLastError(ERROR_INVALID_PARAMETER); return 0; }
    // Two flags of Windows 2000: stop at a zero, and the code page of the system.
    if (f & 0x10000000)
    {
        int k = 0;
        if (n > 0) { while (k < n && a[k]) ++k; n = k; }
        if (m > 0) { for (k = 0; k < m && b[k];) ++k; m = k; }
        f &= ~0x10000000;
    }
    f &= ~0x40000000;
    char *s = NarrowN(a, n < 0 ? LenW(a) : (U)n), *t = NarrowN(b, m < 0 ? LenW(b) : (U)m);
    n = CompareStringA(l, f, s, -1, t, -1);
    Drop(s); Drop(t);
    return n;
}
U WINAPI N_FormatMessageW(DWORD f, const void *src, DWORD id, DWORD lang, W *b, DWORD n, va_list *v)
{
    // Inserts are Unicode strings as a rule: %1 to %99 with an optional
    // !format!, replaced here so that they keep their characters.
    W *t;
    if (f & FORMAT_MESSAGE_FROM_STRING)
    {
        const U n = (LenW(src) + 1) * 2;
        t = (W *)Take(n);
        memcpy(t, src, n);
    }
    else
    {
        char *raw = 0;
        if (!FormatMessageA((f & ~FORMAT_MESSAGE_ARGUMENT_ARRAY) | FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_IGNORE_INSERTS,
                            src, id, lang, (LPSTR)&raw, 0, 0)) return 0;
        t = Widen(raw);
        LocalFree(raw);
    }
    W *o = (W *)Take(65536);
    U at = 0;
    for (const W *p = t; *p && at < 31000;)
    {
        if (*p != '%' || (f & FORMAT_MESSAGE_IGNORE_INSERTS)) { o[at++] = *p++; continue; }
        ++p;
        if (*p >= '1' && *p <= '9')
        {
            U k = *p++ - '0';
            if (*p >= '0' && *p <= '9') k = k * 10 + *p++ - '0';
            W form[32] = {'%', 's', 0};
            if (*p == '!') { U j = 1; for (++p; *p && *p != '!'; ++p) if (j < 31) form[j++] = *p; form[j] = 0; if (*p) ++p; }
            U *arg = v ? (f & FORMAT_MESSAGE_ARGUMENT_ARRAY ? (U *)v : *(U **)v) : 0;
            if (arg) at += N_wvsprintfW(o + at, form, (va_list)(arg + k - 1));
        }
        else if (*p == '0') break;
        else if (*p == 'n') { o[at++] = '\r'; o[at++] = '\n'; ++p; }
        else if (*p) o[at++] = *p++;
    }
    o[at] = 0;
    Drop(t);
    if (f & FORMAT_MESSAGE_ALLOCATE_BUFFER)
    {
        W *kept = LocalAlloc(LMEM_FIXED, (at + 1 > n ? at + 1 : n) * 2);
        memcpy(kept, o, at * 2 + 2);
        *(W **)b = kept;
    }
    else if (at >= n) { at = 0; SetLastError(ERROR_INSUFFICIENT_BUFFER); }
    else memcpy(b, o, at * 2 + 2);
    Drop(o);
    return at;
}
BOOL WINAPI N_ReadConsoleW(HANDLE h, W *b, DWORD n, DWORD *r, void *x)
{
    char *t = Take(n + 1);
    DWORD k = 0;
    const BOOL ok = ReadConsoleA(h, t, n, &k, x);
    if (ok) ToW(b, n, t, k);
    if (r) *r = k;
    Drop(t);
    return ok;
}
BOOL WINAPI N_WriteConsoleW(HANDLE h, const W *b, DWORD n, DWORD *r, void *x)
{
    char *t = NarrowN(b, n);
    CharToOemBuffA(t, t, n);
    const BOOL ok = WriteConsoleA(h, t, n, r, x);
    Drop(t);
    return ok;
}
U WINAPI N_GetCompressedFileSizeW(const W *s, DWORD *high)
{
    WIN32_FIND_DATAW d;
    HANDLE h = N_FindFirstFileW(s, &d);
    if (h == INVALID_HANDLE_VALUE) return ~0u;
    FindClose(h);
    if (high) *high = d.nFileSizeHigh;
    SetLastError(0);
    return d.nFileSizeLow;
}
BOOL WINAPI N_MoveFileExW(const W *a, const W *b, DWORD f)
{
    if (f & MOVEFILE_REPLACE_EXISTING) N_DeleteFileW((U)b);
    return N_MoveFileW((U)a, (U)b);
}
// The only names here are those of the displays: DISPLAY1 is \Device\Video0.
U WINAPI N_QueryDosDeviceW(const W *s, W *b, U n)
{
    char *t = Narrow(s), out[] = "\\Device\\Video0";
    const BOOL found = HERE(t) && lstrlenA(t) == 8 && t[7] >= '1' && t[7] <= '9' && (t[7] = 0, !lstrcmpiA(t, "DISPLAY"));
    if (found) out[13] = (char)(((const char *)s)[14] - 1);
    Drop(t);
    if (!found) { SetLastError(ERROR_FILE_NOT_FOUND); return 0; }
    if (n < sizeof out + 1) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
    WideCopy(b, out, sizeof out);
    b[sizeof out] = 0;
    return sizeof out + 1;
}
BOOL WINAPI N_SetProcessShutdownParameters(U a, U b) { (void)a; (void)b; return TRUE; }
BOOL WINAPI N_HeapLock(HANDLE h) { (void)h; return TRUE; }
BOOL WINAPI N_HeapUnlock(HANDLE h) { (void)h; return TRUE; }
BOOL WINAPI N_HeapValidate(HANDLE h, U f, void *p) { (void)h; (void)f; (void)p; return TRUE; }
U WINAPI N_HeapCompact(HANDLE h, U f) { (void)h; (void)f; return 0x100000; }
BOOL WINAPI N_HeapWalk(HANDLE h, void *e) { (void)h; (void)e; SetLastError(ERROR_NO_MORE_ITEMS); return FALSE; }
U WINAPI N_GetVDMCurrentDirectories(U n, char *b) { (void)n; (void)b; return 0; }
void WINAPI N_CmdBatNotification(U on) { (void)on; }

// ---------------------------------------------------------------- registry
// The registry of the core holds ANSI strings.
static BOOL IsText(U type) { return type == REG_SZ || type == REG_EXPAND_SZ || type == REG_MULTI_SZ; }
static LONG DataW(LONG r, U type, const char *a, U n, void *b, DWORD *cb)
{
    const BOOL text = IsText(type);
    const U need = text ? n * 2 : n;
    if (r || !cb) return r;
    if (b && *cb >= need) { if (text) ToW(b, n, a, n); else memcpy(b, a, n); }
    else if (b) r = ERROR_MORE_DATA;
    *cb = need;
    return r;
}
// Reads a whole value, however large.
static LONG Value(HKEY k, const char *name, DWORD *type, char **data, DWORD *n)
{
    *n = 0; *data = 0; *type = 0;
    LONG r = RegQueryValueExA(k, name, 0, type, 0, n);
    if (r) return r;
    *data = Take(*n + 2);
    return RegQueryValueExA(k, name, 0, type, (BYTE *)*data, n);
}
LONG WINAPI N_RegQueryValueExW(HKEY k, const W *name, DWORD *x, DWORD *type, void *b, DWORD *cb)
{
    (void)x;
    DWORD t, n;
    char *a = Narrow(name), *d;
    LONG r = Value(k, a, &t, &d, &n);
    Drop(a);
    if (!r && type) *type = t;
    r = DataW(r, t, d, n, b, cb);
    Drop(d);
    return r;
}
LONG WINAPI N_RegSetValueExW(HKEY k, const W *name, DWORD x, DWORD type, const void *b, DWORD n)
{
    char *a = Narrow(name), *d = IsText(type) ? NarrowN(b, n / 2) : (char *)b;
    const LONG r = RegSetValueExA(k, a, x, type, (BYTE *)d, IsText(type) ? n / 2 : n);
    Drop(a);
    if (d != b) Drop(d);
    return r;
}
LONG WINAPI N_RegSetValueW(HKEY k, const W *sub, DWORD type, const W *s, DWORD n)
{
    (void)n;
    char *a = Narrow(sub), *d = Narrow(s);
    const LONG r = RegSetValueA(k, a, type, d, Len(d));
    Drop(a); Drop(d);
    return r;
}
LONG WINAPI N_RegQueryValueW(HKEY k, const W *sub, W *b, LONG *cb)
{
    HKEY h = k;
    LONG r = HERE(sub) && *sub ? N_RegOpenKeyW((U)k, (U)sub, (U)&h) : 0;
    if (r) return r;
    DWORD type;
    r = N_RegQueryValueExW(h, 0, 0, &type, b, (DWORD *)cb);
    if (r == ERROR_FILE_NOT_FOUND) { r = 0; if (b && cb && *cb > 1) *b = 0; if (cb) *cb = 2; }
    if (h != k) RegCloseKey(h);
    return r;
}
LONG WINAPI N_RegEnumKeyExW(HKEY k, DWORD i, W *b, DWORD *n, DWORD *x, W *c, DWORD *cn, FILETIME *f)
{
    char t[512];
    DWORD z = sizeof t;
    (void)x;
    const LONG r = RegEnumKeyExA(k, i, t, &z, 0, 0, 0, f);
    if (r) return r;
    if (z >= *n) return ERROR_MORE_DATA;
    WideCopy(b, t, *n);
    *n = z;
    if (c && cn && *cn) *c = 0;
    if (cn) *cn = 0;
    return 0;
}
LONG WINAPI N_RegEnumValueW(HKEY k, DWORD i, W *b, DWORD *n, DWORD *x, DWORD *type, void *data, DWORD *cb)
{
    (void)x;
    char *t = Take(16384), *d = 0;
    DWORD z = 16383, got = 0, y = 0;
    LONG r = RegEnumValueA(k, i, t, &z, 0, &y, 0, 0);
    if (!r && z >= *n) r = ERROR_MORE_DATA;
    if (!r)
    {
        WideCopy(b, t, *n);
        *n = z;
        if (type) *type = y;
        if (cb) { r = Value(k, t, &y, &d, &got); r = DataW(r, y, d, got, data, cb); }
    }
    Drop(t); Drop(d);
    return r;
}
LONG WINAPI N_RegQueryInfoKeyW(HKEY k, W *c, DWORD *cn, DWORD *x, DWORD *keys, DWORD *key, DWORD *cls, DWORD *values, DWORD *name, DWORD *data, DWORD *sd, FILETIME *f)
{
    if (c && cn && *cn) *c = 0;
    if (cn) *cn = 0;
    if (sd) *sd = 0;
    const LONG r = RegQueryInfoKeyA(k, 0, 0, x, keys, key, cls, values, name, data, 0, f);
    if (!r && data) *data *= 2;
    return r;
}
// Security: one user, the administrator, who may do everything.
static const struct { BYTE rev, n, auth[6]; U sub[5]; } Owner = {1, 5, {0, 0, 0, 0, 0, 5}, {21, 0x3513510, 0x3513511, 0x3513512, 500}};
BOOL WINAPI N_OpenProcessToken(HANDLE p, DWORD a, HANDLE *t)
{
    (void)a;
    return DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), t, 0, FALSE, DUPLICATE_SAME_ACCESS) || ((void)p, FALSE);
}
BOOL WINAPI N_OpenThreadToken(HANDLE h, DWORD a, BOOL s, HANDLE *t) { (void)h; (void)a; (void)s; (void)t; SetLastError(ERROR_NO_TOKEN); return FALSE; }
// The groups and rights Windows 2000 Professional gives the administrator.
// Programs look for them in these lists: Shut Down shows only "Log off" to a
// user without right 19.
typedef struct { BYTE rev, n, auth[6]; U sub[2]; } ShortSid;
static const struct { ShortSid sid; U use; } OwnerGroups[] = {
    {{1, 2, {0, 0, 0, 0, 0, 5}, {32, 544}}, 15}, // Administrators, which own what this user makes
    {{1, 1, {0, 0, 0, 0, 0, 1}, {0, 0}}, 7},     // Everyone
    {{1, 2, {0, 0, 0, 0, 0, 5}, {32, 545}}, 7},  // Users
    {{1, 1, {0, 0, 0, 0, 0, 5}, {4, 0}}, 7},     // INTERACTIVE
    {{1, 1, {0, 0, 0, 0, 0, 5}, {11, 0}}, 7},    // Authenticated Users
    {{1, 1, {0, 0, 0, 0, 0, 2}, {0, 0}}, 7},     // LOCAL
};
static const BYTE OwnerRights[] = {23, 8, 17, 18, 12, 19, 24, 9, 20, 22, 11, 13, 14, 10, 15, 5, 25};
enum { GROUPS = sizeof OwnerGroups / sizeof *OwnerGroups, RIGHTS = sizeof OwnerRights };
static U Token(int what, void *b, U n, DWORD *need)
{
    U size = what == 1 ? 8 + sizeof Owner : what == 3 ? 4 + RIGHTS * 12 : what == 2 ? 4 + GROUPS * (8 + sizeof(ShortSid)) :
             what == 4 || what == 5 ? 4 + sizeof Owner : what == 8 ? 4 : what == 10 ? 56 : 0;
    if (!size) return 0xc0000003;
    if (need) *need = size;
    if (n < size) return 0xc0000023;
    memset(b, 0, size);
    U *out = b;
    if (what == 8) *out = 1;
    if (what == 2)
    {
        ShortSid *sid = (ShortSid *)(out + 1 + GROUPS * 2);
        *out++ = GROUPS;
        for (int i = 0; i < GROUPS; ++i) { sid[i] = OwnerGroups[i].sid; *out++ = (U)(sid + i); *out++ = OwnerGroups[i].use; }
    }
    if (what == 3)
    {
        *out++ = RIGHTS;
        // Only 23, passing through folders, is on by itself (3).
        for (int i = 0; i < RIGHTS; ++i) { *out++ = OwnerRights[i]; *out++ = 0; *out++ = OwnerRights[i] == 23 ? 3 : 0; }
    }
    if (what == 10) { out[12] = GROUPS; out[13] = RIGHTS; }
    if (what == 1 || what == 4 || what == 5)
    {
        void *sid = (char *)b + size - sizeof Owner;
        memcpy(sid, &Owner, sizeof Owner);
        *(void **)b = sid;
    }
    return 0;
}
BOOL WINAPI N_GetTokenInformation(HANDLE t, int what, void *b, DWORD n, DWORD *need)
{
    (void)t;
    const U s = Token(what, b, n, need);
    if (s) SetLastError(s == 0xc0000023 ? ERROR_INSUFFICIENT_BUFFER : ERROR_INVALID_PARAMETER);
    return !s;
}
BOOL WINAPI N_LookupAccountSidW(const W *sys, void *sid, W *b, DWORD *n, W *dom, DWORD *dn, U *use)
{
    (void)sys; (void)sid;
    static const W name[] = L"Administrator";
    char t[64];
    DWORD k = sizeof t;
    if (!GetComputerNameA(t, &k)) return FALSE;
    if (*n < 14 || *dn < k + 1) { *n = 14; *dn = k + 1; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    memcpy(b, name, sizeof name);
    WideCopy(dom, t, *dn);
    *n = 13; *dn = k;
    if (use) *use = 1;
    return TRUE;
}
BOOL WINAPI N_LookupPrivilegeValueA(const char *s, const char *n, LUID *l)
{
    // From number 2 on: Se...Privilege.
    static const char *const names[] = {"CreateToken", "AssignPrimaryToken", "LockMemory", "IncreaseQuota", "MachineAccount", "Tcb", "Security",
        "TakeOwnership", "LoadDriver", "SystemProfile", "Systemtime", "ProfileSingleProcess", "IncreaseBasePriority", "CreatePagefile",
        "CreatePermanent", "Backup", "Restore", "Shutdown", "Debug", "Audit", "SystemEnvironment", "ChangeNotify", "RemoteShutdown", "Undock",
        "SyncAgent", "EnableDelegation"};
    char t[64];
    (void)s;
    for (U i = 0; i < sizeof names / sizeof *names; ++i)
    {
        wsprintfA(t, "Se%sPrivilege", names[i]);
        if (n && !lstrcmpiA(t, n)) { l->LowPart = i + 2; l->HighPart = 0; return TRUE; }
    }
    SetLastError(ERROR_NO_SUCH_PRIVILEGE);
    return FALSE;
}
BOOL WINAPI N_LookupPrivilegeValueW(const W *s, const W *n, LUID *l)
{
    (void)s;
    char *t = Narrow(n);
    const BOOL r = N_LookupPrivilegeValueA(0, t, l);
    Drop(t);
    return r;
}
BOOL WINAPI N_AdjustTokenPrivileges(HANDLE t, BOOL d, void *s, DWORD n, void *p, DWORD *r) { (void)t; (void)d; (void)s; (void)n; (void)p; if (r) *r = 0; SetLastError(0); return TRUE; }
LONG WINAPI N_RegGetKeySecurity(HKEY k, U w, void *d, DWORD *n) { (void)k; (void)w; (void)d; (void)n; return ERROR_CALL_NOT_IMPLEMENTED; }
LONG WINAPI N_RegSetKeySecurity(HKEY k, U w, void *d) { (void)k; (void)w; (void)d; return 0; }
BOOL WINAPI N_IsTextUnicode(const W *s, int n, int *what)
{
    // A byte order mark, or mostly characters below 100h.
    int low = 0, k = n / 2 < 256 ? n / 2 : 256;
    if (n < 2) return FALSE;
    for (int i = 0; i < k; ++i) low += s[i] && s[i] < 256;
    const BOOL r = *s == 0xfeff || (k && low * 4 > k * 3);
    if (what) *what = r ? (*s == 0xfeff ? 8 : 1) : 0;
    return r;
}

// ------------------------------------------------------------------- NTDLL
typedef struct { W n, room; void *p; } Counted;
void *WINAPI N_RtlAllocateHeap(HANDLE h, U f, U n) { return HeapAlloc(h, f & 9, n); }
BOOL WINAPI N_RtlFreeHeap(HANDLE h, U f, void *p) { return !p || HeapFree(h, f & 1, p); }
void *WINAPI N_RtlReAllocateHeap(HANDLE h, U f, void *p, U n) { return HeapReAlloc(h, f & 0x19, p, n); }
U WINAPI N_RtlSizeHeap(HANDLE h, U f, void *p) { return HeapSize(h, f & 1, p); }
void WINAPI N_RtlUnwind(void *frame, void *target, void *record, U value) { ((void (WINAPI *)(void *, void *, void *, U))Plain(RtlUnwind))(frame, target, record, value); }
void WINAPIV N_DbgPrint(const char *f, ...)
{
    char t[1100];
    va_list v;
    va_start(v, f);
    wvsprintfA(t, f, v);
    va_end(v);
    OutputDebugStringA(t);
}
U WINAPI N_RtlAnsiStringToUnicodeString(Counted *d, const Counted *s, BYTE make)
{
    const U n = s->n;
    if (make) { d->p = Take(n * 2 + 2); d->room = (W)(n * 2 + 2); }
    if (!d->p) return 0xc0000017;
    if (d->room < n * 2) return 0x80000005;
    d->n = (W)(ToW(d->p, n, s->p, n) * 2);
    if (d->n + 2 <= d->room) ((W *)d->p)[d->n / 2] = 0;
    return 0;
}
U WINAPI N_RtlUnicodeStringToAnsiString(Counted *d, const Counted *s, BYTE make)
{
    const U n = s->n / 2;
    if (make) { d->p = Take(n * 2 + 1); d->room = (W)(n * 2 + 1); }
    if (!d->p) return 0xc0000017;
    if (d->room < n + 1) return 0x80000005;
    d->n = (W)ToA(d->p, d->room - 1, s->p, n);
    ((char *)d->p)[d->n] = 0;
    return 0;
}
void WINAPI N_RtlFreeUnicodeString(Counted *s) { Drop(s->p); memset(s, 0, sizeof *s); }
void WINAPI N_RtlFreeAnsiString(Counted *s) { Drop(s->p); memset(s, 0, sizeof *s); }
U WINAPI N_RtlMultiByteToUnicodeN(W *d, U room, DWORD *got, const char *s, U n)
{
    const U r = ToW(d, room / 2, s, n < room / 2 ? n : room / 2) * 2;
    if (got) *got = r;
    return 0;
}
U WINAPI N_RtlUnicodeToMultiByteN(char *d, U room, DWORD *got, const W *s, U n)
{
    const U r = ToA(d, room, s, n / 2 < room ? n / 2 : room);
    if (got) *got = r;
    return 0;
}
// SIDs, which NTDLL would take from its own heap.
U WINAPI N_RtlAllocateAndInitializeSid(const BYTE *auth, BYTE n, U a, U b, U c, U d, U e, U f, U g, U h, void **sid)
{
    const U sub[8] = {a, b, c, d, e, f, g, h};
    BYTE *s = (BYTE *)Take(8 + n * 4);
    if (!s || n > 8) return 0xc0000078;
    s[0] = 1; s[1] = n;
    memcpy(s + 2, auth, 6);
    memcpy(s + 8, sub, n * 4);
    *sid = s;
    return 0;
}
void *WINAPI N_RtlFreeSid(void *s) { Drop(s); return 0; }
// Environment blocks, Unicode strings with an empty one at the end. The block
// of the process itself is the core's.
U WINAPI N_RtlCreateEnvironment(BOOLEAN copy, W **e)
{
    *e = copy ? N_GetEnvironmentStringsW() : (W *)Take(4);
    return *e ? 0 : 0xc0000017;
}
U WINAPI N_RtlDestroyEnvironment(W *e) { Drop(e); return 0; }
static W *EnvironmentAt(W *e, const W *name, U n, U *size)
{
    while (*e)
    {
        const U l = LenW(e);
        U i = 0;
        while (i < n && i < l && Case(e[i], TRUE) == Case(name[i], TRUE)) ++i;
        if (i == n && e[i] == '=') { *size = l; return e; }
        e += l + 1;
    }
    *size = 0;
    return e;
}
U WINAPI N_RtlQueryEnvironmentVariable_U(W *e, const Counted *name, Counted *v)
{
    W *own = e ? 0 : N_GetEnvironmentStringsW();
    U l, r = 0;
    const W *at = EnvironmentAt(e ? e : own, name->p, name->n / 2, &l);
    if (!l) r = 0xc0000100;
    else
    {
        const U n = l - name->n / 2 - 1;
        v->n = (W)(n * 2);
        if (v->room < n * 2) r = 0xc0000023;
        else { memcpy(v->p, at + name->n / 2 + 1, n * 2); if (v->room >= n * 2 + 2) ((W *)v->p)[n] = 0; }
    }
    Drop(own);
    return r;
}
U WINAPI N_RtlSetEnvironmentVariable(W **block, const Counted *name, const Counted *v)
{
    if (!block)
    {
        W *n = (W *)Take(name->n + 2), *t = v && v->p ? (W *)Take(v->n + 2) : 0;
        memcpy(n, name->p, name->n);
        if (t) memcpy(t, v->p, v->n);
        N_SetEnvironmentVariableW((U)n, (U)t);
        Drop(n); Drop(t);
        return 0;
    }
    W *e = *block;
    U all = 0, l, at = 0;
    while (e[all]) all += LenW(e + all) + 1;
    W *t = (W *)Take((all + 4) * 2 + name->n + (v ? v->n : 0)), *old = EnvironmentAt(e, name->p, name->n / 2, &l);
    if (!l) old = e + all;
    memcpy(t, e, (old - e) * 2);
    at = old - e;
    if (v && v->p)
    {
        memcpy(t + at, name->p, name->n); at += name->n / 2;
        t[at++] = '=';
        memcpy(t + at, v->p, v->n); at += v->n / 2;
        t[at++] = 0;
    }
    if (l) { old += l + 1; memcpy(t + at, old, (all - (old - e)) * 2); }
    *block = t;
    Drop(e);
    return 0;
}
U WINAPI N_RtlSetCurrentEnvironment(W *e, W **before)
{
    if (before) *before = N_GetEnvironmentStringsW();
    for (W *p = e; *p; p += LenW(p) + 1)
    {
        U i = 1;
        while (p[i] && p[i] != '=') ++i;
        if (!p[i]) continue;
        p[i] = 0;
        N_SetEnvironmentVariableW((U)p, (U)(p + i + 1));
        p[i] = '=';
    }
    Drop(e);
    return 0;
}
U WINAPI N_RtlExpandEnvironmentStrings_U(W *e, const Counted *s, Counted *d, DWORD *need)
{
    const W *p = s->p, *end = p + s->n / 2;
    W *own = e ? 0 : N_GetEnvironmentStringsW(), *out = d->p;
    U n = 0;
    const U room = d->room / 2;
    while (p < end)
    {
        if (*p == '%')
        {
            const W *q = p + 1;
            while (q < end && *q != '%') ++q;
            U l = 0;
            const W *v = q < end ? EnvironmentAt(e ? e : own, p + 1, q - p - 1, &l) : 0;
            if (l) { for (v += q - p; *v; ++v, ++n) if (n < room) out[n] = *v; p = q + 1; continue; }
        }
        if (n < room) out[n] = *p;
        ++n; ++p;
    }
    if (n < room) out[n] = 0;
    if (need) *need = n * 2 + 2;
    d->n = (W)(n * 2);
    Drop(own);
    return n < room ? 0 : 0xc0000023;
}
U WINAPI N_NtOpenProcessToken(HANDLE p, U a, HANDLE *t) { return N_OpenProcessToken(p, a, t) ? 0 : 0xc0000022; }
U WINAPI N_NtQueryInformationToken(HANDLE t, U what, void *b, U n, DWORD *need) { (void)t; return Token(what, b, n, need); }
U WINAPI N_NtAdjustPrivilegesToken(HANDLE t, U d, void *s, U n, void *p, DWORD *r) { (void)t; (void)d; (void)s; (void)n; (void)p; if (r) *r = 0; return 0; }
U WINAPI N_RtlAdjustPrivilege(U p, U on, U thread, BYTE *was) { (void)p; (void)on; (void)thread; if (was) *was = 0; return 0; }
U WINAPI N_NtSetInformationProcess(HANDLE p, U what, void *b, U n) { (void)p; (void)what; (void)b; (void)n; return 0; }
U WINAPI N_NtQueryInformationProcess(HANDLE p, U what, void *b, U n, DWORD *got)
{
    (void)p; (void)what;
    memset(b, 0, n);
    if (got) *got = n;
    return 0;
}
// OPENGL32 of NT asks GDI for the formats of the card's OpenGL driver, where
// that of Windows 98 asks the driver. This is the core's driver.
static FARPROC Card(HDC d, const char *name)
{
    static HMODULE m;
    const int escape = 0x1101;
    if (ExtEscape(d, QUERYESCSUPPORT, 4, (LPCSTR)&escape, 0, 0) <= 0) return 0;
    if (!m) m = LoadLibraryA("NEO98GL32.DLL");
    return m ? GetProcAddress(m, name) : 0;
}
U WINAPI N_GdiDescribePixelFormat(HDC d, U format, U n, void *p)
{
    U (WINAPI *f)(HDC, U, U, void *) = (void *)Card(d, "DrvDescribePixelFormat");
    return f ? f(d, format, n, p) : 0;
}
U WINAPI N_GdiSetPixelFormat(HDC d, U format)
{
    U (WINAPI *f)(HDC, U) = (void *)Card(d, "DrvSetPixelFormat");
    return f ? f(d, format) : 0;
}
U WINAPI N_GdiSwapBuffers(HDC d)
{
    U (WINAPI *f)(HDC) = (void *)Card(d, "DrvSwapBuffers");
    return f ? f(d) : 0;
}
// OPENGL_GETINFO names the driver, in Unicode on NT.
int WINAPI N_ExtEscape(HDC d, int what, int in, LPCSTR i, int out, LPSTR o)
{
    const int r = ExtEscape(d, what, in, i, out, o);
    if (what == 0x1101 && r > 0 && o && out >= 0x214)
    {
        char name[32];
        U n = 0;
        while (n < 31 && o[8 + n]) { name[n] = o[8 + n]; ++n; }
        name[n] = 0;
        WideCopy((W *)(o + 8), name, 262);
    }
    return r;
}
// What Task Manager asks of the kernel. The core does not measure the time of
// a processor or a process, so the processor is always idle here.
static U PutProcesses(BYTE *b, U n, DWORD *got)
{
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e;
    U at = 0, last = 0, more;
    if (s == INVALID_HANDLE_VALUE) return 0xc0000001;
    memset(&e, 0, sizeof e);
    e.dwSize = sizeof e;
    // The first is the idle process, number 0, which has no name.
    for (more = 1; more; )
    {
        const char *name = at ? e.szExeFile : "", *q;
        for (q = name; *q; ++q) if (*q == '\\') name = q + 1;
        const U threads = at ? e.cntThreads : 1, l = Len(name), head = 0x88 + threads * 0x40;
        const U size = (head + l * 2 + 2 + 7) & ~7u;
        if (at + size <= n)
        {
            BYTE *r = b + at;
            memset(r, 0, size);
            if (at) *(U *)(b + last) = at - last;
            *(U *)(r + 4) = threads;
            if (!at) *(ULONGLONG *)(r + 0x30) = GetTickCount() * 10000ull;
            if (l)
            {
                *(W *)(r + 0x38) = (W)(l * 2);
                *(W *)(r + 0x3a) = (W)(l * 2 + 2);
                *(W **)(r + 0x3c) = (W *)(r + head);
                WideCopy((W *)(r + head), name, l + 1);
            }
            *(U *)(r + 0x40) = at ? 8 : 0;
            *(U *)(r + 0x44) = at ? e.th32ProcessID : 0;
            *(U *)(r + 0x48) = at ? e.th32ParentProcessID : 0;
            last = at;
        }
        more = at ? Process32Next(s, &e) : Process32First(s, &e);
        at += size;
    }
    CloseHandle(s);
    if (got) *got = at;
    return at <= n ? 0 : 0xc0000004;
}
U WINAPI N_NtQuerySystemInformation(U what, void *b, U n, DWORD *got)
{
    const U need = what == 0 ? 0x2c : what == 2 ? 0x138 : what == 8 ? 0x30 : what == 0x15 ? 0x24 : 0;
    U *v = b;
    if (what == 5) return PutProcesses(b, n, got);
    if (got) *got = need;
    if (!need) return STATUS_NOT_IMPLEMENTED;
    if (n < need) return 0xc0000004;
    MEMORYSTATUS m;
    SYSTEM_INFO i;
    m.dwLength = sizeof m;
    GlobalMemoryStatus(&m);
    GetSystemInfo(&i);
    memset(b, 0, need);
    const ULONGLONG idle = GetTickCount() * 10000ull;
    const U page = i.dwPageSize ? i.dwPageSize : 4096;
    if (what == 0)
    {
        v[1] = 100000; v[2] = page; v[3] = m.dwTotalPhys / page;
        v[4] = 1; v[5] = v[3]; v[6] = i.dwAllocationGranularity;
        v[7] = (U)i.lpMinimumApplicationAddress; v[8] = (U)i.lpMaximumApplicationAddress;
        v[9] = 1; *(BYTE *)(v + 10) = 1;
    }
    else if (what == 2)
    {
        const U limit = m.dwTotalPhys / page + m.dwTotalPageFile / page;
        const U left = m.dwAvailPhys / page + m.dwAvailPageFile / page;
        *(ULONGLONG *)b = idle;
        v[11] = m.dwAvailPhys / page;
        v[12] = v[14] = limit > left ? limit - left : 0;
        v[13] = limit;
    }
    else if (what == 8) { ((ULONGLONG *)b)[0] = idle; ((ULONGLONG *)b)[1] = idle; }
    return 0;
}
U WINAPI N_NtSetSystemInformation(U what, void *b, U n) { (void)what; (void)b; (void)n; return STATUS_NOT_IMPLEMENTED; }
// Programs ask the kernel itself only for pipes and devices of NT's services,
// and those are not there. Any other answer makes RPC try again and again.
U WINAPI N_NtCreateFile(HANDLE *h, U access, void *o, void *io, void *size, U attributes, U share, U how, U options, void *ea, U bytes)
{
    (void)access; (void)o; (void)io; (void)size; (void)attributes; (void)share; (void)how; (void)options; (void)ea; (void)bytes;
    *h = 0;
    return 0xc0000034;
}
U WINAPI N_NtOpenFile(HANDLE *h, U access, void *o, void *io, U share, U options)
{
    (void)access; (void)o; (void)io; (void)share; (void)options;
    *h = 0;
    return 0xc0000034;
}
U WINAPI N_NtOpenSymbolicLinkObject(HANDLE *h, U a, void *o) { (void)h; (void)a; (void)o; return 0xc0000034; }
U WINAPI N_NtQuerySymbolicLinkObject(HANDLE h, void *s, DWORD *n) { (void)h; (void)s; (void)n; return 0xc0000008; }
U WINAPI N_NtCreatePagingFile(void *a, void *b, void *c, U d) { (void)a; (void)b; (void)c; (void)d; return 0; }

// Memory, locks and waiting, which NTDLL would ask NT's kernel for.
static U Status(BOOL ok)
{
    if (ok) return 0;
    switch (GetLastError())
    {
    case ERROR_FILE_NOT_FOUND: return 0xc0000034;
    case ERROR_PATH_NOT_FOUND: return 0xc000003a;
    case ERROR_ACCESS_DENIED: return 0xc0000022;
    case ERROR_INVALID_HANDLE: return 0xc0000008;
    case ERROR_NOT_ENOUGH_MEMORY: return 0xc0000017;
    case ERROR_ALREADY_EXISTS: return 0xc0000035;
    }
    return 0xc0000001;
}
void *WINAPI N_RtlCreateHeap(U f, void *base, U reserve, U commit, void *lock, void *more) { (void)base; (void)lock; (void)more; return HeapCreate(f & 5, commit, f & 2 ? 0 : reserve); }
void *WINAPI N_RtlDestroyHeap(HANDLE h) { return HeapDestroy(h) ? 0 : h; }
U WINAPI N_NtAllocateVirtualMemory(HANDLE p, void **base, U zero, U *size, U type, U protect)
{
    (void)p; (void)zero;
    void *r = VirtualAlloc(*base, *size, type, protect);
    if (!r) return Status(FALSE);
    *base = r;
    *size = (*size + 4095) & ~4095u;
    return 0;
}
U WINAPI N_NtFreeVirtualMemory(HANDLE p, void **base, U *size, U type) { (void)p; return Status(VirtualFree(*base, *size, type)); }
U WINAPI N_NtProtectVirtualMemory(HANDLE p, void **base, U *size, U protect, DWORD *old) { (void)p; return Status(VirtualProtect(*base, *size, protect, old)); }
U WINAPI N_RtlInitializeCriticalSection(CRITICAL_SECTION *c) { InitializeCriticalSection(c); return 0; }
U WINAPI N_RtlDeleteCriticalSection(CRITICAL_SECTION *c) { DeleteCriticalSection(c); return 0; }
U WINAPI N_RtlEnterCriticalSection(CRITICAL_SECTION *c) { EnterCriticalSection(c); return 0; }
U WINAPI N_RtlLeaveCriticalSection(CRITICAL_SECTION *c) { LeaveCriticalSection(c); return 0; }
void WINAPI N_RtlAcquirePebLock(void) { EnterCriticalSection(&guard); }
void WINAPI N_RtlReleasePebLock(void) { LeaveCriticalSection(&guard); }
// Times to wait: 100 ns each, negative from now, null for ever.
static DWORD Wait(const LONGLONG *t)
{
    if (!t) return INFINITE;
    ULONGLONG span;
    if (*t <= 0) span = -*t;
    else
    {
        LONGLONG now;
        GetSystemTimeAsFileTime((FILETIME *)&now);
        span = *t > now ? *t - now : 0;
    }
    // Without the division of 64-bit numbers of a runtime library.
    U high = (U)(span >> 32), low = (U)span, r;
    if (high >= 10000) return INFINITE - 1;
    __asm__("divl %4" : "=a"(r), "=d"(low) : "a"(low), "d"(high), "r"(10000));
    return r;
}
static U Waited(DWORD r) { return r == WAIT_TIMEOUT ? 0x102 : r == WAIT_IO_COMPLETION ? 0xc0 : r == WAIT_FAILED ? Status(FALSE) : r; }
U WINAPI N_NtWaitForSingleObject(HANDLE h, BYTE alert, const LONGLONG *t) { return Waited(WaitForSingleObjectEx(h, Wait(t), alert)); }
U WINAPI N_NtWaitForMultipleObjects(U n, const HANDLE *h, U any, BYTE alert, const LONGLONG *t) { return Waited(WaitForMultipleObjectsEx(n, h, !any, Wait(t), alert)); }
U WINAPI N_NtDelayExecution(BYTE alert, const LONGLONG *t) { SleepEx(Wait(t), alert); return 0; }
typedef struct { U size; HANDLE root; Counted *name; U flags; void *security, *quality; } Object;
// \BaseNamedObjects\Name and a bare name are the same object here.
static char *ObjectName(const Object *o)
{
    if (!o || !o->name || !o->name->n) return 0;
    char *t = NarrowN(o->name->p, o->name->n / 2), *leaf = t;
    for (char *p = t; *p; ++p) if (*p == '\\') leaf = p + 1;
    char *r = Take(Len(leaf) + 1);
    lstrcpyA(r, leaf);
    Drop(t);
    return r;
}
U WINAPI N_NtCreateEvent(HANDLE *h, U access, const Object *o, U type, BYTE set)
{
    (void)access;
    char *n = ObjectName(o);
    *h = CreateEventA(0, !type, set, n);
    const U r = !*h ? Status(FALSE) : GetLastError() == ERROR_ALREADY_EXISTS ? 0x40000000 : 0;
    Drop(n);
    return r;
}
U WINAPI N_NtOpenEvent(HANDLE *h, U access, const Object *o)
{
    char *n = ObjectName(o);
    *h = n ? OpenEventA(access, FALSE, n) : 0;
    Drop(n);
    return *h ? 0 : 0xc0000034;
}
U WINAPI N_NtSetEvent(HANDLE h, DWORD *was) { if (was) *was = 0; return Status(SetEvent(h)); }
U WINAPI N_NtResetEvent(HANDLE h, DWORD *was) { if (was) *was = 0; return Status(ResetEvent(h)); }
U WINAPI N_NtClearEvent(HANDLE h) { return Status(ResetEvent(h)); }
U WINAPI N_NtPulseEvent(HANDLE h, DWORD *was) { if (was) *was = 0; return Status(PulseEvent(h)); }
U WINAPI N_NtCreateSemaphore(HANDLE *h, U access, const Object *o, LONG n, LONG max)
{
    (void)access;
    char *s = ObjectName(o);
    *h = CreateSemaphoreA(0, n, max, s);
    Drop(s);
    return Status(*h != 0);
}
U WINAPI N_NtReleaseSemaphore(HANDLE h, LONG n, LONG *was) { return Status(ReleaseSemaphore(h, n, was)); }
U WINAPI N_NtDuplicateObject(HANDLE p, HANDLE h, HANDLE q, HANDLE *r, U access, U inherit, U options) { return Status(DuplicateHandle(p, h, q, r, access, inherit != 0, options)); }
U WINAPI N_NtQuerySystemTime(FILETIME *t) { GetSystemTimeAsFileTime(t); return 0; }
U WINAPI N_NtQueryPerformanceCounter(LARGE_INTEGER *t, LARGE_INTEGER *f) { QueryPerformanceCounter(t); if (f) QueryPerformanceFrequency(f); return 0; }
U WINAPI N_NtTerminateProcess(HANDLE p, U code) { if (!p || p == GetCurrentProcess()) ExitProcess(code); return Status(TerminateProcess(p, code)); }
U WINAPI N_NtTerminateThread(HANDLE t, U code) { return Status(TerminateThread(t, code)); }
U WINAPI N_NtSetInformationThread(HANDLE t, U what, void *b, U n) { (void)t; (void)what; (void)b; (void)n; return 0; }
U WINAPI N_NtOpenThreadToken(HANDLE t, U a, U self, HANDLE *r) { (void)t; (void)a; (void)self; (void)r; return 0xc000007c; }
// Windows NT Workstation.
BYTE WINAPI N_RtlGetNtProductType(U *type) { *type = 1; return TRUE; }
U WINAPI N_RtlOemStringToUnicodeString(Counted *d, const Counted *s, BYTE make)
{
    Counted t = *s;
    t.p = Take(s->n + 1);
    OemToCharBuffA(s->p, t.p, s->n);
    const U r = N_RtlAnsiStringToUnicodeString(d, &t, make);
    Drop(t.p);
    return r;
}
U WINAPI N_RtlUnicodeStringToOemString(Counted *d, const Counted *s, BYTE make)
{
    const U r = N_RtlUnicodeStringToAnsiString(d, s, make);
    if (!r) CharToOemBuffA(d->p, d->p, d->n);
    return r;
}
U WINAPI N_RtlUpcaseUnicodeStringToOemString(Counted *d, const Counted *s, BYTE make)
{
    const U r = N_RtlUnicodeStringToAnsiString(d, s, make);
    if (!r) { CharUpperBuffA(d->p, d->n); CharToOemBuffA(d->p, d->p, d->n); }
    return r;
}
void WINAPI N_RtlFreeOemString(Counted *s) { Drop(s->p); memset(s, 0, sizeof *s); }
W WINAPI N_RtlUpcaseUnicodeChar(W c) { return Case(c, TRUE); }
U WINAPI N_RtlUpcaseUnicodeString(Counted *d, const Counted *s, BYTE make)
{
    if (make) { d->p = Take(s->n + 2); d->room = s->n; }
    if (d->room < s->n) return 0x80000005;
    for (U i = 0; i < s->n / 2; ++i) ((W *)d->p)[i] = Case(((W *)s->p)[i], TRUE);
    d->n = s->n;
    return 0;
}
int WINAPI N_RtlCompareUnicodeString(const Counted *a, const Counted *b, BYTE fold)
{
    const U n = (a->n < b->n ? a->n : b->n) / 2;
    for (U i = 0; i < n; ++i)
    {
        const W x = fold ? Case(((W *)a->p)[i], TRUE) : ((W *)a->p)[i], y = fold ? Case(((W *)b->p)[i], TRUE) : ((W *)b->p)[i];
        if (x != y) return (int)x - (int)y;
    }
    return (int)a->n - (int)b->n;
}
BYTE WINAPI N_RtlEqualUnicodeString(const Counted *a, const Counted *b, BYTE fold) { return a->n == b->n && !N_RtlCompareUnicodeString(a, b, fold); }

// The registry as the kernel has it: keys by their full path. A key opened here
// is a key of ADVAPI32; its handle is kept in a list so that NtClose knows it.
static HKEY opened[512];
static BOOL OurKey(HANDLE h, BOOL take)
{
    BOOL found = FALSE;
    EnterCriticalSection(&guard);
    for (int i = 0; h && i < 512 && !found; ++i) if (opened[i] == (HKEY)h) { found = TRUE; if (take) opened[i] = 0; }
    LeaveCriticalSection(&guard);
    return found;
}
static void KeepKey(HKEY k)
{
    EnterCriticalSection(&guard);
    for (int i = 0; i < 512; ++i) if (!opened[i]) { opened[i] = k; break; }
    LeaveCriticalSection(&guard);
}
U WINAPI N_NtClose(HANDLE h)
{
    if (OurKey(h, TRUE)) { RegCloseKey((HKEY)h); return 0; }
    return CloseHandle(h) ? 0 : 0xc0000008;
}
static U KeyStatus(LONG r)
{
    return !r ? 0 : r == ERROR_FILE_NOT_FOUND ? 0xc0000034 : r == ERROR_NO_MORE_ITEMS ? 0x8000001a : r == ERROR_ACCESS_DENIED ? 0xc0000022
         : r == ERROR_INVALID_HANDLE || r == 6 ? 0xc0000008 : 0xc0000001;
}
static char *After(char *s, const char *start)
{
    for (; *start; ++s, ++start) if ((char)Case((BYTE)*s, TRUE) != *start) return 0;
    return *s == '\\' ? s + 1 : *s ? 0 : s;
}
static U OpenNtKey(HKEY *k, const Object *o, BOOL make, DWORD *how)
{
    char *t = NarrowN(o->name ? o->name->p : 0, o->name ? o->name->n / 2 : 0), *p = t, *q;
    HKEY root = o->root;
    if (*p == '\\')
    {
        root = 0;
        if ((q = After(p, "\\REGISTRY\\MACHINE"))) root = HKEY_LOCAL_MACHINE, p = q;
        else if ((q = After(p, "\\REGISTRY\\USER")))
        {
            root = HKEY_USERS; p = q;
            // The user is named by the security identifier.
            if (p[0] == 'S' && p[1] == '-') { root = HKEY_CURRENT_USER; while (*p && *p != '\\') ++p; if (*p) ++p; }
        }
    }
    LONG r = !root ? ERROR_FILE_NOT_FOUND : make ? RegCreateKeyExA(root, p, 0, 0, 0, KEY_ALL_ACCESS, 0, k, how) : RegOpenKeyExA(root, p, 0, KEY_READ, k);
    Drop(t);
    if (!r) KeepKey(*k);
    return KeyStatus(r);
}
U WINAPI N_NtOpenKey(HKEY *k, U access, const Object *o) { (void)access; return OpenNtKey(k, o, FALSE, 0); }
U WINAPI N_NtCreateKey(HKEY *k, U access, const Object *o, U title, void *c, U options, DWORD *how) { (void)access; (void)title; (void)c; (void)options; return OpenNtKey(k, o, TRUE, how); }
U WINAPI N_NtDeleteKey(HKEY k) { return KeyStatus(RegDeleteKeyA(k, "")); }
U WINAPI N_NtFlushKey(HKEY k) { return KeyStatus(RegFlushKey(k)); }
U WINAPI N_NtDeleteValueKey(HKEY k, const Counted *n) { char *t = NarrowN(n->p, n->n / 2); const LONG r = RegDeleteValueA(k, t); Drop(t); return KeyStatus(r); }
U WINAPI N_NtSetValueKey(HKEY k, const Counted *n, U title, U type, const void *b, U size)
{
    (void)title;
    W *t = (W *)Take(n->n + 2);
    memcpy(t, n->p, n->n);
    const LONG r = N_RegSetValueExW(k, t, 0, type, b, size);
    Drop(t);
    return KeyStatus(r);
}
// One value in one of the three forms: 0 its name, 1 name and data, 2 data.
static U ValueInfo(HKEY k, const W *name, U form, U *b, U room, DWORD *need)
{
    DWORD type = 0, size = 0;
    LONG r = N_RegQueryValueExW(k, name, 0, &type, 0, &size);
    if (r) return KeyStatus(r);
    const U chars = LenW(name) * 2, head = form == 0 ? 12 : form == 1 ? 20 : 12, at = form == 1 ? (head + chars + 7) & ~7u : head;
    const U all = form == 0 ? head + chars : at + size;
    if (form > 2) return 0xc000000d;
    if (need) *need = all;
    if (room < head) return 0xc0000023;
    b[0] = 0; b[1] = type;
    if (form == 1) { b[2] = at; b[3] = size; b[4] = chars; } else b[2] = form ? size : chars;
    if (room < all) return 0x80000005;
    if (form < 2) memcpy((char *)b + head, name, chars);
    if (form) r = N_RegQueryValueExW(k, name, 0, 0, (char *)b + at, &size);
    return KeyStatus(r);
}
U WINAPI N_NtQueryValueKey(HKEY k, const Counted *n, U form, U *b, U room, DWORD *need)
{
    W *t = (W *)Take(n->n + 2);
    memcpy(t, n->p, n->n);
    const U r = ValueInfo(k, t, form, b, room, need);
    Drop(t);
    return r;
}
U WINAPI N_NtEnumerateValueKey(HKEY k, U i, U form, U *b, U room, DWORD *need)
{
    W *t = (W *)Take(32768);
    DWORD n = 16383;
    const LONG r = N_RegEnumValueW(k, i, t, &n, 0, 0, 0, 0);
    const U s = r ? KeyStatus(r) : ValueInfo(k, t, form, b, room, need);
    Drop(t);
    return s;
}
U WINAPI N_NtEnumerateKey(HKEY k, U i, U form, U *b, U room, DWORD *need)
{
    W name[260];
    DWORD n = 260;
    if (form > 1) return 0xc000000d;
    const LONG r = N_RegEnumKeyExW(k, i, name, &n, 0, 0, 0, 0);
    if (r) return KeyStatus(r);
    const U head = form ? 24 : 16, all = head + n * 2;
    if (need) *need = all;
    if (room < head) return 0xc0000023;
    memset(b, 0, head);
    if (form) b[3] = ~0u;
    b[head / 4 - 1] = n * 2;
    if (room < all) return 0x80000005;
    memcpy((char *)b + head, name, n * 2);
    return 0;
}
U WINAPI N_NtQueryKey(HKEY k, U form, U *b, U room, DWORD *need)
{
    DWORD v[6];
    if (form != 2) return 0xc0000002;
    if (need) *need = 44;
    if (room < 44) return 0xc0000023;
    const LONG r = N_RegQueryInfoKeyW(k, 0, 0, 0, v, v + 1, v + 2, v + 3, v + 4, v + 5, 0, 0);
    if (r) return KeyStatus(r);
    memset(b, 0, 44);
    b[3] = ~0u; b[5] = v[0]; b[6] = v[1] * 2; b[8] = v[3]; b[9] = v[4] * 2; b[10] = v[5];
    return 0;
}

// NTDLL raises an exception through its kernel; here the core does that.
void WINAPI N_RtlRaiseException(const EXCEPTION_RECORD *e)
{
    RaiseException(e->ExceptionCode, e->ExceptionFlags & 1, e->NumberParameters, e->ExceptionInformation);
}
void WINAPI N_RtlRaiseStatus(U status) { RaiseException(status, 1, 0, 0); }

#include "nt4.h"

// NTDLL takes and frees the memory of strings through two pointers that the
// start of a process sets on NT. The first call through a pointer in these two
// functions names them; it is read before their code is replaced.
static void *WINAPI TakeString(U n) { return Take(n); }
static void WINAPI DropString(void *p) { Drop(p); }
static void SetRoutine(char *nt, const BYTE *p, void *routine)
{
    const U size = ((IMAGE_NT_HEADERS *)(nt + ((U *)nt)[15]))->OptionalHeader.SizeOfImage;
    for (int i = 0; i < 160; ++i)
        if (p[i] == 0xff && p[i + 1] == 0x15)
        {
            U *at = *(U **)(p + i + 2);
            if ((U)at - (U)nt < size && !*at) { *at = (U)routine; return; }
        }
}
// The functions of NTDLL call each other without its export table. So the
// first bytes of each one the layer has become a jump to the layer's.
#include "nt5.h"
static void JoinNtdll(HINSTANCE self)
{
    char *nt = (char *)GetModuleHandleA("NTDLL.DLL"), *me = (char *)self;
    if (!nt) return;
    SetRoutine(nt, (BYTE *)GetProcAddress((HMODULE)nt, "RtlCreateUnicodeString"), TakeString);
    const IMAGE_EXPORT_DIRECTORY *d[2];
    char *base[2] = {me, nt};
    for (int i = 0; i < 2; ++i)
        d[i] = (void *)(base[i] + ((IMAGE_NT_HEADERS *)(base[i] + *(U *)(base[i] + 60)))->OptionalHeader.DataDirectory[0].VirtualAddress);
#define NAME(i, k) (base[i] + ((U *)(base[i] + d[i]->AddressOfNames))[k])
#define PLACE(i, k) (base[i] + ((U *)(base[i] + d[i]->AddressOfFunctions))[((W *)(base[i] + d[i]->AddressOfNameOrdinals))[k]])
    // Both lists are in order.
    for (U a = 0, b = 0; a < d[0]->NumberOfNames && b < d[1]->NumberOfNames;)
    {
        const char *x = NAME(0, a), *y = NAME(1, b);
        while (*x && *x == *y) ++x, ++y;
        if (*x == *y)
        {
            BYTE *at = (BYTE *)PLACE(1, b);
            DWORD old;
            if (!lstrcmpA(NAME(1, b), "RtlFreeUnicodeString")) SetRoutine(nt, at, DropString);
            if (VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old))
            {
                at[0] = 0xe9;
                *(U *)(at + 1) = (U)PLACE(0, a) - (U)at - 5;
                VirtualProtect(at, 5, old, &old);
            }
            ++a; ++b;
        }
        else if ((BYTE)*x < (BYTE)*y) ++a; else ++b;
    }
    FlushInstructionCache(GetCurrentProcess(), 0, 0);
}

// The block of the process that NT's programs reach through fs:[30h] and read
// without a function: mostly the heap, at 18h, and the start parameters.
static U process[256], parameters[64];
static void Text(U at, const char *t) { W *w = Widen(t); parameters[at] = LenW(w) * 0x20002 + 0x20000; parameters[at + 1] = (U)w; }
// The page every program of NT can read: the version, the kind of Windows and
// the folder. Its clocks stand still; the ones of the core run.
static void SharedPage(void)
{
    BYTE *p = VirtualAlloc((void *)0x7ffe0000, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p != (BYTE *)0x7ffe0000) return;
    char t[MAX_PATH];
    *(U *)p = GetTickCount();
    *(U *)(p + 4) = 1 << 24;                                // milliseconds a tick, in 8.24
    GetSystemTimeAsFileTime((FILETIME *)(p + 0x14));
    *(U *)(p + 0x1c) = *(U *)(p + 0x18);
    *(U *)(p + 0x2c) = 0x14c014c;                           // programs for the 386
    if (GetWindowsDirectoryA(t, sizeof t)) WideCopy((W *)(p + 0x30), t, MAX_PATH);
    *(U *)(p + 0x264) = 1; *(U *)(p + 0x268) = 1;           // Professional
    *(U *)(p + 0x26c) = 5;
    p[0x276] = p[0x277] = p[0x27c] = 1;                     // compare-exchange, MMX, time stamp
    DWORD was;
    VirtualProtect(p, 4096, PAGE_READONLY, &was);
}
static void MakeProcess(void)
{
    SharedPage();
    char t[MAX_PATH];
    process[2] = (U)GetModuleHandleA(0);
    process[4] = (U)parameters;
    process[6] = (U)GetProcessHeap();
    // The locks of the list of loaded files and of this block; SFC.DLL takes the first.
    static CRITICAL_SECTION loaderLock;
    InitializeCriticalSection(&loaderLock);
    process[0xa0 / 4] = (U)&loaderLock; process[0x1c / 4] = (U)&guard;
    process[0x64 / 4] = 1;                                  // processors
    process[0xa4 / 4] = 5; process[0xac / 4] = 2195 | 0x400 << 16; process[0xb0 / 4] = 2;
    // The list of loaded files has one entry here, the program.
    static U loader[10], entry[16];
    process[3] = (U)loader;
    loader[0] = sizeof loader; loader[1] = 1;
    for (int i = 0; i < 3; ++i)
    {
        entry[i * 2] = entry[i * 2 + 1] = (U)(loader + 3 + i * 2);
        loader[3 + i * 2] = loader[4 + i * 2] = (U)(entry + i * 2);
    }
    *t = 0; GetModuleFileNameA(0, t, sizeof t);
    const char *leaf = t;
    for (const char *s = t; *s; ++s) if (*s == '\\') leaf = s + 1;
    entry[6] = process[2];
    W *full = Widen(t), *base = Widen(leaf);
    entry[9] = LenW(full) * 0x20002 + 0x20000; entry[10] = (U)full;
    entry[11] = LenW(base) * 0x20002 + 0x20000; entry[12] = (U)base;
    parameters[0] = parameters[1] = sizeof parameters;
    parameters[2] = 1; // its pointers are pointers, not offsets
    parameters[6] = (U)GetStdHandle(STD_INPUT_HANDLE);
    parameters[7] = (U)GetStdHandle(STD_OUTPUT_HANDLE);
    parameters[8] = (U)GetStdHandle(STD_ERROR_HANDLE);
    *t = 0; GetCurrentDirectoryA(sizeof t, t); Text(9, t);
    *t = 0; GetModuleFileNameA(0, t, sizeof t); Text(14, t);
    Text(16, GetCommandLineA());
}
BOOL WINAPI Entry(HINSTANCE i, DWORD why, void *x)
{
    (void)x;
    if (why == DLL_PROCESS_ATTACH) { InitializeCriticalSection(&guard); slotKeeper = TlsAlloc(); MakeProcess(); JoinNtdll(i); }
    if (why == DLL_THREAD_DETACH) SlotsOfThreadEnd();
    if (why == DLL_PROCESS_ATTACH || why == DLL_THREAD_ATTACH) __asm__ volatile("movl %0, %%fs:0x30" : : "r"(process));
    return TRUE;
}
