// SPDX-License-Identifier: GPL-2.0-or-later
// A state of a session with all its processes (tools/test_state_processes_host.py).
//
//   STPROCS.EXE       starts itself 64 times as "child", waits until each of
//                     them has counted itself, and opens the window
//                     StateProcesses "ready"; it ends with code 1 when one
//                     has not after a minute. The key G lets the children
//                     end; C:\STPROCS.TXT then says how many started, how
//                     many still ran, the sum of the numbers they gave back,
//                     how many ended with code 0, and the window is "done"
//   STPROCS.EXE child takes the next number, keeps it in its own memory and
//                     adds it to the sum when the first process lets it end
#include <windows.h>

enum { Wanted = 64 };
static HANDLE processes[Wanted], done;
static int started;
static volatile LONG *shared; // the numbers given out, the sum of those given back

static void report(HWND window)
{
    char text[256];
    int i, alive = 0, ended = 0, used;
    DWORD written, code;
    HANDLE file;
    for (i = 0; i < started; ++i)
        alive += WaitForSingleObject(processes[i], 0) == WAIT_TIMEOUT;
    SetEvent(done);
    for (i = 0; i < started; ++i)
    {
        code = 1;
        if (WaitForSingleObject(processes[i], 30000) == WAIT_OBJECT_0 && GetExitCodeProcess(processes[i], &code) && !code)
            ++ended;
    }
    used = wsprintfA(text, "started=%d\r\nalive=%d\r\nsum=%d\r\nended=%d\r\n", started, alive, (int)shared[1], ended);
    file = CreateFileA("C:\\STPROCS.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(file, text, used, &written, 0);
    CloseHandle(file);
    SetWindowTextA(window, "done");
}
static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_KEYDOWN && wparam == 'G')
        report(window);
    return DefWindowProcA(window, message, wparam, lparam);
}

void mainCRTStartup(void)
{
    const char *command = GetCommandLineA();
    const int length = lstrlenA(command);
    HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 4096, "StateProcessesShared");
    WNDCLASSA c = {0};
    MSG message;
    HWND window;
    int waited;
    done = CreateEventA(0, TRUE, FALSE, "StateProcessesDone");
    shared = (volatile LONG *)MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 0);
    if (length > 6 && !lstrcmpA(command + length - 6, " child"))
    {
        static volatile LONG number;
        number = InterlockedIncrement((LONG *)shared);
        WaitForSingleObject(done, INFINITE);
        InterlockedExchangeAdd((LONG *)shared + 1, number);
        ExitProcess(0);
    }
    for (; started < Wanted; ++started)
    {
        char own[MAX_PATH + 16];
        STARTUPINFOA start = {sizeof start};
        PROCESS_INFORMATION child;
        GetModuleFileNameA(0, own, MAX_PATH);
        lstrcatA(own, " child");
        if (!CreateProcessA(0, own, 0, 0, FALSE, 0, 0, 0, &start, &child))
            break;
        CloseHandle(child.hThread);
        processes[started] = child.hProcess;
    }
    for (waited = 0; waited < 60000 && *shared < started; waited += 50)
        Sleep(50);
    // A child without its number yet could take it after the load.
    if (*shared != Wanted)
        ExitProcess(1);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "StateProcesses";
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&c);
    window = CreateWindowExA(0, c.lpszClassName, "ready", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, 0, 0, c.hInstance, 0);
    SetFocus(window);
    while (GetMessageA(&message, 0, 0, 0) > 0)
        DispatchMessageA(&message);
    ExitProcess(0);
}
