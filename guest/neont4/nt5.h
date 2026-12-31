// SPDX-License-Identifier: GPL-2.0-or-later
// What the programs of Windows 2000 use beyond those of NT 4.0.

// ---------------------------------------------------------- versions, names
typedef struct { DWORD size, major, minor, build, platform; W csd[128]; W sp_major, sp_minor, suite; BYTE product, reserved; } VersionW;
BOOL WINAPI N_VerifyVersionInfoW(VersionW *v, DWORD what, ULONGLONG how)
{
    VersionW now;
    memset(&now, 0, sizeof now);
    now.size = sizeof now;
    N_GetVersionExW((OSVERSIONINFOW *)&now);
    const U want[8] = {v->minor, v->major, v->build, v->platform, v->sp_minor, v->sp_major, v->suite, v->product},
            have[8] = {now.minor, now.major, now.build, now.platform, now.sp_minor, now.sp_major, now.suite, now.product};
    static const BYTE order[8] = {1, 0, 2, 3, 5, 4, 6, 7}; // the greater part of a number first
    BOOL okay = TRUE;
    for (int k = 0; k < 8 && okay; ++k)
    {
        const int i = order[k];
        if (!(what >> i & 1)) continue;
        const U rule = (U)(how >> (i * 3)) & 7, a = have[i], b = want[i];
        const BOOL pair = i == 0 || i == 1 || i == 4 || i == 5;
        // Version numbers compare as one: a greater major settles the minor.
        if (pair && rule > 1 && rule < 6 && a != b)
        {
            okay = rule < 4 ? a > b : a < b;
            if (okay && (i == 1 || i == 5)) what &= ~(1u << (i - 1));
            continue;
        }
        okay = rule == 1 ? a == b : rule == 2 ? a > b || (pair && (i == 1 || i == 5)) : rule == 3 ? a >= b : rule == 4 ? a < b || (pair && (i == 1 || i == 5))
             : rule == 5 ? a <= b : rule == 6 ? (a & b) == b : rule == 7 ? (a & b) != 0 : FALSE;
    }
    if (!okay) SetLastError(1150); // ERROR_OLD_WIN_VERSION
    return okay;
}
UINT WINAPI N_GetSystemWindowsDirectoryW(W *b, UINT n) { return N_GetWindowsDirectoryW((U)b, n); }
UINT WINAPI N_GetSystemWindowsDirectoryA(char *b, UINT n) { return GetWindowsDirectoryA(b, n); }
LANGID WINAPI N_GetUserDefaultUILanguage(void) { return GetSystemDefaultLangID(); }
LANGID WINAPI N_GetSystemDefaultUILanguage(void) { return GetSystemDefaultLangID(); }
BOOL WINAPI N_EnumUILanguagesW(BOOL (CALLBACK *p)(W *, LONG_PTR), DWORD f, LONG_PTR l)
{
    W t[8];
    (void)f;
    N_wsprintfW(t, (const W *)L"%04x", GetSystemDefaultLangID());
    p(t, l);
    return TRUE;
}
BOOL WINAPI N_IsValidLanguageGroup(U group, DWORD f) { (void)f; return group >= 1 && group <= 17; }
BOOL WINAPI N_SetThreadLocale(LCID l) { (void)l; return TRUE; }
BOOL WINAPI N_GetComputerNameExW(int kind, W *b, DWORD *n)
{
    char t[64] = "";
    DWORD k = sizeof t;
    if (kind == 2 || kind == 6) k = 0; // no domain
    else if (!GetComputerNameA(t, &k)) return FALSE;
    if (kind % 4) CharLowerA(t);
    if (*n <= k || !b) { *n = k + 1; SetLastError(ERROR_MORE_DATA); return FALSE; }
    WideCopy(b, t, *n);
    *n = k;
    return TRUE;
}
BOOL WINAPI N_DnsHostnameToComputerNameW(const W *host, W *b, DWORD *n)
{
    U k = 0;
    while (host[k] && host[k] != '.' && k < 15) ++k;
    if (*n <= k || !b) { *n = k + 1; SetLastError(ERROR_MORE_DATA); return FALSE; }
    for (U i = 0; i < k; ++i) b[i] = host[i] >= 'a' && host[i] <= 'z' ? host[i] - 32 : host[i];
    b[k] = 0;
    *n = k;
    return TRUE;
}
int WINAPI N_FoldStringW(DWORD f, const W *s, int n, W *d, int room)
{
    // Digits (80h) in their plain form; the other kinds are plain already in the ANSI code page.
    if (n < 0) n = LenW(s) + 1;
    if (!room) return n;
    if (room < n) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
    for (int i = 0; i < n; ++i) d[i] = (f & 0x80) && (s[i] == 0xb2 || s[i] == 0xb3) ? s[i] - 0xb0 + '0' : (f & 0x80) && s[i] == 0xb9 ? '1' : s[i];
    return n;
}
static BOOL (CALLBACK *page_found)(W *);
static BOOL CALLBACK PageFound(char *t) { W w[16]; WideCopy(w, t, 16); return page_found(w); }
BOOL WINAPI N_EnumSystemCodePagesW(BOOL (CALLBACK *p)(W *), DWORD f)
{
    EnterCriticalSection(&guard);
    page_found = p;
    const BOOL r = EnumSystemCodePagesA((CODEPAGE_ENUMPROCA)PageFound, f);
    LeaveCriticalSection(&guard);
    return r;
}
BOOL WINAPI N_GetCPInfoExW(UINT page, DWORD f, CPINFOEXW *w)
{
    CPINFOEXA a;
    if (!GetCPInfoExA(page, f, &a)) return FALSE;
    memcpy(w, &a, 18);
    w->UnicodeDefaultChar = a.UnicodeDefaultChar;
    w->CodePage = a.CodePage;
    WideCopy((W *)w->CodePageName, a.CodePageName, MAX_PATH);
    return TRUE;
}
BOOL WINAPI N_SystemTimeToTzSpecificLocalTime(void *zone, const SYSTEMTIME *u, SYSTEMTIME *l)
{
    FILETIME a, b;
    (void)zone;
    return SystemTimeToFileTime(u, &a) && FileTimeToLocalFileTime(&a, &b) && FileTimeToSystemTime(&b, l);
}

int WINAPI N_CompareStringA(LCID l, DWORD f, const char *a, int n, const char *b, int m)
{
    if (f & 0x10000000)
    {
        int k = 0;
        if (n > 0) { while (k < n && a[k]) ++k; n = k; }
        if (m > 0) { for (k = 0; k < m && b[k];) ++k; m = k; }
    }
    return CompareStringA(l, f & ~0x50000000, a, n, b, m);
}

