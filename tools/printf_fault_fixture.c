/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * USER32's wsprintfA and wvsprintfA with pointers that lead nowhere
 * (tools/test_printf_fault_host.py). C:\PRINTF.TXT and COM1 get one line a
 * case: the answer and the text that is left.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpynA(row, text, sizeof row - 2);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static void say(const char *name, int answer, const char *left)
{
    char text[200];
    wsprintfA(text, "%s: %d \"%s\"", name, answer, left);
    line(text);
}

void mainCRTStartup(void)
{
    char text[64];
    const char *nothing[2] = {0, "end"}, *astray[1] = {(const char *)0x00000010}, *good[2] = {"one", "two"};
    char *page = VirtualAlloc(0, 8192, MEM_RESERVE, PAGE_NOACCESS);
    out = CreateFileA("C:\\PRINTF.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);

    lstrcpyA(text, "before");
    say("null string", wvsprintfA(text, "%s and %s", (va_list)nothing), text);
    lstrcpyA(text, "before");
    say("null string after text", wvsprintfA(text, "ab%s", (va_list)nothing), text);
    lstrcpyA(text, "before");
    say("stray string", wvsprintfA(text, "%s", (va_list)astray), text);
    lstrcpyA(text, "before");
    say("null arguments", wvsprintfA(text, "%d", 0), text);
    lstrcpyA(text, "before");
    say("null format", wvsprintfA(text, 0, (va_list)good), text);
    say("null output", wvsprintfA(0, "%s", (va_list)good), "");
    VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE);
    say("output ends", wvsprintfA(page + 4094, "%s", (va_list)good), page + 4094);
    lstrcpyA(text, "before");
    say("wsprintf", wsprintfA(text, "%d %s", 7, (char *)0), text);
    lstrcpyA(text, "before");
    say("good", wvsprintfA(text, "%s and %s", (va_list)good), text);
    line("MEASURE_DONE");
    ExitProcess(0);
}
