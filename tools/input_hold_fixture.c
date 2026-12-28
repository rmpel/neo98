// SPDX-License-Identifier: GPL-2.0-or-later
/* A click that a program has seen but not taken, or cannot take, must not hold
   back the input behind it (tools/test_input_hold_host.py).
   wait:  looks at the press with PM_NOREMOVE and then waits in WaitMessage.
          The release is new input and ends the wait: exit code 0.
   sleep: never reads its messages. Close Program must still answer.
   mouse: the same, and the program holds the mouse (SetCapture). */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U); API char *GetCommandLineA(void); API U GetModuleHandleA(const char *); API void Sleep(U);
API U RegisterClassA(const U *); API U DefWindowProcA(U, U, U, U); API U DispatchMessageA(const U *);
API U CreateWindowExA(U, const char *, const char *, U, U, U, U, U, U, U, U, U);
API U PeekMessageA(U *, U, U, U, U); API U WaitMessage(void); API U SetCapture(U);
enum { ButtonDown = 0x201, ButtonUp = 0x202, NoRemove = 0, Remove = 1 };
static U __stdcall procedure(U window, U message, U wp, U lp) { return DefWindowProcA(window, message, wp, lp); }
void mainCRTStartup(void)
{
    const U instance = GetModuleHandleA(0);
    U message[7], type[10] = {0, (U)procedure, 0, 0, instance, 0, 0, 6, 0, (U)"InputHold"};
    U sleeps = 0, holds = 0, window;
    for (const char *line = GetCommandLineA(); *line; ++line)
        if (line[0] == ' ' && (line[1] == 's' || line[1] == 'm')) { sleeps = 1; holds = line[1] == 'm'; }
    if (!RegisterClassA(type)) ExitProcess(2);
    window = CreateWindowExA(0, "InputHold", "Input hold", 0x10cf0000, 20, 20, 300, 200, 0, 0, instance, 0);
    if (!window) ExitProcess(3);
    while (!PeekMessageA(message, 0, ButtonDown, ButtonDown, NoRemove))
    {
        while (PeekMessageA(message, 0, 0, ButtonDown - 1, Remove)) DispatchMessageA(message);
        Sleep(10);
    }
    if (holds) SetCapture(window);
    if (sleeps) Sleep(~0u);
    for (;;)
    {
        PeekMessageA(message, 0, 0, 0, NoRemove); /* seen, all of it: only new input ends the wait */
        WaitMessage();
        if (PeekMessageA(message, 0, ButtonUp, ButtonUp, NoRemove)) ExitProcess(0);
    }
}