// ------------------------------------------------------ processes, threads
BOOL WINAPI N_ProcessIdToSessionId(DWORD p, DWORD *s) { (void)p; *s = 0; return TRUE; }
BOOL WINAPI N_SetProcessWorkingSetSize(HANDLE p, U a, U b) { (void)p; (void)a; (void)b; return TRUE; }
BOOL WINAPI N_SetProcessAffinityMask(HANDLE p, U a) { (void)p; (void)a; return TRUE; }
BOOL WINAPI N_SetThreadPriorityBoost(HANDLE p, BOOL off) { (void)p; (void)off; return TRUE; }
BOOL WINAPI N_SetHandleInformation(HANDLE h, DWORD m, DWORD f) { (void)h; (void)m; (void)f; return TRUE; }
BOOL WINAPI N_GetHandleInformation(HANDLE h, DWORD *f) { (void)h; *f = 0; return TRUE; }
DWORD WINAPI N_SetCriticalSectionSpinCount(void *c, DWORD n) { (void)c; (void)n; return 0; }
BOOL WINAPI N_GetThreadTimes(HANDLE h, FILETIME *a, FILETIME *b, FILETIME *c, FILETIME *d)
{
    (void)h;
    memset(a, 0, 8); memset(b, 0, 8); memset(c, 0, 8); memset(d, 0, 8);
    return TRUE;
}
BOOL WINAPI N_SetConsoleCP(UINT p) { (void)p; return TRUE; }
BOOL WINAPI N_SetConsoleOutputCP(UINT p) { (void)p; return TRUE; }
typedef struct { DWORD (WINAPI *run)(void *); void *with; } Work;
static DWORD WINAPI DoWork(void *p) { const Work w = *(Work *)p; Drop(p); return w.run(w.with); }
BOOL WINAPI N_QueueUserWorkItem(DWORD (WINAPI *run)(void *), void *with, ULONG f)
{
    Work *w = (Work *)Take(sizeof *w);
    DWORD id;
    (void)f;
    w->run = run; w->with = with;
    HANDLE t = CreateThread(0, 0, DoWork, w, 0, &id);
    if (!t) { Drop(w); return FALSE; }
    CloseHandle(t);
    return TRUE;
}
// NTDLL's own pool of threads needs its kernel's timers and calls into threads.
U WINAPI N_RtlQueueWorkItem(DWORD (WINAPI *run)(void *), void *with, ULONG f) { return N_QueueUserWorkItem(run, with, f) ? 0 : 0xc0000017; }
// A wait or a timer of that pool: a thread that waits until it is told to end.
typedef struct { HANDLE stop, thread, object; void (WINAPI *run)(void *, BOOLEAN); void *with; DWORD first, period, flags, id; } Waiter;
static DWORD WINAPI Waiting(void *p)
{
    Waiter *w = p;
    HANDLE h[2] = {w->stop, w->object};
    for (DWORD time = w->first;;)
    {
        const DWORD r = WaitForMultipleObjects(w->object ? 2 : 1, h, FALSE, time);
        if (r != WAIT_OBJECT_0 + 1 && r != WAIT_TIMEOUT) break;
        w->run(w->with, r == WAIT_TIMEOUT);
        if (w->flags & 8) break;                             // once only
        time = w->object ? w->first : w->period ? w->period : INFINITE;
    }
    WaitForSingleObject(w->stop, INFINITE);
    CloseHandle(w->stop); CloseHandle(w->thread);
    Drop(w);
    return 0;
}
static Waiter *Begin(HANDLE object, void *run, void *with, DWORD first, DWORD period, DWORD flags)
{
    Waiter *w = (Waiter *)Take(sizeof *w);
    w->stop = CreateEventA(0, TRUE, FALSE, 0);
    w->object = object; w->run = run; w->with = with; w->first = first; w->period = period; w->flags = flags;
    w->thread = CreateThread(0, 0, Waiting, w, CREATE_SUSPENDED, &w->id);
    ResumeThread(w->thread);
    return w;
}
static U End(Waiter *w, HANDLE done)
{
    if (!w) return 0xc0000008;
    HANDLE t = 0;
    if (done == INVALID_HANDLE_VALUE && w->id != GetCurrentThreadId())
        DuplicateHandle(GetCurrentProcess(), w->thread, GetCurrentProcess(), &t, 0, FALSE, DUPLICATE_SAME_ACCESS);
    SetEvent(w->stop);
    if (t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
    else if (HERE(done) && done != INVALID_HANDLE_VALUE) SetEvent(done);
    return 0;
}
U WINAPI N_RtlRegisterWait(HANDLE *out, HANDLE object, void *run, void *with, ULONG time, ULONG f) { *out = (HANDLE)Begin(object, run, with, time, 0, f); return 0; }
U WINAPI N_RtlDeregisterWait(HANDLE w) { return End((Waiter *)w, 0); }
U WINAPI N_RtlDeregisterWaitEx(HANDLE w, HANDLE done) { return End((Waiter *)w, done); }
U WINAPI N_RtlCreateTimerQueue(HANDLE *q) { *q = (HANDLE)Take(4); return 0; }
U WINAPI N_RtlDeleteTimerQueueEx(HANDLE q, HANDLE done) { (void)done; Drop(q); return 0; }
U WINAPI N_RtlDeleteTimerQueue(HANDLE q) { Drop(q); return 0; }
U WINAPI N_RtlCreateTimer(HANDLE q, HANDLE *out, void *run, void *with, ULONG due, ULONG period, ULONG f)
{
    (void)q;
    *out = (HANDLE)Begin(0, run, with, due, period, f);
    return 0;
}
U WINAPI N_RtlUpdateTimer(HANDLE q, HANDLE t, ULONG due, ULONG period) { (void)q; ((Waiter *)t)->first = due; ((Waiter *)t)->period = period; return 0; }
U WINAPI N_RtlDeleteTimer(HANDLE q, HANDLE t, HANDLE done) { (void)q; return End((Waiter *)t, done); }

// Completion ports. The files here never end their work later, so a port only
// has what a program puts in it itself. Its handle is that of a semaphore.
typedef struct Packet { struct Packet *next; HANDLE port; DWORD bytes; U key; void *with; } Packet;
static Packet *packets;
HANDLE WINAPI N_CreateIoCompletionPort(HANDLE file, HANDLE port, U key, DWORD threads)
{
    (void)file; (void)key; (void)threads;
    return port ? port : CreateSemaphoreA(0, 0, 0x7fffffff, 0);
}
BOOL WINAPI N_PostQueuedCompletionStatus(HANDLE port, DWORD bytes, U key, void *with)
{
    Packet *p = (Packet *)Take(sizeof *p), **at = &packets;
    p->port = port; p->bytes = bytes; p->key = key; p->with = with;
    EnterCriticalSection(&guard);
    while (*at) at = &(*at)->next;
    *at = p;
    LeaveCriticalSection(&guard);
    return ReleaseSemaphore(port, 1, 0);
}
BOOL WINAPI N_GetQueuedCompletionStatus(HANDLE port, DWORD *bytes, U *key, void **with, DWORD time)
{
    *with = 0;
    if (WaitForSingleObject(port, time)) { SetLastError(WAIT_TIMEOUT); return FALSE; }
    EnterCriticalSection(&guard);
    Packet **at = &packets, *p;
    while (*at && (*at)->port != port) at = &(*at)->next;
    if ((p = *at)) *at = p->next;
    LeaveCriticalSection(&guard);
    if (!p) return FALSE;
    *bytes = p->bytes; *key = p->key; *with = p->with;
    Drop(p);
    return TRUE;
}
// Jobs: a handle to wait on, without limits on what is in it.
HANDLE WINAPI N_CreateJobObjectW(void *s, const W *name) { (void)s; (void)name; return CreateEventA(0, TRUE, FALSE, 0); }
BOOL WINAPI N_AssignProcessToJobObject(HANDLE j, HANDLE p) { (void)j; (void)p; return TRUE; }
BOOL WINAPI N_SetInformationJobObject(HANDLE j, int what, void *b, DWORD n) { (void)j; (void)what; (void)b; (void)n; return TRUE; }
// A function of a DLL that came late and is not there: the exception of the delay loader.
void WINAPI N_DelayLoadFailureHook(const char *dll, const char *name)
{
    OutputDebugStringA(dll); if (HERE(name)) OutputDebugStringA(name);
    RaiseException(0xc06d007f, 0, 0, 0);
}

// ------------------------------------------------------------------- files
BOOL WINAPI N_PrivCopyFileExW(const W *a, const W *b, void *p, void *with, BOOL *stop, DWORD f) { (void)p; (void)with; (void)stop; return N_CopyFileW((U)a, (U)b, f & 1); }
HANDLE WINAPI N_FindFirstFileExW(const W *s, int level, WIN32_FIND_DATAW *w, int op, void *filter, DWORD f) { (void)level; (void)op; (void)filter; (void)f; return N_FindFirstFileW(s, w); }
HANDLE WINAPI N_FindFirstVolumeW(W *b, DWORD n) { (void)b; (void)n; SetLastError(ERROR_NO_MORE_FILES); return INVALID_HANDLE_VALUE; }
HANDLE WINAPI N_FindFirstVolumeMountPointW(const W *v, W *b, DWORD n) { (void)v; (void)b; (void)n; SetLastError(ERROR_NO_MORE_FILES); return INVALID_HANDLE_VALUE; }

// ----------------------------------------------------------------- windows
BOOL WINAPI N_CloseDesktop(HANDLE h) { (void)h; return TRUE; }
HDESK WINAPI N_OpenInputDesktop(DWORD f, BOOL in, DWORD a) { (void)f; (void)in; (void)a; return GetThreadDesktop(GetCurrentThreadId()); }
BOOL WINAPI N_SwitchDesktop(HANDLE h) { (void)h; return TRUE; }
BOOL WINAPI N_CloseWindowStation(HANDLE h) { (void)h; return TRUE; }
BOOL WINAPI N_SetProcessWindowStation(HANDLE h) { (void)h; return TRUE; }
BOOL WINAPI N_EnumDesktopWindows(HANDLE h, WNDENUMPROC p, LPARAM l) { (void)h; return EnumWindows(p, l); }
BOOL WINAPI N_SetUserObjectSecurity(HANDLE h, U *w, void *d) { (void)h; (void)w; (void)d; return TRUE; }
BOOL WINAPI N_UserHandleGrantAccess(HANDLE h, HANDLE j, BOOL on) { (void)h; (void)j; (void)on; return TRUE; }
BOOL WINAPI N_SetProcessDefaultLayout(DWORD l) { (void)l; return TRUE; }
BOOL WINAPI N_GetProcessDefaultLayout(DWORD *l) { *l = 0; return TRUE; }
BOOL WINAPI N_AllowSetForegroundWindow(DWORD p) { (void)p; return TRUE; }
BOOL WINAPI N_LockSetForegroundWindow(UINT c) { (void)c; return TRUE; }
BOOL WINAPI N_User32InitializeImmEntryTable(U magic) { (void)magic; return TRUE; }
BOOL WINAPI N_GetMonitorInfoW(HMONITOR m, MONITORINFOEXW *w)
{
    MONITORINFOEXA a;
    a.cbSize = w->cbSize >= sizeof *w ? sizeof a : sizeof(MONITORINFO);
    if (!GetMonitorInfoA(m, (MONITORINFO *)&a)) return FALSE;
    memcpy(&w->rcMonitor, &a.rcMonitor, sizeof(MONITORINFO) - 4);
    if (w->cbSize >= sizeof *w) WideCopy((W *)w->szDevice, a.szDevice, 32);
    return TRUE;
}
BOOL WINAPI N_EnumDisplaySettingsExW(const W *s, DWORD i, DEVMODEW *w, DWORD f) { (void)f; return N_EnumDisplaySettingsW(s, i, w); }
HACCEL WINAPI N_CreateAcceleratorTableW(ACCEL *a, int n) { return CreateAcceleratorTableA(a, n); }
HANDLE WINAPI N_RegisterDeviceNotificationW(HANDLE h, void *what, DWORD f) { return RegisterDeviceNotificationA(h, what, f); }
UINT WINAPI N_MapVirtualKeyExW(UINT c, UINT k, HKL l) { return MapVirtualKeyExA(c, k, l); }
int WINAPI N_ToUnicode(UINT key, UINT scan, const BYTE *state, W *b, int n, UINT f)
{
    WORD t = 0;
    const int r = ToAscii(key, scan, (BYTE *)state, &t, f);
    if (r > 0) ToW(b, n, (char *)&t, r);
    else if (r < 0 && n) ToW(b, 1, (char *)&t, 1);
    return r;
}
int WINAPI N_ToUnicodeEx(UINT key, UINT scan, const BYTE *state, W *b, int n, UINT f, HKL l) { (void)l; return N_ToUnicode(key, scan, state, b, n, f); }
int WINAPI N_WCSToMBEx(W page, const W *s, int n, char **d, int room, BOOL take)
{
    if (n < 0) n = LenW(s) + 1;
    if (take) { room = n * 2 + 1; *d = Take(room); }
    return n ? WideCharToMultiByte(page, 0, (LPCWSTR)s, n, *d, room, 0, 0) : 0;
}

// ----------------------------------------------------------------- drawing
DWORD WINAPI N_GetLayout(HDC d) { (void)d; return 0; }
DWORD WINAPI N_SetLayout(HDC d, DWORD l) { (void)d; (void)l; return 0; }
BOOL WINAPI N_SetColorAdjustment(HDC d, const void *c) { (void)d; (void)c; return TRUE; }
DWORD WINAPI N_SetFontEnumeration(DWORD f) { (void)f; return 0; }
// The picture through a mask of one bit: the upper half of `rop` where it is
// set, the lower one (almost always "leave it") elsewhere.
BOOL WINAPI N_MaskBlt(HDC to, int x, int y, int w, int h, HDC from, int sx, int sy, HBITMAP mask, int mx, int my, DWORD rop)
{
    const DWORD front = rop & 0xffffff, back = (rop >> 8 & 0xff0000) | 0x29;
    if (!mask) return BitBlt(to, x, y, w, h, from, sx, sy, front);
    HDC a = CreateCompatibleDC(to), m = CreateCompatibleDC(to);
    HBITMAP one = CreateCompatibleBitmap(to, w, h);
    HGDIOBJ old = SelectObject(a, one), was = SelectObject(m, mask), brush = SelectObject(a, GetCurrentObject(to, OBJ_BRUSH));
    BitBlt(a, 0, 0, w, h, to, x, y, SRCCOPY);
    BitBlt(a, 0, 0, w, h, from, sx, sy, front);
    if (back != 0xaa0029) BitBlt(to, x, y, w, h, from, sx, sy, back);
    const COLORREF text = SetTextColor(to, 0xffffff), ground = SetBkColor(to, 0);
    BitBlt(to, x, y, w, h, a, 0, 0, SRCINVERT);
    BitBlt(to, x, y, w, h, m, mx, my, SRCAND);
    const BOOL r = BitBlt(to, x, y, w, h, a, 0, 0, SRCINVERT);
    SetTextColor(to, text); SetBkColor(to, ground);
    SelectObject(a, brush); SelectObject(a, old); SelectObject(m, was);
    DeleteObject(one); DeleteDC(a); DeleteDC(m);
    return r;
}
BOOL WINAPI N_PolyDraw(HDC d, const POINT *p, const BYTE *kind, int n)
{
    POINT start = {0, 0};
    GetCurrentPositionEx(d, &start);
    for (int i = 0; i < n; ++i)
    {
        int last = i;
        if ((kind[i] & 6) == 6) { MoveToEx(d, p[i].x, p[i].y, 0); start = p[i]; continue; }
        if ((kind[i] & 6) == 4) { if (i + 2 >= n || !PolyBezierTo(d, p + i, 3)) return FALSE; last = i += 2; }
        else LineTo(d, p[i].x, p[i].y);
        if (kind[last] & 1) LineTo(d, start.x, start.y);
    }
    return TRUE;
}
DWORD WINAPI N_GetCharacterPlacementW(HDC d, const W *s, int n, int max, GCP_RESULTSW *w, DWORD f)
{
    char *t = NarrowN(s, n);
    GCP_RESULTSA a;
    memcpy(&a, w, sizeof a);
    a.lpOutString = w->lpOutString ? Take(w->nGlyphs + 1) : 0;
    const DWORD r = GetCharacterPlacementA(d, t, n, max, &a, f);
    if (a.lpOutString) { ToW((W *)w->lpOutString, w->nGlyphs, a.lpOutString, a.nGlyphs); Drop(a.lpOutString); }
    w->nGlyphs = a.nGlyphs; w->nMaxFit = a.nMaxFit;
    Drop(t);
    return r;
}

// ---------------------------------------------------------------- security
// One user, the administrator, whom nothing is refused.
BOOL WINAPI N_AllocateAndInitializeSid(const BYTE *auth, BYTE n, U a, U b, U c, U d, U e, U f, U g, U h, void **sid)
{
    return Passed(N_RtlAllocateAndInitializeSid(auth, n, a, b, c, d, e, f, g, h, sid));
}
void *WINAPI N_FreeSid(void *s) { return N_RtlFreeSid(s); }
BOOL WINAPI N_CheckTokenMembership(HANDLE t, const BYTE *sid, BOOL *in)
{
    (void)t;
    const U first = sid[1] ? *(U *)(sid + 8) : 0, second = sid[1] > 1 ? *(U *)(sid + 12) : 0;
    *in = (sid[7] == 5 && ((first == 32 && (second == 544 || second == 545)) || first == 4 || first == 11)) || sid[7] == 1 || sid[7] == 2;
    return TRUE;
}
BOOL WINAPI N_RevertToSelf(void) { return TRUE; }
BOOL WINAPI N_SetThreadToken(HANDLE *h, HANDLE t) { (void)h; (void)t; return TRUE; }
BOOL WINAPI N_ImpersonateLoggedOnUser(HANDLE t) { (void)t; return TRUE; }
BOOL WINAPI N_ImpersonateSelf(int l) { (void)l; return TRUE; }
BOOL WINAPI N_ImpersonateNamedPipeClient(HANDLE t) { (void)t; return TRUE; }
BOOL WINAPI N_DuplicateToken(HANDLE t, int l, HANDLE *n) { (void)t; (void)l; return N_OpenProcessToken(0, 0, n); }
BOOL WINAPI N_DuplicateTokenEx(HANDLE t, DWORD a, void *s, int l, int k, HANDLE *n) { (void)t; (void)a; (void)s; (void)l; (void)k; return N_OpenProcessToken(0, 0, n); }
BOOL WINAPI N_PrivilegeCheck(HANDLE t, void *p, BOOL *r) { (void)t; (void)p; *r = TRUE; return TRUE; }
BOOL WINAPI N_SetTokenInformation(HANDLE t, int what, void *b, DWORD n) { (void)t; (void)what; (void)b; (void)n; return TRUE; }
BOOL WINAPI N_IsTokenRestricted(HANDLE t) { (void)t; return FALSE; }
BOOL WINAPI N_IsProcessRestricted(void) { return FALSE; }
static BOOL Granted(DWORD want, DWORD *got, BOOL *okay) { *got = want & 0x2000000 ? 0x1f01ff : want; *okay = TRUE; return TRUE; }
BOOL WINAPI N_AccessCheck(void *d, HANDLE t, DWORD want, void *map, void *p, DWORD *n, DWORD *got, BOOL *okay) { (void)d; (void)t; (void)map; (void)p; (void)n; return Granted(want, got, okay); }
BOOL WINAPI N_AccessCheckByType(void *d, void *self, HANDLE t, DWORD want, void *o, DWORD k, void *map, void *p, DWORD *n, DWORD *got, BOOL *okay)
{
    (void)d; (void)self; (void)t; (void)o; (void)k; (void)map; (void)p; (void)n;
    return Granted(want, got, okay);
}
BOOL WINAPI N_LookupPrivilegeValueA(const char *s, const char *n, LUID *l) { (void)s; (void)n; return N_LookupPrivilegeValueW(0, 0, l); }
BOOL WINAPI N_AllocateLocallyUniqueId(LUID *l) { static LONG next = 1000; l->LowPart = InterlockedIncrement(&next); l->HighPart = 0; return TRUE; }
// A drive here has no owners and no lists of rights, like one with FAT.
BOOL WINAPI N_SetFileSecurityW(const W *s, U w, void *d) { (void)s; (void)w; (void)d; return TRUE; }
BOOL WINAPI N_GetFileSecurityW(const W *s, U w, void *d, DWORD n, DWORD *need) { (void)s; (void)w; (void)d; (void)n; *need = 0; SetLastError(ERROR_NOT_SUPPORTED); return FALSE; }
DWORD WINAPI N_GetNamedSecurityInfoW(W *s, int k, U w, void **a, void **b, void **c, void **d, void **e) { (void)s; (void)k; (void)w; (void)a; (void)b; (void)c; (void)d; (void)e; return ERROR_NOT_SUPPORTED; }
DWORD WINAPI N_GetSecurityInfoExW(HANDLE h, int k, U w, const W *p, const W *q, void **a, void **b, W **c, W **d) { (void)h; (void)k; (void)w; (void)p; (void)q; (void)a; (void)b; (void)c; (void)d; return ERROR_NOT_SUPPORTED; }
DWORD WINAPI N_SetNamedSecurityInfoW(W *s, int k, U w, void *a, void *b, void *c, void *d) { (void)s; (void)k; (void)w; (void)a; (void)b; (void)c; (void)d; return 0; }
DWORD WINAPI N_SetSecurityInfo(HANDLE s, int k, U w, void *a, void *b, void *c, void *d) { (void)s; (void)k; (void)w; (void)a; (void)b; (void)c; (void)d; return 0; }
BOOL WINAPI N_ConvertSidToStringSidW(const BYTE *sid, W **out)
{
    char t[200];
    int n = wsprintfA(t, "S-%u-%u", sid[0], sid[5] << 16 | sid[6] << 8 | sid[7]);
    for (int i = 0; i < sid[1]; ++i) n += wsprintfA(t + n, "-%u", ((U *)(sid + 8))[i]);
    if (!(*out = LocalAlloc(LPTR, n * 2 + 2))) return FALSE;
    WideCopy(*out, t, n + 1);
    return TRUE;
}
BOOL WINAPI N_ConvertStringSidToSidW(const W *s, void **out)
{
    U part[17], n = 0;
    if (*s != 'S' && *s != 's') { SetLastError(1337); return FALSE; }
    for (++s; *s == '-' && n < 17; ++n)
        for (part[n] = 0, ++s; *s >= '0' && *s <= '9'; ++s) part[n] = part[n] * 10 + *s - '0';
    if (n < 3 || *s) { SetLastError(1337); return FALSE; }
    BYTE *sid = LocalAlloc(LPTR, 8 + (n - 2) * 4);
    sid[0] = part[0]; sid[1] = n - 2; sid[5] = part[1] >> 16; sid[6] = part[1] >> 8; sid[7] = part[1];
    memcpy(sid + 8, part + 2, (n - 2) * 4);
    *out = sid;
    return TRUE;
}
// A descriptor without a list lets everyone in.
BOOL WINAPI N_ConvertStringSecurityDescriptorToSecurityDescriptorW(const W *s, DWORD rev, void **out, ULONG *n)
{
    (void)s; (void)rev;
    W *d = LocalAlloc(LPTR, 20);
    if (!d) return FALSE;
    d[0] = 1; d[1] = 0x8004;
    *out = d;
    if (n) *n = 20;
    return TRUE;
}
BOOL WINAPI N_CreateProcessAsUserW(HANDLE t, const W *app, W *line, void *ps, void *ts, BOOL in, DWORD f, void *env, const W *dir, STARTUPINFOW *s, PROCESS_INFORMATION *i)
{
    (void)t;
    return N_CreateProcessW(app, line, ps, ts, in, f, env, dir, s, i);
}
LONG WINAPI N_RegOpenCurrentUser(DWORD a, HKEY *k) { return RegOpenKeyExA(HKEY_CURRENT_USER, 0, 0, a, k); }
LONG WINAPI N_RegOpenUserClassesRoot(HANDLE t, DWORD o, DWORD a, HKEY *k) { (void)t; (void)o; return RegOpenKeyExA(HKEY_CLASSES_ROOT, 0, 0, a, k); }
LONG WINAPI N_RegRestoreKeyA(HKEY k, const char *s, DWORD f) { (void)k; (void)s; (void)f; return ERROR_CALL_NOT_IMPLEMENTED; }
DWORD WINAPI N_InstallApplication(void *a) { (void)a; return ERROR_CALL_NOT_IMPLEMENTED; }
DWORD WINAPI N_CommandLineFromMsiDescriptor(W *d, W *line, DWORD *n) { (void)d; (void)line; (void)n; return ERROR_CALL_NOT_IMPLEMENTED; }
DWORD WINAPI N_GetMangledSiteSid(void *a, U n, void **b) { (void)a; (void)n; (void)b; return ERROR_CALL_NOT_IMPLEMENTED; }
U WINAPI N_WmiNotificationRegistrationW(void *g, BOOLEAN on, void *p, U a, U b) { (void)g; (void)on; (void)p; (void)a; (void)b; return ERROR_CALL_NOT_IMPLEMENTED; }
BOOL WINAPI N_SystemFunction035(const char *s) { (void)s; return TRUE; } // the signature of a cryptographic DLL is right
// The event log takes everything and keeps nothing.
HANDLE WINAPI N_RegisterEventSourceW(const W *a, const W *b) { (void)a; (void)b; return CreateEventA(0, TRUE, FALSE, 0); }
HANDLE WINAPI N_RegisterEventSourceA(const char *a, const char *b) { (void)a; (void)b; return CreateEventA(0, TRUE, FALSE, 0); }
BOOL WINAPI N_DeregisterEventSource(HANDLE h) { return CloseHandle(h); }
BOOL WINAPI N_ReportEventW(HANDLE h, W t, W c, DWORD id, void *sid, W n, DWORD size, const W **s, void *b) { (void)h; (void)t; (void)c; (void)id; (void)sid; (void)n; (void)size; (void)s; (void)b; return TRUE; }
BOOL WINAPI N_ReportEventA(HANDLE h, W t, W c, DWORD id, void *sid, W n, DWORD size, const char **s, void *b) { (void)h; (void)t; (void)c; (void)id; (void)sid; (void)n; (void)size; (void)s; (void)b; return TRUE; }

// ------------------------------------------------------------------- NTDLL
// Its lists of locks and of DLLs belong to the part that starts a process,
// which here is the core.
U WINAPI N_RtlInitializeCriticalSectionAndSpinCount(CRITICAL_SECTION *c, U n) { (void)n; InitializeCriticalSection(c); return 0; }
U WINAPI N_RtlSetCriticalSectionSpinCount(CRITICAL_SECTION *c, U n) { (void)c; (void)n; return 0; }
BOOL WINAPI N_RtlTryEnterCriticalSection(CRITICAL_SECTION *c) { return TryEnterCriticalSection(c); }
static char *CountedPath(const Counted *s) { return NarrowN(s->p, s->n / 2); }
U WINAPI N_LdrLoadDll(const W *path, U *flags, const Counted *name, HMODULE *h)
{
    (void)path; (void)flags;
    char *t = CountedPath(name);
    *h = LoadLibraryA(t);
    Drop(t);
    return *h ? 0 : 0xc0000135;
}
U WINAPI N_LdrGetDllHandle(const W *path, U *flags, const Counted *name, HMODULE *h)
{
    (void)path; (void)flags;
    char *t = CountedPath(name);
    *h = GetModuleHandleA(t);
    Drop(t);
    return *h ? 0 : 0xc0000135;
}
U WINAPI N_LdrUnloadDll(HMODULE h) { FreeLibrary(h); return 0; }
U WINAPI N_LdrGetProcedureAddress(HMODULE h, const Counted *name, U number, void **out)
{
    char t[260];
    if (name && name->n) lstrcpynA(t, name->p, name->n < 259 ? name->n + 1 : 260);
    *out = (void *)GetProcAddress(h, name && name->n ? t : (char *)number);
    return *out ? 0 : 0xc0000139;
}
U WINAPI N_RtlCreateUserThread(HANDLE p, void *s, BOOLEAN wait, U zero, U reserve, U commit, void *start, void *with, HANDLE *h, U *id)
{
    DWORD n;
    (void)p; (void)s; (void)zero; (void)reserve;
    HANDLE t = CreateThread(0, commit, start, with, wait ? CREATE_SUSPENDED : 0, &n);
    if (!t) return 0xc0000017;
    if (id) { id[0] = GetCurrentProcessId(); id[1] = n; }
    if (h) *h = t; else CloseHandle(t);
    return 0;
}
U WINAPI N_RtlSystemTimeToLocalTime(const FILETIME *u, FILETIME *l) { return FileTimeToLocalFileTime(u, l) ? 0 : 0xc000000d; }
U WINAPI N_RtlLocalTimeToSystemTime(const FILETIME *l, FILETIME *u) { return LocalFileTimeToFileTime(l, u) ? 0 : 0xc000000d; }

// Locks for many readers or one writer. NTDLL's own keep a list of them that
// hangs on the locks of its kernel.
typedef struct { CRITICAL_SECTION lock; HANDLE readers; U reading; HANDLE writers; U writing; LONG active; U owner; U flags; void *debug; } Resource;
void WINAPI N_RtlInitializeResource(Resource *r)
{
    memset(r, 0, sizeof *r);
    InitializeCriticalSection(&r->lock);
    r->readers = CreateSemaphoreA(0, 0, 0x7fffffff, 0);
    r->writers = CreateSemaphoreA(0, 0, 0x7fffffff, 0);
}
void WINAPI N_RtlDeleteResource(Resource *r)
{
    CloseHandle(r->readers); CloseHandle(r->writers);
    DeleteCriticalSection(&r->lock);
    memset(r, 0, sizeof *r);
}
// Below zero one thread writes, that often; above, so many read.
BOOLEAN WINAPI N_RtlAcquireResourceShared(Resource *r, BOOLEAN wait)
{
    EnterCriticalSection(&r->lock);
    if (r->active < 0 && r->owner == GetCurrentThreadId()) --r->active;
    else if (r->active >= 0) ++r->active;
    else
    {
        if (wait) ++r->reading;
        LeaveCriticalSection(&r->lock);
        if (wait) WaitForSingleObject(r->readers, INFINITE); // who lets go counts it in
        return wait;
    }
    LeaveCriticalSection(&r->lock);
    return TRUE;
}
BOOLEAN WINAPI N_RtlAcquireResourceExclusive(Resource *r, BOOLEAN wait)
{
    EnterCriticalSection(&r->lock);
    if (!r->active) { r->active = -1; r->owner = GetCurrentThreadId(); }
    else if (r->active < 0 && r->owner == GetCurrentThreadId()) --r->active;
    else
    {
        if (wait) ++r->writing;
        LeaveCriticalSection(&r->lock);
        if (!wait) return FALSE;
        WaitForSingleObject(r->writers, INFINITE);
        r->owner = GetCurrentThreadId();
        return TRUE;
    }
    LeaveCriticalSection(&r->lock);
    return TRUE;
}
static void LetIn(Resource *r)
{
    if (r->active) return;
    if (r->writing) { --r->writing; r->active = -1; r->owner = 0; ReleaseSemaphore(r->writers, 1, 0); }
    else if (r->reading) { r->active = r->reading; r->reading = 0; ReleaseSemaphore(r->readers, r->active, 0); }
}
void WINAPI N_RtlReleaseResource(Resource *r)
{
    EnterCriticalSection(&r->lock);
    if (r->active > 0) --r->active; else if (r->active < 0) ++r->active;
    if (!r->active) r->owner = 0;
    LetIn(r);
    LeaveCriticalSection(&r->lock);
}
void WINAPI N_RtlConvertSharedToExclusive(Resource *r)
{
    EnterCriticalSection(&r->lock);
    if (r->active == 1) { r->active = -1; r->owner = GetCurrentThreadId(); LeaveCriticalSection(&r->lock); return; }
    LeaveCriticalSection(&r->lock);
    N_RtlReleaseResource(r);
    N_RtlAcquireResourceExclusive(r, TRUE);
}
void WINAPI N_RtlConvertExclusiveToShared(Resource *r)
{
    EnterCriticalSection(&r->lock);
    r->active = 1; r->owner = 0;
    if (r->reading) { const U n = r->reading; r->reading = 0; r->active += n; ReleaseSemaphore(r->readers, n, 0); }
    LeaveCriticalSection(&r->lock);
}

// ------------------------------------------- waits and timers, file sizes
BOOL WINAPI N_RegisterWaitForSingleObject(HANDLE *out, HANDLE object, void *run, void *with, ULONG time, ULONG f) { return Passed(N_RtlRegisterWait(out, object, run, with, time, f)); }
HANDLE WINAPI N_RegisterWaitForSingleObjectEx(HANDLE object, void *run, void *with, ULONG time, ULONG f) { return (HANDLE)Begin(object, run, with, time, 0, f); }
BOOL WINAPI N_UnregisterWait(HANDLE w) { return Passed(End((Waiter *)w, 0)); }
BOOL WINAPI N_UnregisterWaitEx(HANDLE w, HANDLE done) { return Passed(End((Waiter *)w, done)); }
HANDLE WINAPI N_CreateTimerQueue(void) { return (HANDLE)Take(4); }
BOOL WINAPI N_CreateTimerQueueTimer(HANDLE *out, HANDLE q, void *run, void *with, DWORD due, DWORD period, ULONG f) { return Passed(N_RtlCreateTimer(q, out, run, with, due, period, f)); }
HANDLE WINAPI N_SetTimerQueueTimer(HANDLE q, void *run, void *with, DWORD due, DWORD period, BOOL io) { (void)q; (void)io; return (HANDLE)Begin(0, run, with, due, period, 0); }
BOOL WINAPI N_ChangeTimerQueueTimer(HANDLE q, HANDLE t, ULONG due, ULONG period) { return Passed(N_RtlUpdateTimer(q, t, due, period)); }
BOOL WINAPI N_DeleteTimerQueueTimer(HANDLE q, HANDLE t, HANDLE done) { return Passed(N_RtlDeleteTimer(q, t, done)); }
BOOL WINAPI N_DeleteTimerQueueEx(HANDLE q, HANDLE done) { return Passed(N_RtlDeleteTimerQueueEx(q, done)); }
BOOL WINAPI N_SwitchToThread(void) { Sleep(0); return TRUE; }
BOOL WINAPI N_GetProcessTimes(HANDLE h, FILETIME *a, FILETIME *b, FILETIME *c, FILETIME *d) { return N_GetThreadTimes(h, a, b, c, d); }
BOOL WINAPI N_IsProcessorFeaturePresent(DWORD f) { return f == 2 || f == 3 || f == 8; } // compare-exchange, MMX, time stamp
BOOL WINAPI N_VirtualLock(void *p, U n) { (void)p; (void)n; return TRUE; }
BOOL WINAPI N_GetFileSizeEx(HANDLE f, LARGE_INTEGER *n)
{
    DWORD high = 0;
    n->LowPart = GetFileSize(f, &high);
    n->HighPart = high;
    return n->LowPart != 0xffffffff || !GetLastError();
}
BOOL WINAPI N_SetFilePointerEx(HANDLE f, LARGE_INTEGER to, LARGE_INTEGER *now, DWORD how)
{
    SetLastError(0);
    LONG high = to.HighPart;
    const DWORD low = SetFilePointer(f, to.LowPart, &high, how);
    if (low == 0xffffffff && GetLastError()) return FALSE;
    if (now) { now->LowPart = low; now->HighPart = high; }
    return TRUE;
}
BOOL WINAPI N_GetVolumePathNameW(const W *s, W *b, DWORD n)
{
    W full[MAX_PATH], *leaf;
    if (!N_GetFullPathNameW(s, MAX_PATH, full, &leaf)) return FALSE;
    if (n < 4) { SetLastError(ERROR_FILENAME_EXCED_RANGE); return FALSE; }
    b[0] = full[0]; b[1] = ':'; b[2] = '\\'; b[3] = 0;
    return TRUE;
}
typedef struct { DWORD size, load; ULONGLONG n[7]; } MemoryEx;
BOOL WINAPI N_GlobalMemoryStatusEx(MemoryEx *w)
{
    MEMORYSTATUS m;
    m.dwLength = sizeof m;
    GlobalMemoryStatus(&m);
    w->load = m.dwMemoryLoad;
    w->n[0] = m.dwTotalPhys; w->n[1] = m.dwAvailPhys; w->n[2] = m.dwTotalPageFile; w->n[3] = m.dwAvailPageFile;
    w->n[4] = m.dwTotalVirtual; w->n[5] = m.dwAvailVirtual; w->n[6] = 0;
    return TRUE;
}
ULONGLONG WINAPI N_VerSetConditionMask(ULONGLONG mask, DWORD what, BYTE rule)
{
    for (int i = 0; i < 8; ++i) if (what >> i & 1) mask |= (ULONGLONG)(rule & 7) << (i * 3);
    return mask;
}
BOOL WINAPI N_GetLastInputInfo(U *w) { w[1] = GetTickCount(); return TRUE; }
UINT WINAPI N_RealGetWindowClassW(HWND h, W *b, UINT n) { return N_GetClassNameW((U)h, (U)b, n); }
HDESK WINAPI N_OpenDesktopA(const char *s, DWORD f, BOOL in, DWORD a) { (void)s; return N_OpenDesktopW(0, f, in, a); }
HDESK WINAPI N_CreateDesktopA(const char *s, const char *d, void *m, DWORD f, DWORD a, void *p) { (void)s; (void)d; return N_CreateDesktopW(0, 0, m, f, a, p); }
HWINSTA WINAPI N_OpenWindowStationA(const char *s, BOOL in, DWORD a) { (void)s; return N_OpenWindowStationW(0, in, a); }
HWINSTA WINAPI N_CreateWindowStationA(const char *s, DWORD f, DWORD a, void *p) { (void)s; return N_CreateWindowStationW(0, f, a, p); }

// ------------------------------------------------- pictures over a picture
// The three functions MSIMG32.DLL passes on. They work on copies with 32 bits.
typedef struct { HDC dc; HBITMAP map; HGDIOBJ old; U *bits; } Canvas;
static BOOL Open32(Canvas *c, HDC like, int w, int h)
{
    BITMAPINFO i;
    memset(&i, 0, sizeof i);
    i.bmiHeader.biSize = sizeof i.bmiHeader;
    i.bmiHeader.biWidth = w; i.bmiHeader.biHeight = -h; i.bmiHeader.biPlanes = 1; i.bmiHeader.biBitCount = 32;
    c->bits = 0;
    c->map = CreateDIBSection(like, &i, DIB_RGB_COLORS, (void **)&c->bits, 0, 0);
    if (!c->map) return FALSE;
    c->dc = CreateCompatibleDC(like);
    c->old = SelectObject(c->dc, c->map);
    return TRUE;
}
static void Close32(Canvas *c) { SelectObject(c->dc, c->old); DeleteDC(c->dc); DeleteObject(c->map); }
BOOL WINAPI N_GdiTransparentBlt(HDC to, int x, int y, int w, int h, HDC from, int sx, int sy, int sw, int sh, UINT key)
{
    Canvas a, b;
    if (w <= 0 || h <= 0) return TRUE;
    if (!Open32(&a, to, w, h)) return FALSE;
    if (!Open32(&b, to, w, h)) { Close32(&a); return FALSE; }
    BitBlt(a.dc, 0, 0, w, h, to, x, y, SRCCOPY);
    SetStretchBltMode(b.dc, COLORONCOLOR);
    StretchBlt(b.dc, 0, 0, w, h, from, sx, sy, sw, sh, SRCCOPY);
    // The key as the source shows it: its nearest colour, red and blue swapped.
    key = GetNearestColor(from, key & 0xffffff);
    key = (key & 0xff) << 16 | (key & 0xff00) | (key >> 16 & 0xff);
    for (int i = 0; i < w * h; ++i) if ((b.bits[i] & 0xffffff) != key) a.bits[i] = b.bits[i];
    const BOOL r = BitBlt(to, x, y, w, h, a.dc, 0, 0, SRCCOPY);
    Close32(&a); Close32(&b);
    return r;
}
BOOL WINAPI N_GdiAlphaBlend(HDC to, int x, int y, int w, int h, HDC from, int sx, int sy, int sw, int sh, DWORD blend)
{
    Canvas a, b;
    const U all = blend >> 16 & 0xff, own = blend >> 24 & 1;
    if (w <= 0 || h <= 0) return TRUE;
    if (!Open32(&a, to, w, h)) return FALSE;
    if (!Open32(&b, to, w, h)) { Close32(&a); return FALSE; }
    BitBlt(a.dc, 0, 0, w, h, to, x, y, SRCCOPY);
    SetStretchBltMode(b.dc, COLORONCOLOR);
    StretchBlt(b.dc, 0, 0, w, h, from, sx, sy, sw, sh, SRCCOPY);
    for (int i = 0; i < w * h; ++i)
    {
        const U s = b.bits[i], d = a.bits[i], cover = own ? (s >> 24) * all / 255 : all;
        U out = 0;
        for (int k = 0; k < 24; k += 8)
        {
            U v = ((s >> k & 0xff) * all + (d >> k & 0xff) * (255 - cover) + 127) / 255;
            out |= (v > 255 ? 255 : v) << k;
        }
        a.bits[i] = out;
    }
    const BOOL r = BitBlt(to, x, y, w, h, a.dc, 0, 0, SRCCOPY);
    Close32(&a); Close32(&b);
    return r;
}
typedef struct { LONG x, y; W red, green, blue, alpha; } Corner;
static int Mix(int a, int b, int at, int of) { return of ? a + (b - a) * at / of : a; }
BOOL WINAPI N_GdiGradientFill(HDC d, const Corner *v, ULONG n, const U *mesh, ULONG count, ULONG mode)
{
    for (ULONG m = 0; m < count; ++m)
    {
        if (mode == 2)
        {
            // A triangle, line by line.
            const Corner *c[3] = {v + mesh[m * 3], v + mesh[m * 3 + 1], v + mesh[m * 3 + 2]};
            if (mesh[m * 3] >= n || mesh[m * 3 + 1] >= n || mesh[m * 3 + 2] >= n) return FALSE;
            for (int i = 0; i < 2; ++i) for (int k = 0; k < 2 - i; ++k) if (c[k]->y > c[k + 1]->y) { const Corner *t = c[k]; c[k] = c[k + 1]; c[k + 1] = t; }
            for (int y = c[0]->y; y < c[2]->y; ++y)
            {
                const int low = y >= c[1]->y;
                const Corner *p = c[low], *q = c[low + 1];
                int side[2][4];
                for (int s = 0; s < 2; ++s)
                {
                    const Corner *a = s ? c[0] : p, *b = s ? c[2] : q;
                    const int at = y - a->y, of = b->y - a->y;
                    side[s][0] = Mix(a->x, b->x, at, of); side[s][1] = Mix(a->red >> 8, b->red >> 8, at, of);
                    side[s][2] = Mix(a->green >> 8, b->green >> 8, at, of); side[s][3] = Mix(a->blue >> 8, b->blue >> 8, at, of);
                }
                const int l = side[0][0] > side[1][0];
                for (int x = side[l][0]; x < side[!l][0]; ++x)
                {
                    const int at = x - side[l][0], of = side[!l][0] - side[l][0];
                    SetPixelV(d, x, y, RGB(Mix(side[l][1], side[!l][1], at, of), Mix(side[l][2], side[!l][2], at, of), Mix(side[l][3], side[!l][3], at, of)));
                }
            }
            continue;
        }
        if (mesh[m * 2] >= n || mesh[m * 2 + 1] >= n) return FALSE;
        const Corner *a = v + mesh[m * 2], *b = v + mesh[m * 2 + 1];
        if (mode ? a->y > b->y : a->x > b->x) { const Corner *t = a; a = b; b = t; }
        const int from = mode ? a->y : a->x, wide = (mode ? b->y : b->x) - from;
        const int left = a->x < b->x ? a->x : b->x, right = a->x + b->x - left, top = a->y < b->y ? a->y : b->y, bottom = a->y + b->y - top;
        const int steps = wide < 256 ? wide : 256;
        for (int i = 0; i < steps; ++i)
        {
            RECT r = {left, top, right, bottom};
            const int s = from + wide * i / steps, e = from + wide * (i + 1) / steps;
            if (mode) { r.top = s; r.bottom = e; } else { r.left = s; r.right = e; }
            HBRUSH h = CreateSolidBrush(RGB(Mix(a->red >> 8, b->red >> 8, i, steps), Mix(a->green >> 8, b->green >> 8, i, steps), Mix(a->blue >> 8, b->blue >> 8, i, steps)));
            FillRect(d, &r, h);
            DeleteObject(h);
        }
    }
    return TRUE;
}
DWORD WINAPI N_GetGlyphIndicesW(HDC d, const W *s, int n, W *out, DWORD f) { (void)d; (void)s; (void)n; (void)out; (void)f; return 0xffffffff; }

// -------------------------------------------------------- names and rights
BOOL WINAPI N_LookupAccountNameW(const W *sys, const W *name, void *sid, DWORD *n, W *dom, DWORD *dn, U *use)
{
    char t[64];
    DWORD k = sizeof t;
    (void)sys; (void)name;
    if (!GetComputerNameA(t, &k)) return FALSE;
    if (*n < sizeof Owner || *dn < k + 1) { *n = sizeof Owner; *dn = k + 1; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    memcpy(sid, &Owner, sizeof Owner);
    WideCopy(dom, t, *dn);
    *n = sizeof Owner; *dn = k;
    if (use) *use = 1;
    return TRUE;
}
BOOL WINAPI N_LookupAccountSidA(const char *sys, void *sid, char *b, DWORD *n, char *dom, DWORD *dn, U *use)
{
    W name[32], place[64];
    DWORD a = 32, c = 64;
    (void)sys;
    if (!N_LookupAccountSidW(0, sid, name, &a, place, &c, use)) return FALSE;
    if (*n <= a || *dn <= c) { *n = a + 1; *dn = c + 1; SetLastError(ERROR_INSUFFICIENT_BUFFER); return FALSE; }
    b[ToA(b, a, name, a)] = 0; dom[ToA(dom, c, place, c)] = 0;
    *n = a; *dn = c;
    return TRUE;
}
BOOL WINAPI N_LogonUserW(const W *a, const W *b, const W *c, DWORD d, DWORD e, HANDLE *t) { (void)a; (void)b; (void)c; (void)d; (void)e; return N_OpenProcessToken(0, 0, t); }
BOOL WINAPI N_LogonUserA(const char *a, const char *b, const char *c, DWORD d, DWORD e, HANDLE *t) { (void)a; (void)b; (void)c; (void)d; (void)e; return N_OpenProcessToken(0, 0, t); }
void WINAPI N_BuildTrusteeWithNameW(U *t, W *name) { memset(t, 0, 20); t[2] = 1; t[4] = (U)name; }
void WINAPI N_BuildTrusteeWithSidW(U *t, void *sid) { memset(t, 0, 20); t[4] = (U)sid; }
void WINAPI N_BuildExplicitAccessWithNameW(U *e, W *name, DWORD rights, U mode, DWORD inherit)
{
    e[0] = rights; e[1] = mode; e[2] = inherit;
    N_BuildTrusteeWithNameW(e + 3, name);
}
// No rights are checked here, so an empty list stands for any.
DWORD WINAPI N_SetEntriesInAclW(ULONG n, void *list, void *old, void **out)
{
    (void)n; (void)list; (void)old;
    W *a = LocalAlloc(LPTR, 8);
    if (!a) return ERROR_NOT_ENOUGH_MEMORY;
    a[0] = 2; a[1] = 8;
    *out = a;
    return 0;
}
BOOL WINAPI N_SetKernelObjectSecurity(HANDLE h, U w, void *d) { (void)h; (void)w; (void)d; return TRUE; }
BOOL WINAPI N_DestroyPrivateObjectSecurity(void **d) { if (*d) HeapFree(GetProcessHeap(), 0, *d); *d = 0; return TRUE; }
// Event tracing: nobody listens.
ULONG WINAPI N_RegisterTraceGuidsW(void *p, void *c, void *g, ULONG n, void *l, const W *i, const W *r, ULONGLONG *h) { (void)p; (void)c; (void)g; (void)n; (void)l; (void)i; (void)r; if (h) *h = 0; return 0; }
ULONG WINAPI N_StartTraceW(ULONGLONG *h, const W *n, void *p) { (void)h; (void)n; (void)p; return ERROR_CALL_NOT_IMPLEMENTED; }
ULONG WINAPI N_StartTraceA(ULONGLONG *h, const char *n, void *p) { (void)h; (void)n; (void)p; return ERROR_CALL_NOT_IMPLEMENTED; }
ULONG WINAPI N_ControlTraceW(ULONGLONG h, const W *n, void *p, ULONG c) { (void)h; (void)n; (void)p; (void)c; return ERROR_CALL_NOT_IMPLEMENTED; }
ULONG WINAPI N_ControlTraceA(ULONGLONG h, const char *n, void *p, ULONG c) { (void)h; (void)n; (void)p; (void)c; return ERROR_CALL_NOT_IMPLEMENTED; }
// A window is a Unicode one while its procedure is (SHLWAPI chooses the
// default procedure by it). The core keeps ANSI windows only.
BOOL WINAPI N_IsWindowUnicode(HWND h)
{
    DWORD process = 0;
    if (!GetWindowThreadProcessId(h, &process) || process != GetCurrentProcessId()) return FALSE;
    const Bridge *b = IsBridge(GetWindowLongA(h, GWL_WNDPROC));
    return b && b->mark == MARK_A;
}
// The core leaves the answer empty, as Windows 98 does; on NT it means "failed".
BOOL WINAPI N_InitializeCriticalSectionAndSpinCount(CRITICAL_SECTION *c, DWORD n) { (void)n; InitializeCriticalSection(c); return TRUE; }

// Slots for threads beyond the 80 of Windows 98: Windows 2000 has 1024 more.
enum { CORE_SLOTS = 80, MORE_SLOTS = 1024 };
typedef struct Slots { struct Slots *next; void *value[MORE_SLOTS]; } Slots;
static Slots *allSlots;
static U slotUsed[MORE_SLOTS / 32], slotKeeper = TLS_OUT_OF_INDEXES;
DWORD WINAPI N_TlsAlloc(void)
{
    DWORD i = TlsAlloc();
    if (i != TLS_OUT_OF_INDEXES || slotKeeper == TLS_OUT_OF_INDEXES) return i;
    EnterCriticalSection(&guard);
    for (U k = 0; k < MORE_SLOTS; ++k)
        if (!(slotUsed[k / 32] >> (k % 32) & 1)) { slotUsed[k / 32] |= 1u << (k % 32); i = CORE_SLOTS + k; break; }
    LeaveCriticalSection(&guard);
    if (i != TLS_OUT_OF_INDEXES) SetLastError(0);
    return i;
}
BOOL WINAPI N_TlsFree(DWORD i)
{
    if (i < CORE_SLOTS || i >= CORE_SLOTS + MORE_SLOTS) return TlsFree(i);
    i -= CORE_SLOTS;
    EnterCriticalSection(&guard);
    const BOOL had = slotUsed[i / 32] >> (i % 32) & 1;
    slotUsed[i / 32] &= ~(1u << (i % 32));
    for (Slots *s = allSlots; s; s = s->next) s->value[i] = 0;
    LeaveCriticalSection(&guard);
    if (!had) SetLastError(ERROR_INVALID_PARAMETER);
    return had;
}
void *WINAPI N_TlsGetValue(DWORD i)
{
    if (i < CORE_SLOTS || i >= CORE_SLOTS + MORE_SLOTS) return TlsGetValue(i);
    const Slots *s = TlsGetValue(slotKeeper); // clears the error as well
    return s ? s->value[i - CORE_SLOTS] : 0;
}
BOOL WINAPI N_TlsSetValue(DWORD i, void *v)
{
    if (i < CORE_SLOTS || i >= CORE_SLOTS + MORE_SLOTS) return TlsSetValue(i, v);
    const DWORD error = GetLastError();
    Slots *s = TlsGetValue(slotKeeper);
    if (!s)
    {
        if (!(s = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *s))) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return FALSE; }
        TlsSetValue(slotKeeper, s);
        EnterCriticalSection(&guard);
        s->next = allSlots; allSlots = s;
        LeaveCriticalSection(&guard);
    }
    s->value[i - CORE_SLOTS] = v;
    SetLastError(error);
    return TRUE;
}
static void SlotsOfThreadEnd(void)
{
    Slots *s = slotKeeper == TLS_OUT_OF_INDEXES ? 0 : TlsGetValue(slotKeeper);
    if (!s) return;
    TlsSetValue(slotKeeper, 0);
    EnterCriticalSection(&guard);
    for (Slots **p = &allSlots; *p; p = &(*p)->next) if (*p == s) { *p = s->next; break; }
    LeaveCriticalSection(&guard);
    HeapFree(GetProcessHeap(), 0, s);
}

