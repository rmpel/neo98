// SPDX-License-Identifier: GPL-2.0-or-later
// Shared folders of the network in the file calls of Windows
// (tools/test_network_shares_host.py). The computer BETA has the shares
// "games" and "locked"; the second wants the user "bob" with "secret".
// The answers of each step go to C:\SHARES.TXT, one line "ok ..." or "FAIL ...".
#include <windows.h>
#include <winnetwk.h>

// The compiler clears with it; there is no C library here.
void *memset(void *p, int value, size_t n)
{
    volatile char *to = p;
    while (n--) *to++ = (char)value;
    return p;
}
static char text[16384];
static int used, failures;

static void check(int right, const char *what, const char *seen, unsigned value)
{
    if (!right) ++failures;
    if (used > (int)sizeof text - 700) return;
    used += wsprintfA(text + used, "%s%s: %.260s %u error %u\r\n", right ? "ok   " : "FAIL ", what, seen ? seen : "", value,
                      (unsigned)GetLastError());
}
static int same(const char *a, const char *b) { return !lstrcmpiA(a, b); }
static int put(const char *path, const char *data)
{
    DWORD done = 0;
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    WriteFile(f, data, lstrlenA(data), &done, 0);
    CloseHandle(f);
    return done == (DWORD)lstrlenA(data);
}
static const char *get(const char *path)
{
    static char data[256];
    DWORD done = 0;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    data[0] = 0;
    if (f == INVALID_HANDLE_VALUE) return "(no file)";
    ReadFile(f, data, sizeof data - 1, &done, 0);
    CloseHandle(f);
    data[done] = 0;
    return data;
}
static const char *current(void)
{
    static char data[300];
    data[0] = 0;
    GetCurrentDirectoryA(sizeof data, data);
    return data;
}
// The names of a folder, one after the other.
static const char *list(const char *pattern)
{
    static char names[600];
    WIN32_FIND_DATAA d;
    int n = 0;
    HANDLE f = FindFirstFileA(pattern, &d);
    names[0] = 0;
    if (f == INVALID_HANDLE_VALUE) return "(nothing)";
    do
        if (d.cFileName[0] != '.' && n < 400) n += wsprintfA(names + n, "%s|", d.cFileName);
    while (FindNextFileA(f, &d));
    FindClose(f);
    return names;
}
static int within(const char *whole, const char *part)
{
    int i, n = lstrlenA(part);
    for (; *whole; ++whole)
    {
        for (i = 0; i < n && whole[i] == part[i]; ++i)
            ;
        if (i == n) return 1;
    }
    return 0;
}
static DWORD run(char *command, const char *folder)
{
    STARTUPINFOA s;
    PROCESS_INFORMATION p;
    DWORD code = 0xffff;
    ZeroMemory(&s, sizeof s);
    s.cb = sizeof s;
    if (!CreateProcessA(0, command, 0, 0, 0, 0, 0, folder, &s, &p)) return 0xfffe;
    if (WaitForSingleObject(p.hProcess, 60000)) code = 0xfffd;
    else GetExitCodeProcess(p.hProcess, &code);
    CloseHandle(p.hThread);
    CloseHandle(p.hProcess);
    return code;
}
static void child(void)
{
    // Started from the share: 40 when it knows itself and its folder by the
    // name of the share.
    char self[300];
    GetModuleFileNameA(0, self, sizeof self);
    ExitProcess(same(self, "\\\\BETA\\GAMES\\Long Folder Name\\SHARES.EXE") && same(current(), "\\\\BETA\\GAMES\\Long Folder Name") &&
                        !lstrcmpA(get("near.txt"), "near")
                    ? 40
                    : 41);
}
static void names(void)
{
    char full[300], *part = 0;
    DWORD n;
    SetLastError(0);
    n = GetFullPathNameA("\\\\beta\\Games\\a\\..\\..\\..\\b.txt", sizeof full, full, &part);
    check(n == 18 && same(full, "\\\\beta\\Games\\b.txt") && part && same(part, "b.txt"), "GetFullPathName stops at the share", full, n);
    n = GetFileAttributesA("\\\\beta\\games");
    check(n != ~0u && n & FILE_ATTRIBUTE_DIRECTORY, "a share is a folder", 0, n);
    n = GetFileAttributesA("\\\\beta\\games\\README.TXT");
    check(n != ~0u && !(n & FILE_ATTRIBUTE_DIRECTORY), "a file of it is there", 0, n);
    SetLastError(0);
    check(GetFileAttributesA("\\\\beta\\games\\none.txt") == ~0u && GetLastError() == ERROR_FILE_NOT_FOUND, "one that is not", 0, 0);
    SetLastError(0);
    check(GetFileAttributesA("\\\\beta\\nothere\\a.txt") == ~0u && GetLastError() == ERROR_BAD_NET_NAME, "a share that is not", 0, 0);
    SetLastError(0);
    check(GetFileAttributesA("\\\\nobody\\games\\a.txt") == ~0u && GetLastError() == ERROR_BAD_NETPATH, "a computer that is not", 0, 0);
    SetLastError(0);
    check(CreateFileA("\\\\beta\\locked\\a.txt", GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0) == INVALID_HANDLE_VALUE &&
              GetLastError() == ERROR_ACCESS_DENIED, "a share that wants a password", 0, 0);
    check(!lstrcmpA(get("\\\\beta\\games\\readme.txt"), "hello"), "what a file says", get("\\\\beta\\games\\readme.txt"), 0);
    check(!lstrcmpA(get("//beta/games/readme.txt"), "hello"), "with the other slashes", 0, 0);
    check(within(list("\\\\beta\\games\\*.*"), "Long Folder Name|") && within(list("\\\\beta\\games\\*.*"), "readme.txt|"), "the list of a share",
          list("\\\\beta\\games\\*.*"), 0);
    check(same(list("\\\\beta\\games\\READ*"), "readme.txt|"), "with a pattern", list("\\\\beta\\games\\READ*"), 0);
    n = GetShortPathNameA("\\\\beta\\games\\Long Folder Name\\near.txt", full, sizeof full);
    check(n && within(full, "~") && !lstrcmpA(get(full), "near"), "the short name of a path", full, n);
}
static void folder(void)
{
    char path[300];
    check(SetCurrentDirectoryA("\\\\beta\\games") && same(current(), "\\\\beta\\games"), "the current folder", current(), 0);
    check(!lstrcmpA(get("readme.txt"), "hello"), "a file by its name alone", 0, 0);
    check(SetCurrentDirectoryA("Long Folder Name") && same(current(), "\\\\beta\\games\\Long Folder Name"), "a folder below", current(), 0);
    check(!lstrcmpA(get("near.txt"), "near") && !lstrcmpA(get("\\readme.txt"), "hello") && !lstrcmpA(get("..\\readme.txt"), "hello"),
          "names from there, from the share and from above", 0, 0);
    check(SetCurrentDirectoryA("..\\..\\..") && same(current(), "\\\\beta\\games"), "no way out of the share", current(), 0);
    check(GetTempFileNameA(".", "neo", 0, path) && DeleteFileA(path), "a temporary file", path, 0);
    check(SetCurrentDirectoryA("C:\\") && same(current(), "C:\\"), "back on drive C:", current(), 0);
}
static void drives(DWORD before)
{
    char label[64] = "", kind[64] = "";
    DWORD serial = 0, longest = 0, flags = 0;
    ULARGE_INTEGER mine, whole, left;
    check(GetDriveTypeA("\\\\beta\\games\\") == DRIVE_REMOTE, "the type of a share", 0, GetDriveTypeA("\\\\beta\\games\\"));
    check(GetLogicalDrives() == before, "no drive more than before", 0, GetLogicalDrives());
    check(GetDriveTypeA("Y:\\") == DRIVE_NO_ROOT_DIR, "none under a letter from the end", 0, GetDriveTypeA("Y:\\"));
    check(GetVolumeInformationA("\\\\beta\\games\\", label, sizeof label, &serial, &longest, &flags, kind, sizeof kind) && longest == 255,
          "GetVolumeInformation", label, longest);
    whole.QuadPart = 0;
    check(GetDiskFreeSpaceExA("\\\\beta\\games\\", &mine, &whole, &left) && whole.QuadPart, "GetDiskFreeSpaceEx", 0, whole.HighPart);
}
static void changes(void)
{
    WIN32_FIND_DATAA d;
    HANDLE f, map, watch;
    char ini[40] = "";
    const char *view;
    check(put("\\\\beta\\games\\New file.txt", "written") && !lstrcmpA(get("\\\\beta\\games\\new FILE.txt"), "written"), "a new file", 0, 0);
    check(MoveFileA("\\\\beta\\games\\New file.txt", "\\\\beta\\games\\Long Folder Name\\Moved.txt") &&
              !lstrcmpA(get("\\\\beta\\games\\Long Folder Name\\Moved.txt"), "written"), "moved in the share", 0, 0);
    check(CopyFileA("\\\\beta\\games\\Long Folder Name\\Moved.txt", "C:\\MOVED.TXT", 0) && !lstrcmpA(get("C:\\MOVED.TXT"), "written"),
          "copied to drive C:", 0, 0);
    check(CopyFileA("C:\\MOVED.TXT", "\\\\beta\\games\\Back.txt", 1) && !lstrcmpA(get("\\\\beta\\games\\Back.txt"), "written"), "and back", 0, 0);
    check(MoveFileA("C:\\MOVED.TXT", "\\\\beta\\games\\Third.txt") && GetFileAttributesA("C:\\MOVED.TXT") == ~0u &&
              !lstrcmpA(get("\\\\beta\\games\\Third.txt"), "written"), "moved from drive C:", 0, 0);
    // A read-only file goes too, and one of the name in the way stays.
    check(put("C:\\MOVED.TXT", "again") && SetFileAttributesA("C:\\MOVED.TXT", FILE_ATTRIBUTE_READONLY) &&
              !MoveFileA("C:\\MOVED.TXT", "\\\\beta\\games\\Third.txt") && !lstrcmpA(get("\\\\beta\\games\\Third.txt"), "written") &&
              MoveFileA("C:\\MOVED.TXT", "\\\\beta\\games\\Fourth.txt") && GetFileAttributesA("C:\\MOVED.TXT") == ~0u &&
              GetFileAttributesA("\\\\beta\\games\\Fourth.txt") & FILE_ATTRIBUTE_READONLY, "and a read-only one", 0, 0);
    check(CreateDirectoryA("\\\\beta\\games\\sub", 0) && put("\\\\beta\\games\\sub\\x", "x"), "a new folder", 0, 0);
    SetLastError(0);
    check(!RemoveDirectoryA("\\\\beta\\games\\sub") && GetLastError() == ERROR_DIR_NOT_EMPTY, "that is not empty", 0, 0);
    check(DeleteFileA("\\\\beta\\games\\sub\\x") && RemoveDirectoryA("\\\\beta\\games\\sub"), "removed", 0, 0);
    check(DeleteFileA("\\\\beta\\games\\Third.txt") && FindFirstFileA("\\\\beta\\games\\Third.txt", &d) == INVALID_HANDLE_VALUE, "deleted", 0, 0);
    check(WritePrivateProfileStringA("part", "key", "value", "\\\\beta\\games\\my.ini") &&
              GetPrivateProfileStringA("part", "key", "", ini, sizeof ini, "\\\\beta\\games\\my.ini") == 5 && same(ini, "value"), "an INI file", ini, 0);
    f = CreateFileA("\\\\beta\\games\\readme.txt", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    SetLastError(0);
    check(!DeleteFileA("\\\\beta\\games\\readme.txt") && GetLastError(), "an open file stays", 0, 0);
    map = CreateFileMappingA(f, 0, PAGE_READONLY, 0, 0, 0);
    view = map ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0) : 0;
    check(view && view[0] == 'h' && view[4] == 'o', "a mapped file", 0, 0);
    if (view) UnmapViewOfFile(view);
    CloseHandle(map);
    CloseHandle(f);
    watch = FindFirstChangeNotificationA("\\\\beta\\games", 0, FILE_NOTIFY_CHANGE_FILE_NAME);
    check(watch != INVALID_HANDLE_VALUE && WaitForSingleObject(watch, 0) == WAIT_TIMEOUT && put("\\\\beta\\games\\watched.txt", "w") &&
              WaitForSingleObject(watch, 2000) == WAIT_OBJECT_0, "a folder that is watched", 0, 0);
    if (watch != INVALID_HANDLE_VALUE) FindCloseChangeNotification(watch);
}
static void programs(void)
{
    char command[300];
    DWORD code;
    lstrcpyA(command, "\"\\\\beta\\games\\Long Folder Name\\SHARES.EXE\" child");
    code = run(command, "\\\\beta\\games\\Long Folder Name");
    check(code == 40, "a program of the share", 0, code);
    // DOS makes MADE.TXT in its folder and ends with the carry flag.
    lstrcpyA(command, "\"\\\\beta\\games\\Long Folder Name\\MAKE.COM\"");
    code = run(command, "\\\\beta\\games\\Long Folder Name");
    check(code == 0 && GetFileAttributesA("\\\\beta\\games\\Long Folder Name\\MADE.TXT") != ~0u, "a DOS program of the share", 0, code);
}
static void letters(DWORD before)
{
    NETRESOURCEA r;
    char name[300] = "";
    DWORD size = sizeof name, error;
    HANDLE f;
    ZeroMemory(&r, sizeof r);
    r.dwType = RESOURCETYPE_DISK;
    r.lpLocalName = "T:";
    r.lpRemoteName = "\\\\beta\\games";
    error = WNetAddConnection2A(&r, 0, 0, 0);
    check(!error && GetDriveTypeA("T:\\") == DRIVE_REMOTE && GetLogicalDrives() == (before | 1u << 19), "a drive letter for the share", 0, error);
    check(!lstrcmpA(get("T:\\readme.txt"), "hello") && !lstrcmpA(get("\\\\beta\\games\\readme.txt"), "hello"), "both names", 0, 0);
    error = WNetGetConnectionA("T:", name, &size);
    check(!error && same(name, "\\\\beta\\games"), "WNetGetConnection", name, error);
    error = WNetAddConnection2A(&r, 0, 0, 0);
    check(error == ERROR_ALREADY_ASSIGNED, "a letter that is taken", 0, error);
    f = CreateFileA("T:\\readme.txt", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    error = WNetCancelConnection2A("T:", 0, 0);
    check(f != INVALID_HANDLE_VALUE && error == ERROR_OPEN_FILES, "not disconnected while a file is open", 0, error);
    CloseHandle(f);
    error = WNetCancelConnection2A("T:", 0, 0);
    check(!error && GetLogicalDrives() == before && GetDriveTypeA("T:\\") == DRIVE_NO_ROOT_DIR, "disconnected", 0, error);
    check(!lstrcmpA(get("\\\\beta\\games\\readme.txt"), "hello"), "the name goes on without it", 0, 0);
    r.lpRemoteName = "\\\\beta\\locked";
    error = WNetAddConnection2A(&r, "wrong", "bob", 0);
    check(error == ERROR_INVALID_PASSWORD || error == ERROR_LOGON_FAILURE || error == ERROR_ACCESS_DENIED, "a wrong password", 0, error);
    error = WNetAddConnection2A(&r, "secret", "bob", 0);
    check(!error && !lstrcmpA(get("T:\\a.txt"), "in"), "the right one", get("T:\\a.txt"), error);
    check(!lstrcmpA(get("\\\\beta\\locked\\a.txt"), "in"), "opens the share by its name too", 0, 0);
    size = sizeof name;
    error = WNetGetUserA("T:", name, &size);
    check(!error && same(name, "bob"), "WNetGetUser", name, error);
    WNetCancelConnection2A("T:", 0, 1);
}
static void neighbours(void)
{
    static NETRESOURCEA found[64];
    NETRESOURCEA r;
    char names[600] = "";
    int n = 0;
    DWORD count = ~0u, size = sizeof found, error, i;
    HANDLE e = 0;
    ZeroMemory(&r, sizeof r);
    r.dwScope = RESOURCE_GLOBALNET;
    r.dwType = RESOURCETYPE_DISK;
    r.dwUsage = RESOURCEUSAGE_CONTAINER;
    r.dwDisplayType = RESOURCEDISPLAYTYPE_SERVER;
    r.lpRemoteName = "\\\\BETA";
    error = WNetOpenEnumA(RESOURCE_GLOBALNET, RESOURCETYPE_DISK, 0, &r, &e);
    if (!error) error = WNetEnumResourceA(e, &count, found, &size);
    if (!error)
        for (i = 0; i < count; ++i) n += wsprintfA(names + n, "%s|", found[i].lpRemoteName);
    if (e) WNetCloseEnum(e);
    check(!error && same(names, "\\\\BETA\\games|\\\\BETA\\locked|"), "the shares of a computer", names, error);
}

void mainCRTStartup(void)
{
    DWORD done = 0, before = GetLogicalDrives();
    HANDLE f;
    if (within(GetCommandLineA(), " child")) child();
    SetErrorMode(SEM_FAILCRITICALERRORS);
    names();
    folder();
    drives(before);
    changes();
    programs();
    letters(before);
    neighbours();
    used += wsprintfA(text + used, "%s\r\n", failures ? "NETWORK SHARES FAIL" : "NETWORK SHARES PASS");
    f = CreateFileA("C:\\SHARES.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(f, text, used, &done, 0);
    CloseHandle(f);
    ExitProcess(failures != 0);
}
