/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Windows while a program reads a CD in a slow drive. A thread of its own
   reads D:\WIN98\BIG.BIN in large blocks, copies it with CopyFile, and reads it
   through one handle together with a second thread; the first thread does
   what a window does, it sleeps for a moment and looks again, and reports
   the longest time it stood still. */
#include <windows.h>
enum { Block = 1 << 20 };
static HANDLE report;
static char *buffers[2];
static void line(const char *format, ...)
{
    char text[200]; DWORD n; va_list list;
    va_start(list, format); wvsprintfA(text, format, list); va_end(list);
    lstrcatA(text, "\r\n"); WriteFile(report, text, lstrlenA(text), &n, 0);
}
static HANDLE open(void) { return CreateFileA("D:\\WIN98\\BIG.BIN", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); }
/* The blocks one thread got from a handle two of them read, as a bit each:
   the file names every block in its first word. */
static HANDLE shared;
static DWORD WINAPI reader(void *which)
{
    DWORD got, blocks = 0;
    while (ReadFile(shared, buffers[(int)which], Block, &got, 0) && got)
        blocks |= got == Block || *(DWORD *)buffers[(int)which] == 3 ? 1u << *(DWORD *)buffers[(int)which] : 0x80000000u;
    return blocks;
}
static DWORD WINAPI work(void *what)
{
    DWORD got, put, total = 0; HANDLE in, out;
    switch ((int)what)
    {
    case 0: /* as the shell copies */
        in = open(); out = CreateFileA("C:\\READ.BIN", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        while (ReadFile(in, buffers[0], Block, &got, 0) && got && WriteFile(out, buffers[0], got, &put, 0)) total += put;
        total += SetFilePointer(in, 0, 0, FILE_CURRENT) != total;
        CloseHandle(in); CloseHandle(out);
        return total;
    case 1:
        return CopyFileA("D:\\WIN98\\BIG.BIN", "C:\\COPY.BIN", TRUE);
    case 2:
    {
        HANDLE threads[2]; DWORD id, blocks[2];
        shared = open();
        for (int i = 0; i < 2; ++i) threads[i] = CreateThread(0, 0, reader, (void *)i, 0, &id);
        WaitForMultipleObjects(2, threads, TRUE, INFINITE);
        for (int i = 0; i < 2; ++i) GetExitCodeThread(threads[i], &blocks[i]);
        CloseHandle(shared);
        return blocks[0] & blocks[1] ? 0x40000000 : blocks[0] | blocks[1];
    }
    default: /* the handle goes while the drive reads */
        in = shared = open();
        SetLastError(0);
        return ReadFile(in, buffers[0], Block, &got, 0) ? 1 : GetLastError();
    }
}
void mainCRTStartup(void)
{
    static const char *const names[] = {"read", "copy", "shared", "closed"};
    report = CreateFileA("C:\\SLOW.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    for (int i = 0; i < 2; ++i) buffers[i] = VirtualAlloc(0, Block, MEM_COMMIT, PAGE_READWRITE);
    /* The first read shows that the drive is slow, and still stops all. */
    { DWORD got; shared = open(); ReadFile(shared, buffers[0], 32768, &got, 0); CloseHandle(shared); }
    for (int i = 0; i < 4; ++i)
    {
        DWORD id, result = 0, start = GetTickCount(), last = start, worst = 0, rounds = 0;
        HANDLE thread = CreateThread(0, 0, work, (void *)i, 0, &id);
        do
        {
            const DWORD now = GetTickCount();
            if (now - last > worst) worst = now - last;
            last = now;
            if (i == 3 && rounds == 10) CloseHandle(shared);
            ++rounds;
        } while (WaitForSingleObject(thread, 5) == WAIT_TIMEOUT);
        if (GetTickCount() - last > worst) worst = GetTickCount() - last;
        GetExitCodeThread(thread, &result);
        line("%s result %x ms %d worst %d", names[i], result, GetTickCount() - start, worst);
    }
    line("end");
    CloseHandle(report); ExitProcess(0);
}
