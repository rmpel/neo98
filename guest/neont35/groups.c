// SPDX-License-Identifier: GPL-2.0-or-later
// GROUPS.EXE: fills Program Manager the way the setup of Windows NT does, with
// DDE commands. It sends the lines of GROUPS.TXT beside it, one command each;
// tools/nt_groups.py writes that file from the lists in PARTIAL.INF.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dde.h>
static HWND server;
static int answered;
static LRESULT CALLBACK Client(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_DDE_ACK)
    {
        if (!server)
        {
            server = (HWND)w;
            GlobalDeleteAtom(LOWORD(l)); GlobalDeleteAtom(HIWORD(l));
        }
        else
        {
            UINT_PTR status = 0, memory = 0;
            UnpackDDElParam(m, l, &status, &memory);
            FreeDDElParam(m, l);
            if (memory) GlobalFree((HGLOBAL)memory);
            answered = status & 0x8000 ? 1 : 2;
        }
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
static void Pump(int *until, DWORD limit)
{
    const DWORD start = GetTickCount();
    MSG m;
    while (!*until && GetTickCount() - start < limit)
        if (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); else Sleep(5);
}
void __stdcall Start(void)
{
    char path[300], *leaf = path;
    DWORD size, done = 0;
    // GROUPS.EXE "document": opens it as File Manager would.
    char *given = GetCommandLineA();
    const char quote = *given == '"' ? *given++ : ' ';
    while (*given && *given != quote) ++given;
    while (*given == '"' || *given == ' ') ++given;
    if (*given)
    {
        typedef HINSTANCE(WINAPI * Open)(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, int);
        const Open open = (Open)GetProcAddress(LoadLibraryA("SHELL32.DLL"), "ShellExecuteA");
        char *end = given + lstrlenA(given);
        while (end > given && (end[-1] == '"' || end[-1] == ' ')) *--end = 0;
        const int result = open ? (int)(INT_PTR)open(0, 0, given, 0, 0, SW_SHOWNORMAL) : 0;
        if (result <= 32) MessageBoxA(0, "Windows NT has no program for this file.", given, MB_ICONEXCLAMATION);
        ExitProcess(result > 32 ? 0 : 4);
    }
    WNDCLASSA c = {0};
    c.lpfnWndProc = Client; c.hInstance = GetModuleHandleA(0); c.lpszClassName = "NeoNT35Groups";
    RegisterClassA(&c);
    HWND h = CreateWindowExA(0, c.lpszClassName, "", 0, 0, 0, 0, 0, 0, 0, c.hInstance, 0);
    GetModuleFileNameA(0, path, sizeof path);
    for (char *p = path; *p; ++p) if (*p == '\\') leaf = p + 1;
    lstrcpyA(leaf, "GROUPS.TXT");
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE || !h) ExitProcess(2);
    size = GetFileSize(f, 0);
    char *text = (char *)GlobalAlloc(GPTR, size + 2);
    ReadFile(f, text, size, &done, 0);
    CloseHandle(f);
    HWND progman = 0;
    for (int i = 0; i < 300 && !(progman = FindWindowA("Progman", 0)); ++i) Sleep(100);
    const ATOM app = GlobalAddAtomA("PROGMAN"), topic = GlobalAddAtomA("PROGMAN");
    SendMessageA(progman, WM_DDE_INITIATE, (WPARAM)h, MAKELONG(app, topic));
    if (!server) ExitProcess(3);
    int refused = 0;
    for (char *line = text; *line;)
    {
        char *end = line;
        while (*end && *end != '\r' && *end != '\n') ++end;
        const char stop = *end;
        *end = 0;
        if (*line)
        {
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, lstrlenA(line) + 1);
            lstrcpyA(GlobalLock(memory), line);
            GlobalUnlock(memory);
            answered = 0;
            PostMessageA(server, WM_DDE_EXECUTE, (WPARAM)h, PackDDElParam(WM_DDE_EXECUTE, 0, (UINT_PTR)memory));
            Pump(&answered, 10000);
            if (answered != 1) { ++refused; OutputDebugStringA(line); }
        }
        line = end + (stop != 0);
    }
    PostMessageA(server, WM_DDE_TERMINATE, (WPARAM)h, 0);
    int never = 0;
    Pump(&never, 200);
    // Done once: without the list the next start leaves Program Manager alone.
    DeleteFileA(path);
    ExitProcess(refused ? 1 : 0);
}
