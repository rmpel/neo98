// SPDX-License-Identifier: GPL-2.0-or-later
// LINKS.EXE: the last part of the setup of Windows 2000. The host starts it in
// place of Explorer while the lists of tools/setup_winnt.py lie beside it:
// DLLS.TXT has the files that register themselves (SYSSETUP.INF names them),
// LINKS.TXT the shortcuts of the Start menu, one a line. After both Windows
// starts again. LINKS.EXE "document" opens that document as Explorer would.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <initguid.h>
#include <shellapi.h>
#include <shlobj.h>
static const GUID shell_link = {0x21401, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}}, shell_link_a = {0x214ee, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
                  persist_file = {0x10b, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static void Folders(char *path)
{
    for (char *p = path + 3; *p; ++p)
        if (*p == '\\') { *p = 0; CreateDirectoryA(path, 0); *p = '\\'; }
}
static int Number(const char *s)
{
    int n = 0, minus = *s == '-';
    for (s += minus; *s >= '0' && *s <= '9'; ++s) n = n * 10 + *s - '0';
    return minus ? -n : n;
}
static BOOL Link(char **f)
{
    IShellLinkA *link;
    IPersistFile *file;
    WCHAR path[MAX_PATH];
    if (FAILED(CoCreateInstance(&shell_link, 0, CLSCTX_INPROC_SERVER, &shell_link_a, (void **)&link))) return FALSE;
    IShellLinkA_SetPath(link, f[1]);
    if (*f[2]) IShellLinkA_SetArguments(link, f[2]);
    if (*f[3]) IShellLinkA_SetIconLocation(link, f[3], Number(f[4]));
    if (*f[5]) IShellLinkA_SetWorkingDirectory(link, f[5]);
    BOOL done = FALSE;
    if (SUCCEEDED(IShellLinkA_QueryInterface(link, &persist_file, (void **)&file)))
    {
        Folders(f[0]);
        MultiByteToWideChar(CP_ACP, 0, f[0], -1, path, MAX_PATH);
        done = SUCCEEDED(IPersistFile_Save(file, path, TRUE));
        IPersistFile_Release(file);
    }
    IShellLinkA_Release(link);
    return done;
}
static char *List(const char *name, char *path)
{
    char *leaf = path;
    GetModuleFileNameA(0, path, 300);
    for (char *p = path; *p; ++p) if (*p == '\\') leaf = p + 1;
    lstrcpyA(leaf, name);
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    const DWORD size = GetFileSize(f, 0);
    DWORD done = 0;
    char *text = (char *)GlobalAlloc(GPTR, size + 2);
    ReadFile(f, text, size, &done, 0);
    CloseHandle(f);
    return text;
}
// The next line cut into its fields, tabs between; its end is the answer.
static char *Line(char *p, char **field, int count)
{
    int n = 0;
    for (int i = 0; i < count; ++i) field[i] = "";
    field[0] = p;
    for (; *p && *p != '\n'; ++p) if (*p == '\t' && n + 1 < count) { *p = 0; field[++n] = p + 1; }
    if (*p) *p++ = 0;
    return p;
}

// Another run of this program registers the DLLs. One that crashes or hangs in
// its own setup takes that run along, and the next run goes on behind it.
typedef struct { volatile LONG at, count; char name[300]; } Progress;
static Progress *progress;
static Progress *Share(void)
{
    HANDLE m = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Progress), "NEO2000 Setup");
    return m ? (Progress *)MapViewOfFile(m, FILE_MAP_WRITE, 0, 0, 0) : 0;
}
static void Note(const char *what, const char *file, DWORD code)
{
    char t[500];
    DWORD done;
    HANDLE f = CreateFileA("C:\\WINNT\\NEOSETUP.LOG", GENERIC_WRITE, FILE_SHARE_READ, 0, OPEN_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return;
    SetFilePointer(f, 0, 0, FILE_END);
    WriteFile(f, t, wsprintfA(t, "%s %s %08lx\r\n", file, what, code), &done, 0);
    CloseHandle(f);
}
static LONG WINAPI Crashed(EXCEPTION_POINTERS *e)
{
    Note("crashed", progress->name, e->ExceptionRecord->ExceptionCode);
    ExitProcess(3);
}
static void Register(int from)
{
    char path[300], *field[3];
    char *p = List("DLLS.TXT", path);
    if (!p || !(progress = Share())) ExitProcess(2);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetUnhandledExceptionFilter(Crashed);
    OleInitialize(0);
    for (int i = 0; *p; ++i)
    {
        p = Line(p, field, 3);
        if (i < from || !*field[0]) continue;
        lstrcpynA(progress->name, field[0], sizeof progress->name);
        InterlockedExchange((LONG *)&progress->at, i);
        const DWORD start = GetTickCount();
        HMODULE h = LoadLibraryExA(field[0], 0, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!h) { Note("not loaded", field[0], GetLastError()); continue; }
        HRESULT (WINAPI *add)(void) = (void *)GetProcAddress(h, "DllRegisterServer");
        HRESULT (WINAPI *install)(BOOL, const WCHAR *) = (void *)GetProcAddress(h, "DllInstall");
        HRESULT r = 0;
        if (*field[1] != 'I' && add && (r = add()) < 0) Note("not registered", field[0], r);
        if (*field[1] != 'R' && install)
        {
            WCHAR with[100];
            MultiByteToWideChar(CP_ACP, 0, field[2], -1, with, 100);
            if ((r = install(TRUE, with)) < 0) Note("not installed", field[0], r);
        }
        // Most stay loaded: others of the list use them again.
        if (GetTickCount() - start > 1000) Note("took milliseconds", field[0], GetTickCount() - start);
    }
    InterlockedExchange((LONG *)&progress->at, 100000);
    ExitProcess(0);
}

static LRESULT CALLBACK Window(HWND w, UINT m, WPARAM a, LPARAM b)
{
    if (m == WM_CLOSE) return 0;
    if (m != WM_PAINT) return DefWindowProcA(w, m, a, b);
    PAINTSTRUCT s;
    HDC d = BeginPaint(w, &s);
    RECT r, bar;
    GetClientRect(w, &r);
    HGDIOBJ old = SelectObject(d, GetStockObject(DEFAULT_GUI_FONT));
    SetBkColor(d, GetSysColor(COLOR_BTNFACE));
    SetTextColor(d, GetSysColor(COLOR_BTNTEXT));
    TextOutA(d, 16, 16, "Windows 2000 is registering its components. This is done once.", 62);
    SetRect(&bar, 16, 44, r.right - 16, 62);
    DrawEdge(d, &bar, BDR_SUNKENOUTER, BF_RECT | BF_ADJUST);
    const int wide = bar.right - bar.left, full = progress->count ? progress->at : 0;
    RECT part = bar;
    part.right = part.left + (full >= progress->count ? wide : wide * full / progress->count);
    FillRect(d, &part, (HBRUSH)(COLOR_HIGHLIGHT + 1));
    bar.left = part.right;
    FillRect(d, &bar, (HBRUSH)(COLOR_BTNFACE + 1));
    SetRect(&bar, 16, 70, r.right - 16, 88);
    const char *leaf = progress->name;
    for (const char *p = leaf; *p; ++p) if (*p == '\\') leaf = p + 1;
    FillRect(d, &bar, (HBRUSH)(COLOR_BTNFACE + 1));
    TextOutA(d, 16, 70, leaf, lstrlenA(leaf));
    SelectObject(d, old);
    EndPaint(w, &s);
    return 0;
}
static void Setup(void)
{
    char path[300], line[400], *field[6];
    int count = 0;
    progress = Share();
    char *p = List("DLLS.TXT", path);
    if (p && progress)
    {
        for (char *s = p; *s; ++s) count += *s == '\n';
        progress->count = count;
        WNDCLASSA c = {0, Window, 0, 0, GetModuleHandleA(0), 0, LoadCursorA(0, (char *)IDC_ARROW), (HBRUSH)(COLOR_BTNFACE + 1), 0, "NEO2000 Setup"};
        RegisterClassA(&c);
        const int x = (GetSystemMetrics(SM_CXSCREEN) - 400) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - 130) / 2;
        HWND w = CreateWindowExA(WS_EX_DLGMODALFRAME, "NEO2000 Setup", "Windows 2000 Setup", WS_CAPTION | WS_VISIBLE, x, y, 400, 130, 0, 0, c.hInstance, 0);
        GetModuleFileNameA(0, path, sizeof path);
        for (int from = 0; from < count;)
        {
            STARTUPINFOA s = {sizeof s};
            PROCESS_INFORMATION i;
            wsprintfA(line, "\"%s\" /dlls %d", path, from);
            progress->at = from;
            if (!CreateProcessA(0, line, 0, 0, FALSE, 0, 0, 0, &s, &i)) break;
            LONG seen = -1;
            for (DWORD since = GetTickCount();;)
            {
                MSG m;
                const DWORD r = MsgWaitForMultipleObjects(1, &i.hProcess, FALSE, 200, QS_ALLINPUT);
                while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
                if (progress->at != seen) { seen = progress->at; since = GetTickCount(); InvalidateRect(w, 0, FALSE); }
                if (r == WAIT_OBJECT_0) break;
                if (GetTickCount() - since > 20000) { Note("hung", progress->name, 0); TerminateProcess(i.hProcess, 1); break; }
            }
            CloseHandle(i.hProcess); CloseHandle(i.hThread);
            from = progress->at + 1;
        }
        List("DLLS.TXT", path);
        DeleteFileA(path);
    }
    if ((p = List("LINKS.TXT", path)))
    {
        CoInitialize(0);
        while (*p) { p = Line(p, field, 6); if (*field[0] && !Link(field)) Note("no shortcut", field[0], 0); }
        CoUninitialize();
        DeleteFileA(path);
    }
    ExitWindowsEx(EWX_REBOOT, 0);
    ExitProcess(0);
}
void __stdcall Start(void)
{
    char *given = GetCommandLineA();
    const char quote = *given == '"' ? *given++ : ' ';
    while (*given && *given != quote) ++given;
    while (*given == '"' || *given == ' ') ++given;
    if (given[0] == '/' && given[1] == 'd') Register(Number(given + 6));
    if (!*given) Setup();
    char *end = given + lstrlenA(given);
    while (end > given && (end[-1] == '"' || end[-1] == ' ')) *--end = 0;
    const int result = (int)(INT_PTR)ShellExecuteA(0, 0, given, 0, 0, SW_SHOWNORMAL);
    if (result <= 32) MessageBoxA(0, "Windows 2000 has no program for this file.", given, MB_ICONEXCLAMATION);
    ExitProcess(result > 32 ? 0 : 4);
}
