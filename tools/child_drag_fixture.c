/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Child windows moved and sized with the mouse and the keyboard
   (tools/test_child_drag_host.py).

   CHILDDRG.EXE shows a frame with an MDICLIENT, in it an MDI child, in that
   a child window with a caption and a sizing border of its own and a plain
   one without a frame, and drags them from a second thread with mouse_event
   and keybd_event: by the caption, by a corner, past the edge of the parent,
   given up with Escape, from the keyboard, minimized, sent
   SC_MOVE | HTCAPTION by the program itself, and without WS_VISIBLE as the
   form designer of Visual Basic does it. Lines, to C:\CHILDDRG.TXT and to
   COM1, for every drag:

     scene NAME
     MESSAGE and its parameters, as the dragged window gets them
     at KIND: window RECT clip RECT (seen by the second thread in the drag)
     ends RECT style WS_VISIBLE and WS_MINIMIZE

   The rectangles of the window are in the client area of its parent, all
   others as they come. The same program measures the real Windows under
   QEMU. */
#include <windows.h>
#include <stdarg.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[400];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}

/* The lines of one drag are kept and written at its end: the port is slow. */
static char kept[120][120];
static LONG used;
static void keep(const char *format, ...)
{
    va_list list;
    const LONG at = InterlockedIncrement(&used) - 1;
    if (at >= 120)
        return;
    va_start(list, format);
    wvsprintfA(kept[at], format, list);
    va_end(list);
}

static HWND frame, client, child, nested, plain, top, watched;
static LPARAM command_point;

static const char *name_of(HWND h)
{
    return !h ? "top" : h == nested ? "nested" : h == plain ? "plain" : h == child ? "child" : h == top ? "itself" : "another";
}

static RECT place(HWND h)
{
    RECT r;
    GetWindowRect(h, &r);
    if (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)
        MapWindowPoints(0, GetParent(h), (POINT *)&r, 2);
    return r;
}

