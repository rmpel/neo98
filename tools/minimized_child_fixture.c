/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Minimized child windows and the mouse
   (tools/test_minimized_child_host.py).

   MINCHILD.EXE shows a frame with an MDICLIENT and three MDI children in it,
   minimizes them and clicks the small captions they become: once, twice, on
   the icon, on each of the three buttons. It also arranges them, sizes the
   frame around them and asks what lies under a point of them. Lines, to
   C:\MINCHILD.TXT and to COM1, for every step:

     step NAME
     WINDOW MESSAGE and its parameters, as the windows get them
     WINDOW RECT in the client area of the parent, minimized, maximized
     active WINDOW

   The same program measures the real Windows under QEMU. */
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

static char kept[160][100];
static LONG used;
static void keep(const char *format, ...)
{
    va_list list;
    const LONG at = InterlockedIncrement(&used) - 1;
    if (at >= 160)
        return;
    va_start(list, format);
    wvsprintfA(kept[at], format, list);
    va_end(list);
}

static HWND frame, client, kid[3], inner, board, piece[8];
static BOOL noting;
static const char *name_of(HWND h)
{
    static const char *const pieces[8] = {"p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7"};
    int i;
    for (i = 0; h && i < 8; ++i)
        if (h == piece[i])
            return pieces[i];
    return !h ? "none" : h == kid[0] ? "one" : h == kid[1] ? "two" : h == kid[2] ? "three" : h == client ? "client"
         : h == frame ? "frame" : h == inner ? "inner" : h == board ? "board" : "another";
}
static void note(HWND h, UINT m, WPARAM w, LPARAM l)
{
    const char *n = name_of(h);
    if (!noting)
        return;
    switch (m)
    {
    case WM_NCLBUTTONDOWN: keep("%s nclbuttondown %u", n, w); break;
    case WM_NCLBUTTONDBLCLK: keep("%s nclbuttondblclk %u", n, w); break;
    case WM_NCLBUTTONUP: keep("%s nclbuttonup %u", n, w); break;
    case WM_NCRBUTTONUP: keep("%s ncrbuttonup %u", n, w); break;
    case WM_CONTEXTMENU: keep("%s contextmenu", n); break;
    case WM_SYSCOMMAND:
        if ((w & 0xfff0) == SC_KEYMENU)
            keep("%s syscommand %04x %x", n, w, l);
        else
            keep("%s syscommand %04x", n, w);
        break;
    case WM_MOUSEACTIVATE:
        keep("%s mouseactivate %s %u %04x", n, name_of((HWND)w), LOWORD(l), HIWORD(l));
        break;
    case WM_LBUTTONDOWN: keep("%s lbuttondown", n); break;
    case WM_SETFOCUS: keep("%s setfocus", n); break;
    case WM_KILLFOCUS: keep("%s killfocus", n); break;
#ifdef EXPLORE
    case WM_WINDOWPOSCHANGING:
        keep("%s windowposchanging after %s %04x", n, name_of(((WINDOWPOS *)l)->hwndInsertAfter), ((WINDOWPOS *)l)->flags);
        break;
#endif
    case WM_QUERYOPEN: keep("%s queryopen", n); break;
    case WM_CLOSE: keep("%s close", n); break;
    case WM_DESTROY: keep("%s destroy", n); break;
    case WM_ENTERMENULOOP: keep("%s entermenuloop %u", n, w); break;
    case WM_EXITMENULOOP: keep("%s exitmenuloop %u", n, w); break;
    case WM_CHILDACTIVATE: keep("%s childactivate", n); break;
    case WM_MDIACTIVATE: keep("%s mdiactivate from %s to %s", n, name_of((HWND)w), name_of((HWND)l)); break;
    case WM_NCACTIVATE: keep("%s ncactivate %u", n, w); break;
    case WM_SIZE: keep("%s size %u: %d %d", n, w, LOWORD(l), HIWORD(l)); break;
    case WM_MOVE: keep("%s move %d %d", n, (short)LOWORD(l), (short)HIWORD(l)); break;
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
static LRESULT CALLBACK PlainProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    note(h, m, w, l);
    return DefWindowProcA(h, m, w, l);
}

static RECT place(HWND h)
{
    RECT r;
    GetWindowRect(h, &r);
    if (h != frame && h != board)
        MapWindowPoints(0, GetParent(h), (POINT *)&r, 2);
    return r;
}
static void point(int x, int y)
{
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, x * 65535 / (GetSystemMetrics(SM_CXSCREEN) - 1),
                y * 65535 / (GetSystemMetrics(SM_CYSCREEN) - 1), 0, 0);
}

