/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A dialog with an SS_ETCHEDFRAME around its other controls
 * (tools/test_etched_frame_host.py), laid out as the progress box of
 * CorelDRAW 10's setup: two labels, a progress bar, an animation and, last
 * and over the whole box, the frame. None has WS_CLIPSIBLINGS.
 *
 * C:\ETCHED.TXT gets a line after each change: how much of every control is
 * on the screen ("1" when any pixel is not the colour of the dialog).
 */
#include <windows.h>
#include <commctrl.h>
void *memset(void *p, int c, unsigned n) { unsigned char *q = p; while (n--) *q++ = (unsigned char)c; return p; }
static HANDLE out;
static HWND box, text1, text2, bar, anim, frame;
static void put(const char *text) { DWORD n; WriteFile(out, text, lstrlenA(text), &n, 0); WriteFile(out, "\r\n", 2, &n, 0); }
static void pump(DWORD ms)
{
    MSG m;
    const DWORD end = GetTickCount() + ms;
    do
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        Sleep(5);
    } while ((int)(GetTickCount() - end) < 0);
}
static int ink(HDC dc, int x, int y, int cx, int cy)
{
    const COLORREF face = GetSysColor(COLOR_3DFACE);
    for (int j = 0; j < cy; ++j)
        for (int i = 0; i < cx; ++i)
            if (GetPixel(dc, x + i, y + j) != face) return 1;
    return 0;
}
static void look(const char *step)
{
    char line[200];
    HDC dc = GetDC(box);
    wsprintfA(line, "%s: text1=%d text2=%d bar=%d edge=%d", step, ink(dc, 54, 7, 100, 18), ink(dc, 54, 28, 100, 14),
              ink(dc, 60, 73, 30, 12), ink(dc, 0, 60, 2, 1));
    ReleaseDC(box, dc);
    put(line);
}
static HWND child(const char *name, const char *text, DWORD style, int x, int y, int cx, int cy)
{
    return CreateWindowExA(0, name, text, WS_CHILD | WS_VISIBLE | style, x, y, cx, cy, box, 0, GetModuleHandleA(0), 0);
}
static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }
void mainCRTStartup(void)
{
    WNDCLASSA c;
    int shown = 0;
    out = CreateFileA("C:\\ETCHED.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    InitCommonControls();
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)(COLOR_3DFACE + 1);
    c.lpszClassName = "EtchedBox";
    RegisterClassA(&c);
    box = CreateWindowExA(WS_EX_TOPMOST, "EtchedBox", "", WS_POPUP, 100, 100, 450, 128, 0, 0, c.hInstance, 0);
    text1 = child("Static", "Copying the files", SS_LEFT, 54, 7, 380, 18);
    bar = child(PROGRESS_CLASSA, "", 0, 57, 70, 329, 18);
    anim = child(ANIMATE_CLASSA, "", ACS_CENTER | ACS_TRANSPARENT | ACS_AUTOPLAY, 9, 20, 36, 39);
    text2 = child("Static", "Second line", SS_LEFT, 54, 28, 380, 37);
    frame = child("Static", "", SS_ETCHEDFRAME, 0, 0, 441, 122);
    SendMessageA(bar, PBM_SETPOS, 40, 0);
    ShowWindow(box, SW_SHOW);
    pump(400);
    look("shown");
    SetWindowTextA(text1, "Copying the next files");
    pump(60);
    look("first text");
    SetWindowTextA(text2, "Another second line");
    pump(60);
    look("second text");
    SendMessageA(bar, PBM_SETPOS, 50, 0);
    pump(60);
    look("bar");
    InvalidateRect(frame, 0, TRUE);
    pump(60);
    look("frame");
    InvalidateRect(box, 0, TRUE);
    pump(60);
    look("box");
    SendMessageA(anim, ACM_OPENA, (WPARAM)LoadLibraryA("SHELL32.DLL"), 160);
    for (int i = 0; i < 60 && !shown; ++i)
    {
        HDC dc;
        pump(50);
        dc = GetDC(box);
        shown = ink(dc, 9, 20, 36, 39);
        ReleaseDC(box, dc);
    }
    put(shown ? "animation: seen" : "animation: not seen");
    look("playing");
    put("DONE");
    ExitProcess(0);
}
