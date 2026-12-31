// SPDX-License-Identifier: GPL-2.0-or-later
// LINKS.EXE: fills the Start menu the way the setup of Windows NT 4.0 does.
// tools/setup_winnt.py writes LINKS.TXT beside it, one shortcut a line, and has
// Explorer run it once, before the first desktop. LINKS.EXE "document" opens
// that document the way Explorer would.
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
void __stdcall Start(void)
{
    char path[300], *leaf = path;
    DWORD size, done = 0;
    char *given = GetCommandLineA();
    const char quote = *given == '"' ? *given++ : ' ';
    while (*given && *given != quote) ++given;
    while (*given == '"' || *given == ' ') ++given;
    if (*given)
    {
        char *end = given + lstrlenA(given);
        while (end > given && (end[-1] == '"' || end[-1] == ' ')) *--end = 0;
        const int result = (int)(INT_PTR)ShellExecuteA(0, 0, given, 0, 0, SW_SHOWNORMAL);
        if (result <= 32) MessageBoxA(0, "Windows NT has no program for this file.", given, MB_ICONEXCLAMATION);
        ExitProcess(result > 32 ? 0 : 4);
    }
    GetModuleFileNameA(0, path, sizeof path);
    for (char *p = path; *p; ++p) if (*p == '\\') leaf = p + 1;
    lstrcpyA(leaf, "LINKS.TXT");
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) ExitProcess(2);
    size = GetFileSize(f, 0);
    char *text = (char *)GlobalAlloc(GPTR, size + 2);
    ReadFile(f, text, size, &done, 0);
    CloseHandle(f);
    CoInitialize(0);
    int failed = 0;
    for (char *line = text; *line;)
    {
        // Shortcut, program, arguments, icon file, icon, folder; tabs between.
        char *field[6] = {line, "", "", "", "", ""};
        int n = 0;
        char *p = line;
        for (; *p && *p != '\n'; ++p) if (*p == '\t' && n < 5) { *p = 0; field[++n] = p + 1; }
        if (*p) *p++ = 0;
        if (*line && !Link(field)) { ++failed; OutputDebugStringA(line); }
        line = p;
    }
    CoUninitialize();
    DeleteFileA(path);
    ExitProcess(failed ? 1 : 0);
}
