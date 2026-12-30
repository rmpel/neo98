// SPDX-License-Identifier: GPL-2.0-or-later
// CreateProcessA and WinExec after SetFileApisToOEM (test_process_oem_host.py).
// The child records its ANSI directory and command line; the parent checks
// the caller's mode, buffers and errors after successful and failed launches.
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API U CreateProcessA(const char *, char *, void *, void *, U, U, void *, const char *, U *, U *);
API U WaitForSingleObject(U, U);
API U SetCurrentDirectoryA(const char *);
API U GetCurrentDirectoryA(U, char *);
API U GetModuleFileNameA(U, char *, U);
API U CreateFileA(const char *, U, U, void *, U, U, U);
API U SetFilePointer(U, U, U *, U);
API U WriteFile(U, const void *, U, U *, void *);
API U CloseHandle(U);
API U GetLastError(void);
API void ExitProcess(U);
API void SetFileApisToOEM(void);
API void SetFileApisToANSI(void);
API U AreFileApisANSI(void);
API const char *GetCommandLineA(void);
API U WinExec(const char *, U);
API U LoadModule(const char *, U *);

static char text[300];
static void line(U size)
{
    U done;
    const U file = CreateFileA("C:\\OEMCHILD.TXT", 0x40000000, 0, 0, 4, 0, 0);
    SetFilePointer(file, 0, 0, 2);
    text[size++] = '\r';
    text[size++] = '\n';
    WriteFile(file, text, size, &done, 0);
    CloseHandle(file);
}
static int same(const char *a, const char *b)
{
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
}
static void failure(U error)
{
    text[0] = '!';
    text[1] = (char)('0' + error / 100 % 10);
    text[2] = (char)('0' + error / 10 % 10);
    text[3] = (char)('0' + error % 10);
    line(4);
}
static void start(const char *application, char *command, const char *directory)
{
    static U startup[17], process[4];
    startup[0] = sizeof startup;
    if (CreateProcessA(application, command, 0, 0, 0, 0, 0, directory, startup, process))
    {
        if (WaitForSingleObject(process[0], 10000)) failure(999);
        CloseHandle(process[1]);
        CloseHandle(process[0]);
    }
    else failure(GetLastError());
}
void mainCRTStartup(void)
{
    const U size = GetModuleFileNameA(0, text, sizeof text);
    if (size > 9 && text[size - 9] == 'C') // ...\CHILD.EXE
    {
        const U length = GetCurrentDirectoryA(260, text);
        if (!length || length >= 260) ExitProcess(1);
        line(length);
        // Also report the child's command line, in ANSI, so each launch
        // (including the quoted-prefix retry) has its own expected result.
        const char *cmd = GetCommandLineA();
        U n = 0;
        while (n < 260 && cmd[n]) { text[n] = cmd[n]; ++n; }
        line(n);
        ExitProcess(0);
    }
    // E acute: 90h in both OEM 437 and 850, C9h in ANSI 1252.
    const char *folder = "E:\\CAF\x90 DIR", *image = "E:\\CAF\x90 DIR\\CHILD.EXE";
    char arg[] = "arg \x90", retry[] = "E:\\CAF\x90 DIR\\CHILD.EXE retry \x90";
    SetFileApisToOEM();
    static U si[17], pi[4];
    si[0] = sizeof si;
    if (CreateProcessA("E:\\MISSING.EXE", 0, 0, 0, 0, 0, 0, folder, si, pi) || GetLastError() != 2) failure(995);
    if (CreateProcessA(image, arg, 0, 0, 0, 0x400, 0, folder, si, pi) || GetLastError() != 50) failure(994);
    start(image, arg, folder);
    start(0, retry, folder);
    if (!SetCurrentDirectoryA(folder)) failure(GetLastError());
    start(image, 0, 0);
    if (WinExec("\"E:\\CAF\x90 DIR\\CHILD.EXE\" legacy \x90", 1) <= 32) failure(997);
    if (AreFileApisANSI() || !same(arg, "arg \x90") || !same(retry, "E:\\CAF\x90 DIR\\CHILD.EXE retry \x90")) failure(996);
    // LoadModule resolves a bare name against the ANSI current directory.
    // Reinterpreting A3h (pound sign) as OEM would launch the other copy
    // in the FAh (u acute) directory. Keep this adapter unsupported in OEM mode.
    if (!SetCurrentDirectoryA("E:\\\x9c")) failure(GetLastError());
    unsigned short show[] = {2, 1};
    unsigned char tail[] = {0};
    U block[] = {0, (U)tail, (U)show, 0};
    U loaded = LoadModule("CHILD.EXE", block);
    if (loaded || GetLastError() != 50) failure(loaded ? loaded : 992);
    SetFileApisToANSI();
    if (!AreFileApisANSI()) failure(993);
    text[0] = 'O';
    text[1] = 'K';
    line(2);
    ExitProcess(0);
}