static void note(HWND h, UINT m, WPARAM w, LPARAM l)
{
    const RECT *r = (const RECT *)l;
    const WINDOWPOS *p = (const WINDOWPOS *)l;
    if (h != watched)
        return;
    switch (m)
    {
    case WM_NCLBUTTONDOWN: keep("nclbuttondown %u", w); break;
    case WM_NCLBUTTONUP: keep("nclbuttonup %u", w); break;
    case WM_LBUTTONUP: keep("lbuttonup"); break;
    case WM_SYSCOMMAND: keep("syscommand %04x", w); break;
    case WM_ENTERSIZEMOVE: keep("entersizemove"); break;
    case WM_EXITSIZEMOVE: keep("exitsizemove"); break;
    case WM_GETMINMAXINFO: keep("getminmaxinfo"); break;
    case WM_SIZING: keep("sizing %u: %d %d %d %d", w, r->left, r->top, r->right, r->bottom); break;
    case WM_MOVING: keep("moving: %d %d %d %d", r->left, r->top, r->right, r->bottom); break;
    case WM_WINDOWPOSCHANGING: 
        keep("windowposchanging: %d %d %d %d %04x after %s", p->x, p->y, p->cx, p->cy, p->flags,
             name_of(p->hwndInsertAfter));
        break;
    case WM_WINDOWPOSCHANGED: keep("windowposchanged: %d %d %d %d %04x", p->x, p->y, p->cx, p->cy, p->flags); break;
    case WM_MOVE: keep("move %d %d", (short)LOWORD(l), (short)HIWORD(l)); break;
    case WM_SIZE: keep("size %u: %d %d", w, LOWORD(l), HIWORD(l)); break;
    case WM_CAPTURECHANGED: keep("capturechanged"); break;
    }
}
static LRESULT CALLBACK FrameProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_CREATE)
    {
        CLIENTCREATESTRUCT c = {0, 100};
        client = CreateWindowA("MDICLIENT", "", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 0, 0, h, 0, 0, &c);
    }
    return DefFrameProcA(h, client, m, w, l);
}
static LRESULT CALLBACK ChildProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    note(h, m, w, l);
    return DefMDIChildProcA(h, m, w, l);
}
static LRESULT CALLBACK NestedProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    note(h, m, w, l);
    /* How programs let a window without a caption be dragged. */
    if (m == WM_LBUTTONDOWN && (h == plain || h == top))
    {
        ReleaseCapture();
        if (command_point == -3)
        {
            /* The pointer is half the way on when the command comes. */
            Sleep(330);
            SendMessageA(h, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0);
        }
        else if (command_point == -1)
            SendMessageA(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        else
            SendMessageA(h, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, command_point);
        keep("the command returned");
        return 0;
    }
    /* The designer of Visual Basic: the window around the form does not draw
       and is larger as long as the form is sized. */
    if (m == WM_NCLBUTTONDOWN && w == HTBOTTOMRIGHT && command_point == -2)
    {
        LRESULT result;
        RECT r = place(child);
        SendMessageA(child, WM_SETREDRAW, FALSE, 0);
        SetWindowPos(child, 0, 0, 0, 1024, 768, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        result = DefWindowProcA(h, m, w, l);
        SetWindowPos(child, 0, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        SendMessageA(child, WM_SETREDRAW, TRUE, 0);
        RedrawWindow(child, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        keep("the designer draws again");
        return result;
    }
    return DefWindowProcA(h, m, w, l);
}

static void point(int x, int y, DWORD more)
{
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, x * 65535 / (GetSystemMetrics(SM_CXSCREEN) - 1),
                y * 65535 / (GetSystemMetrics(SM_CYSCREEN) - 1), 0, 0);
    Sleep(150);
    if (more)
    {
        mouse_event(more, 0, 0, 0, 0);
        Sleep(250);
    }
}
static void key(BYTE k)
{
    keybd_event(k, 0, 0, 0);
    Sleep(50);
    keybd_event(k, 0, KEYEVENTF_KEYUP, 0);
    Sleep(250);
}
static void look(const char *kind)
{
    const RECT r = place(watched);
    RECT c;
    GetClipCursor(&c);
    keep("at %s: window %d %d %d %d clip %d %d %d %d", kind, r.left, r.top, r.right, r.bottom, c.left, c.top, c.right,
         c.bottom);
}

/* One drag of the watched window from (x, y) of its rectangle. */
static struct { int x, y, dx, dy; BYTE end; } drag;
static volatile LONG ready;
static DWORD WINAPI hand(LPVOID kind)
{
    RECT r;
    GetWindowRect(watched, &r);
    if (kind)
    {
        /* From the keyboard: the command is on its way already. */
        Sleep(400);
        look("start");
        key(VK_RIGHT);
        key(VK_RIGHT);
        key(VK_DOWN);
        look("keys");
        key(drag.end);
        /* A command that still waits for the mouse ends now. */
        if ((UINT)kind == (SC_MOVE | HTCAPTION))
        {
            keep("the button");
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
            Sleep(250);
            mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
            Sleep(250);
        }
    }
    else
    {
        const int x = r.left + drag.x, y = r.top + drag.y;
        point(x, y, MOUSEEVENTF_LEFTDOWN);
        look("press");
        point(x + drag.dx / 2, y + drag.dy / 2, 0);
        point(x + drag.dx, y + drag.dy, 0);
        look("drag");
        if (drag.end)
            key(drag.end);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        Sleep(250);
    }
    Sleep(200);
    ready = 1;
    PostMessageA(frame, WM_NULL, 0, 0);
    return 0;
}
static void pump(DWORD ms)
{
    MSG m;
    const DWORD until = GetTickCount() + ms;
    while (ms ? (long)(until - GetTickCount()) > 0 : !ready)
    {
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            if (!TranslateMDISysAccel(client, &m))
            {
                TranslateMessage(&m);
                DispatchMessageA(&m);
            }
    }
}
static void scene(const char *name, HWND h, int x, int y, int dx, int dy, BYTE end, UINT command)
{
    DWORD n;
    RECT r;
    LONG i;
    pump(300);
    watched = h;
    used = 0;
    ready = 0;
    drag.x = x, drag.y = y, drag.dx = dx, drag.dy = dy, drag.end = end;
    CloseHandle(CreateThread(0, 0, hand, (LPVOID)command, 0, &n));
    if (command)
        PostMessageA(h, WM_SYSCOMMAND, command, 0);
    pump(0);
    pump(200);
    watched = 0;
    say("scene %s", name);
    for (i = 0; i < used && i < 120; ++i)
        say("%s", kept[i]);
    r = place(h);
    say("ends %d %d %d %d visible %d minimized %d below %s", r.left, r.top, r.right, r.bottom,
        (GetWindowLongA(h, GWL_STYLE) & WS_VISIBLE) != 0, IsIconic(h) != 0,
        h == top || h == child ? "-" : name_of(GetWindow(h, GW_HWNDPREV)));
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    RECT r;
    const HINSTANCE me = GetModuleHandleA(0);
    out = CreateFileA("C:\\CHILDDRG.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = me;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = FrameProc, c.lpszClassName = "DragFrame", RegisterClassA(&c);
    c.lpfnWndProc = ChildProc, c.lpszClassName = "DragChild", RegisterClassA(&c);
    c.lpfnWndProc = NestedProc, c.lpszClassName = "DragNested", RegisterClassA(&c);
    frame = CreateWindowExA(WS_EX_TOPMOST, "DragFrame", "MDI", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0,
                            600, 420, 0, 0, me, 0);
    child = CreateMDIWindowA("DragChild", "child", WS_VISIBLE, 20, 20, 300, 200, client, me, 0);
    nested = CreateWindowExA(0, "DragNested", "nested", WS_CHILD | WS_VISIBLE | WS_CAPTION | WS_THICKFRAME, 20, 20, 160,
                             80, child, 0, me, 0);
    plain = CreateWindowExA(0, "DragNested", "", WS_CHILD | WS_VISIBLE | WS_BORDER, 200, 20, 60, 40, child, 0, me, 0);
    SetForegroundWindow(frame);
    pump(1500);
    GetClientRect(client, &r);
    MapWindowPoints(client, 0, (POINT *)&r, 2);
    say("client %d %d %d %d", r.left, r.top, r.right, r.bottom);

    scene("caption", child, 120, 12, 40, 30, 0, 0);
    scene("corner", child, 298, 198, 30, 20, 0, 0);
    scene("top left", child, 1, 1, -20, -10, 0, 0);
    scene("no way", child, 120, 12, 0, 0, 0, 0);
    scene("past the edge", child, 120, 12, 460, 380, 0, 0);
    MoveWindow(child, 60, 50, 330, 220, TRUE);
    scene("escape", child, 120, 12, 40, 30, VK_ESCAPE, 0);
    scene("nested caption", nested, 60, 12, 20, 24, 0, 0);
    scene("nested corner", nested, 158, 78, 24, 16, 0, 0);
    scene("plain", plain, 20, 20, 16, 40, 0, 0);
    command_point = MAKELONG(5, 5);
    scene("plain with another point", plain, 20, 20, -10, -10, 0, 0);
    command_point = -1;
    scene("plain as a caption", plain, 20, 20, 6, -14, 0, 0);
    command_point = -2;
    scene("designer", nested, 182, 94, -30, -20, 0, 0);
    command_point = 0;
    scene("keys move", child, 0, 0, 0, 0, VK_RETURN, SC_MOVE);
    scene("keys size", child, 0, 0, 0, 0, VK_RETURN, SC_SIZE);
    scene("keys escape", child, 0, 0, 0, 0, VK_ESCAPE, SC_MOVE);
    /* The form of Visual Basic is sized while its window does not draw. */
    SendMessageA(nested, WM_SETREDRAW, FALSE, 0);
    scene("without drawing", nested, 0, 0, 0, 0, VK_RETURN, SC_SIZE | 8);
    SendMessageA(nested, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(child, 0, TRUE);
    ShowWindow(child, SW_MINIMIZE);
    scene("minimized", child, 60, 12, 80, -60, 0, 0);
    ShowWindow(child, SW_RESTORE);
    pump(300);
    r = place(child);
    say("restored %d %d %d %d", r.left, r.top, r.right, r.bottom);
    ShowWindow(child, SW_MINIMIZE);
    pump(300);
    r = place(child);
    say("minimized again %d %d %d %d", r.left, r.top, r.right, r.bottom);
    /* The same with a window of its own. */
    top = CreateWindowExA(WS_EX_TOPMOST, "DragNested", "top", WS_POPUP | WS_VISIBLE | WS_CAPTION | WS_THICKFRAME, 100, 100,
                          200, 120, 0, 0, me, 0);
    scene("top caption", top, 60, 12, 40, 30, 0, 0);
    scene("top corner", top, 198, 118, 30, 20, 0, 0);
    scene("top no way", top, 60, 12, 0, 0, 0, 0);
    scene("top little way", top, 60, 12, 2, 2, 0, 0);
    scene("top escape", top, 60, 12, 40, 30, VK_ESCAPE, 0);
    scene("top client", top, 60, 60, 20, 30, 0, 0);
    command_point = MAKELONG(5, 5);
    scene("top client with another point", top, 60, 60, -10, -20, 0, 0);
    command_point = -1;
    scene("top client as a caption", top, 60, 60, 20, 30, 0, 0);
    command_point = -3;
    scene("top client late", top, 60, 60, -40, -20, 0, 0);
    scene("top corner no way", top, 228, 138, 0, 0, 0, 0);
    scene("top corner escape", top, 228, 138, 30, 20, VK_ESCAPE, 0);
    scene("top keys with the mouse command", top, 0, 0, 0, 0, VK_RETURN, SC_SIZE | 8);
    /* The command of the mouse while no button is down. */
    scene("top without the button", top, 0, 0, 0, 0, VK_RETURN, SC_MOVE | HTCAPTION);
    DestroyWindow(top);
    DestroyWindow(frame);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