/* How far down a click goes, and the time between two of them. */
static int row = 12, pause = 60;
/* Clicks (x, y) of a window; x below zero counts from its right edge. */
static struct { HWND window; int x, y, times, dx, dy; BOOL right; } act;
static volatile LONG ready;
static DWORD WINAPI hand(LPVOID none)
{
    RECT r;
    HWND menu;
    int i, x, y;
    GetWindowRect(act.window, &r);
    x = act.x < 0 ? r.right + act.x : r.left + act.x;
    y = r.top + act.y;
    point(x, y);
    Sleep(200);
    for (i = 0; i < act.times; ++i)
    {
        mouse_event(act.right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        Sleep(60);
        if (act.dx || act.dy)
        {
            Sleep(150);
            point(x + act.dx, y + act.dy);
            Sleep(200);
        }
        mouse_event(act.right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
        Sleep(pause);
    }
    Sleep(900);
    /* Where a menu opened, without its right edge: that depends on the
       language. It goes with Escape. */
    menu = FindWindowA((const char *)32768, 0);
    if (menu && IsWindowVisible(menu))
    {
        RECT at;
        GetWindowRect(menu, &at);
        if (at.right == 640)
            keep("menu to the right edge, %d, %d high, window %d %d %d", at.top, at.bottom - at.top, r.left, r.top,
                 r.bottom);
        else
            keep("menu %d %d, %d high, window %d %d %d", at.left, at.top, at.bottom - at.top, r.left, r.top, r.bottom);
    }
    keep("escape");
    for (i = 0; i < 2; ++i)
    {
        keybd_event(VK_ESCAPE, 0, 0, 0);
        Sleep(50);
        keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
        Sleep(250);
    }
    ready = 1;
    PostMessageA(frame ? frame : board, WM_NULL, 0, 0);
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
/* The children of a window from the top. */
static void order(HWND parent)
{
    char text[200] = "order";
    HWND h;
    for (h = GetWindow(parent, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT))
    {
        lstrcatA(text, " ");
        lstrcatA(text, name_of(h));
    }
    say("%s", text);
}
static void begin(void)
{
    pump(300);
    used = 0;
    noting = TRUE;
}
static void finish(const char *name)
{
    LONG i;
    pump(300);
    noting = FALSE;
    say("step %s", name);
    for (i = 0; i < used && i < 160; ++i)
        say("%s", kept[i]);
    for (i = 0; i < 3; ++i)
        if (IsWindow(kid[i]))
        {
            const RECT r = place(kid[i]);
            say("%s %d %d %d %d minimized %d maximized %d", name_of(kid[i]), r.left, r.top, r.right, r.bottom,
                IsIconic(kid[i]) != 0, IsZoomed(kid[i]) != 0);
        }
    say("active %s focus %s", name_of((HWND)SendMessageA(client, WM_MDIGETACTIVE, 0, 0)), name_of(GetFocus()));
    order(client);
}
static void click(const char *name, HWND h, int x, int times, int dx, int dy, BOOL right)
{
    DWORD n;
    begin();
    ready = 0;
    act.window = h, act.x = x, act.y = row, act.times = times, act.dx = dx, act.dy = dy;
    act.right = right;
    CloseHandle(CreateThread(0, 0, hand, 0, 0, &n));
    pump(0);
    finish(name);
}
static void under(const char *what, HWND h, int x, int y)
{
    RECT r;
    POINT p;
    HWND at;
    GetWindowRect(h, &r);
    p.x = r.left + x, p.y = r.top + y;
    at = WindowFromPoint(p);
    say("under %s: %s, hit %d", what, name_of(at), (int)SendMessageA(at, WM_NCHITTEST, 0, MAKELONG(p.x, p.y)));
}

static void placed(HWND h)
{
    WINDOWPLACEMENT p;
    p.length = sizeof p;
    GetWindowPlacement(h, &p);
    say("placement of %s: flags %x, %d %d", name_of(h), p.flags, (int)p.ptMinPosition.x, (int)p.ptMinPosition.y);
}
static void tell(const char *name, UINT message, WPARAM w, LPARAM l)
{
    begin();
    SendMessageA(client, message, w, l);
    finish(name);
}
static void minimize(const char *name, HWND h, BOOL down)
{
    begin();
    ShowWindow(h, down ? SW_MINIMIZE : SW_RESTORE);
    finish(name);
}
/* Whose turn it is: the next child, and the one after a child that goes. */
static void turns(void)
{
    static const char *const names[3] = {"one", "two", "three"};
    int i;
    for (i = 0; i < 3; ++i)
    {
        if (IsWindow(kid[i]))
            SendMessageA(client, WM_MDIDESTROY, (WPARAM)kid[i], 0);
        kid[i] = 0;
    }
    for (i = 0; i < 3; ++i)
        kid[i] = CreateMDIWindowA("MinChild", names[i], WS_VISIBLE, 20 + 30 * i, 20 + 30 * i, 260, 150, client,
                                  GetModuleHandleA(0), 0);
    tell("activate one", WM_MDIACTIVATE, (WPARAM)kid[0], 0);
    tell("next", WM_MDINEXT, 0, 0);
    tell("next again", WM_MDINEXT, 0, 0);
    tell("previous", WM_MDINEXT, 0, 1);
    tell("previous again", WM_MDINEXT, 0, 1);
    tell("the one after two", WM_MDINEXT, (WPARAM)kid[1], 0);
    tell("the one before two", WM_MDINEXT, (WPARAM)kid[1], 1);
    tell("activate one again", WM_MDIACTIVATE, (WPARAM)kid[0], 0);
    minimize("minimize three", kid[2], TRUE);
    tell("next with one minimized", WM_MDINEXT, 0, 0);
    tell("next with one minimized again", WM_MDINEXT, 0, 0);
    tell("next with one minimized, the third time", WM_MDINEXT, 0, 0);
    minimize("restore three", kid[2], FALSE);
    tell("activate one to hide two", WM_MDIACTIVATE, (WPARAM)kid[0], 0);
    ShowWindow(kid[1], SW_HIDE);
    tell("next with one hidden", WM_MDINEXT, 0, 0);
    tell("next with one hidden again", WM_MDINEXT, 0, 0);
    ShowWindow(kid[1], SW_SHOWNA);
    EnableWindow(kid[1], FALSE);
    tell("next with one disabled", WM_MDINEXT, 0, 0);
    tell("next with one disabled again", WM_MDINEXT, 0, 0);
    EnableWindow(kid[1], TRUE);
    tell("activate one once more", WM_MDIACTIVATE, (WPARAM)kid[0], 0);
    tell("one goes", WM_MDIDESTROY, (WPARAM)kid[0], 0);
    kid[0] = CreateMDIWindowA("MinChild", names[0], WS_VISIBLE, 20, 20, 260, 150, client, GetModuleHandleA(0), 0);
    tell("activate two", WM_MDIACTIVATE, (WPARAM)kid[1], 0);
    tell("three goes behind it", WM_MDIDESTROY, (WPARAM)kid[2], 0);
    kid[2] = 0;
}
/* Which places the minimized ones remember. */
static void places(void)
{
    minimize("one down", kid[0], TRUE);
    minimize("two down", kid[1], TRUE);
    minimize("one up", kid[0], FALSE);
    minimize("two up", kid[1], FALSE);
    minimize("two down first", kid[1], TRUE);
    minimize("one down then", kid[0], TRUE);
    SetWindowPos(kid[1], 0, 300, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    minimize("two up from its own place", kid[1], FALSE);
    minimize("two down again", kid[1], TRUE);
    placed(kid[1]);
    SendMessageA(client, WM_MDIICONARRANGE, 0, 0);
    minimize("two up after arranging", kid[1], FALSE);
    minimize("one up after arranging", kid[0], FALSE);
    minimize("one down after arranging", kid[0], TRUE);
    minimize("two down after arranging", kid[1], TRUE);
    placed(kid[0]);
    minimize("one up at last", kid[0], FALSE);
    placed(kid[0]);
}
/* Children of a window that is no MDI client. */
static void pieces(void)
{
    /* x and y of eight minimized ones, as far as the client area goes. */
    static const short at[4][8][2] = {
        {{10, 10}, {200, 40}, {30, 300}, {210, 305}, {350, 290}, {20, 180}, {300, 180}, {100, 90}},
        {{0, 0}, {160, 0}, {320, 0}, {0, 24}, {160, 24}, {320, 24}, {0, 48}, {160, 48}},
        {{320, 320}, {160, 316}, {0, 312}, {330, 308}, {170, 304}, {10, 300}, {340, 296}, {180, 292}},
        {{100, 330}, {90, 330}, {80, 330}, {70, 200}, {60, 200}, {50, 200}, {40, 100}, {30, 100}}};
    const HINSTANCE me = GetModuleHandleA(0);
    int i, n;
    RECT r;
    const HMENU bar = CreateMenu(), drop = CreatePopupMenu();
    for (i = 0; i < 8; ++i)
        AppendMenuA(drop, MF_STRING, 300 + i, "An item of the menu");
    AppendMenuA(bar, MF_POPUP, (UINT)drop, "Menu");
    frame = 0;
    board = CreateWindowExA(WS_EX_TOPMOST, "MinPlain", "board", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0,
                            560, 400, 0, 0, me, 0);
    for (i = 0; i < 2; ++i)
        piece[i] = CreateWindowExA(0, "MinPlain", i ? "p1" : "p0", WS_CHILD | WS_VISIBLE | WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS,
                                   20 + 30 * i, 20 + 30 * i, 260, 150, board, 0, me, 0);
    SetForegroundWindow(board);
    pump(300);
    order(board);
    click("a plain child's caption", piece[1], 200, 1, 0, 0, FALSE);
    order(board);
    click("the other's caption", piece[0], 60, 1, 0, 0, FALSE);
    order(board);
    row = 120;
    click("the client area", piece[1], 200, 1, 0, 0, FALSE);
    order(board);
    row = 12;
    click("the minimize button", piece[0], -45, 1, 0, 0, FALSE);
    order(board);
    r = place(piece[0]);
    say("p0 %d %d %d %d", r.left, r.top, r.right, r.bottom);
    click("its caption", piece[0], 60, 1, 0, 0, FALSE);
    click("its caption twice", piece[0], 60, 2, 0, 0, FALSE);
    /* Where the system menu opens. */
    SetWindowPos(piece[1], HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
    click("the icon of a child", piece[1], 12, 1, 0, 0, FALSE);
    ShowWindow(piece[0], SW_MINIMIZE);
    SetWindowPos(piece[0], 0, 30, 20, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(piece[1], 0, 150, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    click("its caption with room below", piece[0], 60, 1, 0, 0, FALSE);
    click("its icon with room below", piece[0], 12, 1, 0, 0, FALSE);
    click("the icon of the window", board, 12, 1, 0, 0, FALSE);
    SetWindowPos(board, 0, 50, 420, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    click("the icon of the window at the bottom", board, 12, 1, 0, 0, FALSE);
    SetWindowPos(board, 0, 560, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    click("the icon of the window at the right", board, 12, 1, 0, 0, FALSE);
    SetWindowPos(board, 0, 50, 420, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetMenu(board, bar);
    row = 32;
    click("the menu bar at the bottom", board, 20, 1, 0, 0, FALSE);
    SetWindowPos(board, 0, 560, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    click("the menu bar at the right", board, 20, 1, 0, 0, FALSE);
    row = 12;
    SetMenu(board, 0);
    SetWindowPos(board, 0, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    DestroyWindow(piece[0]);
    DestroyWindow(piece[1]);
    for (n = 0; n < 4; ++n)
    {
        say("step layout %d", n);
        for (i = 0; i < 8; ++i)
        {
            piece[i] = CreateWindowExA(0, "MinPlain", "p", WS_CHILD | WS_VISIBLE | WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS,
                                       0, 0, 260, 150, board, 0, me, 0);
            ShowWindow(piece[i], SW_MINIMIZE);
            r = place(piece[i]);
            say("p%d %d %d", i, r.left, r.top);
            SetWindowPos(piece[i], 0, at[n][i][0], at[n][i][1], 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        order(board);
        say("arranged %d", (int)ArrangeIconicWindows(board));
        for (i = 0; i < 8; ++i)
        {
            r = place(piece[i]);
            say("p%d %d %d", i, r.left, r.top);
        }
        for (i = 0; i < 8; ++i)
            DestroyWindow(piece[i]);
    }
    DestroyWindow(board);
}

void mainCRTStartup(void)
{
    static const char *const names[3] = {"one", "two", "three"};
    WNDCLASSA c;
    RECT r;
    HDC dc;
    int i;
    const HINSTANCE me = GetModuleHandleA(0);
    const RECT whole = {0, 0, 640, 480};
    out = CreateFileA("C:\\MINCHILD.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    /* No room for the taskbar, whether there is one or not. */
    SystemParametersInfoA(SPI_SETWORKAREA, 0, (void *)&whole, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = me;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hIcon = LoadIconA(0, IDI_EXCLAMATION);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpfnWndProc = FrameProc, c.lpszClassName = "MinFrame", RegisterClassA(&c);
    c.lpfnWndProc = ChildProc, c.lpszClassName = "MinChild", RegisterClassA(&c);
    c.lpfnWndProc = PlainProc, c.lpszClassName = "MinPlain", RegisterClassA(&c);
    frame = CreateWindowExA(WS_EX_TOPMOST, "MinFrame", "MDI", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0,
                            560, 400, 0, 0, me, 0);
    SetForegroundWindow(frame);
    pump(1500);
    /* A program that Windows starts by itself is not in front at once. */
    click("the frame", frame, 200, 1, 0, 0, FALSE);
    begin();
    for (i = 0; i < 3; ++i)
    {
        /* Its first messages come before its handle is known. */
        kid[i] = CreateMDIWindowA("MinChild", names[i], WS_VISIBLE, 20 + 30 * i, 20 + 30 * i, 260, 150, client, me, 0);
        keep("%s made, focus %s", names[i], name_of(GetFocus()));
    }
    inner = CreateWindowExA(0, "MinPlain", "", WS_CHILD | WS_VISIBLE, 0, 0, 200, 100, kid[0], 0, me, 0);
    finish("three children");
    click("the caption of two", kid[1], 60, 1, 0, 0, FALSE);
    row = 148;
    click("the edge of three", kid[2], 200, 1, 0, 0, FALSE);
    row = 130;
    click("the right button in two", kid[1], 10, 1, 0, 0, TRUE);
    row = 12;
    SendMessageA(client, WM_MDIACTIVATE, (WPARAM)kid[1], 0);
    click("the minimize button of one", kid[0], -45, 1, 0, 0, FALSE);
    ShowWindow(kid[0], SW_RESTORE);
    row = 60;
    click("the client area of three", kid[2], 240, 1, 0, 0, FALSE);
    click("the client area of three again", kid[2], 240, 1, 0, 0, FALSE);
    click("the window in one", kid[0], 20, 1, 0, 0, FALSE);
    row = 12;
    SendMessageA(client, WM_MDIACTIVATE, (WPARAM)kid[2], 0);

    begin();
    ShowWindow(kid[0], SW_MINIMIZE);
    finish("minimize one");
    begin();
    ShowWindow(kid[1], SW_MINIMIZE);
    finish("minimize two");
    under("the caption of one", kid[0], 60, 12);
    under("the edge of one", kid[0], 1, 1);
    under("the icon of one", kid[0], 12, 12);
    under("restore", kid[0], 160 - 45, 12);
    under("maximize", kid[0], 160 - 28, 12);
    under("close", kid[0], 160 - 12, 12);
    say("visible one %d inner %d", IsWindowVisible(kid[0]), IsWindowVisible(inner));
    dc = GetWindowDC(kid[0]);
    i = GetClipBox(dc, &r);
    say("clip of one %d: %d %d %d %d", i, r.left, r.top, r.right, r.bottom);
    ReleaseDC(kid[0], dc);
    dc = GetDC(inner);
    i = GetClipBox(dc, &r);
    say("clip of inner %d: %d %d %d %d", i, r.left, r.top, r.right, r.bottom);
    ReleaseDC(inner, dc);

    click("one click", kid[0], 60, 1, 0, 0, FALSE);
    click("the icon", kid[0], 12, 1, 0, 0, FALSE);
    click("the right button", kid[0], 60, 1, 0, 0, TRUE);
    click("two clicks", kid[0], 60, 2, 0, 0, FALSE);
    begin();
    ShowWindow(kid[0], SW_MINIMIZE);
    finish("minimize one again");
    click("the restore button", kid[0], -45, 1, 0, 0, FALSE);
    ShowWindow(kid[0], SW_MINIMIZE);
    click("the maximize button", kid[0], -28, 1, 0, 0, FALSE);
    begin();
    SendMessageA(client, WM_MDIRESTORE, (WPARAM)kid[0], 0);
    finish("restore one");
    ShowWindow(kid[0], SW_MINIMIZE);
    ShowWindow(kid[2], SW_MINIMIZE);
    click("drag one", kid[0], 60, 1, 50, -90, FALSE);
    placed(kid[0]);
    click("drag three", kid[2], 60, 1, -40, -50, FALSE);
    begin();
    SendMessageA(client, WM_MDIICONARRANGE, 0, 0);
    finish("arrange");
    placed(kid[0]);
    begin();
    SetWindowPos(frame, 0, 0, 0, 480, 360, SWP_NOMOVE | SWP_NOZORDER);
    finish("a smaller frame");
    begin();
    SetWindowPos(frame, 0, 0, 0, 560, 400, SWP_NOMOVE | SWP_NOZORDER);
    finish("the frame as before");
    click("the close button", kid[1], -12, 1, 0, 0, FALSE);
    click("two clicks on three", kid[2], 60, 2, 0, 0, FALSE);
    click("the icon twice", kid[0], 12, 2, 0, 0, FALSE);
    ShowWindow(kid[0], SW_MINIMIZE);
    pause = 800;
    click("two slow clicks", kid[0], 60, 2, 0, 0, FALSE);
    pause = 60;
    turns();
    places();
    DestroyWindow(frame);
    pieces();
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