// Reading and writing at a place an OVERLAPPED names. NT does that for every
// file, and is done at once when the file was opened without the flag;
// Windows 98 refuses it for files on a disk.
static BOOL AtPlace(HANDLE h, void *p, DWORD n, DWORD *done, OVERLAPPED *o, BOOL write)
{
    LONG high = (LONG)o->OffsetHigh;
    DWORD moved = 0;
    if (GetLastError() != ERROR_INVALID_PARAMETER || GetFileType(h) != FILE_TYPE_DISK) return FALSE;
    SetLastError(0);
    if (SetFilePointer(h, (LONG)o->Offset, &high, FILE_BEGIN) == INVALID_SET_FILE_POINTER && GetLastError()) return FALSE;
    if (!(write ? WriteFile(h, p, n, &moved, 0) : ReadFile(h, p, n, &moved, 0))) return FALSE;
    const BOOL end = !write && n && !moved;
    o->Internal = end ? 0xc0000011 : 0; // STATUS_END_OF_FILE
    o->InternalHigh = moved;
    if (done) *done = moved;
    if (o->hEvent) SetEvent((HANDLE)((U)o->hEvent & ~1u));
    if (end) SetLastError(ERROR_HANDLE_EOF);
    return !end;
}
BOOL WINAPI N_ReadFile(HANDLE h, void *p, DWORD n, DWORD *done, OVERLAPPED *o)
{
    return ReadFile(h, p, n, done, o) || (o && AtPlace(h, p, n, done, o, FALSE));
}
BOOL WINAPI N_WriteFile(HANDLE h, const void *p, DWORD n, DWORD *done, OVERLAPPED *o)
{
    return WriteFile(h, p, n, done, o) || (o && AtPlace(h, (void *)p, n, done, o, TRUE));
}

// Views of a section, as OLE32 makes them for its compound files.
U WINAPI N_NtMapViewOfSection(HANDLE section, HANDLE p, void **base, U zero, U commit, const ULARGE_INTEGER *from, U *size, U inherit, U type, U protect)
{
    (void)p; (void)zero; (void)commit; (void)inherit; (void)type;
    const DWORD access = protect & 0xcc ? protect & 0x88 ? FILE_MAP_COPY : FILE_MAP_WRITE : FILE_MAP_READ;
    void *view = MapViewOfFileEx(section, access, from ? from->u.HighPart : 0, from ? from->u.LowPart : 0, *size, *base);
    MEMORY_BASIC_INFORMATION m;
    if (!view) return Status(FALSE);
    *base = view;
    if (!*size && VirtualQuery(view, &m, sizeof m)) *size = m.RegionSize;
    *size = (*size + 4095) & ~4095u;
    return 0;
}
U WINAPI N_NtUnmapViewOfSection(HANDLE p, void *base) { (void)p; return Status(UnmapViewOfFile(base)); }
