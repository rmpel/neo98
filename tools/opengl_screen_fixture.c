/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Guest side of tools/test_opengl_screen_host.py.

   A game on the whole screen: a mode of 800x600 in DEPTH bits, a window over
   all of it, no mouse pointer. It draws the same four quarters again and
   again: alone, with the pointer, alone, and while a window of its own is on
   top. In some parts it waits with the last picture instead, as a game does
   behind a message, and Windows draws: the window on top, a box of GDI. At
   last it ends OpenGL while the window stays.

   Each part makes a file C:\GLSCREEN.1 and so on when its pictures are shown
   and goes on until the test has put C:\GLGO.1 there. The pixels the program
   reads from the screen go into C:\GLSCREEN.TXT. */
#include <windows.h>
#include <GL/gl.h>
int _fltused = 1;
void *memset(void *at, int value, size_t bytes)
{
    volatile char *p = at;
    while (bytes--) *p++ = (char)value;
    return at;
}
static HANDLE file;
static HDC dc;
static void quarter(float x, float y, float red, float green, float blue)
{
    glColor3f(red, green, blue);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + 1, y); glVertex2f(x + 1, y + 1); glVertex2f(x, y + 1);
    glEnd();
}
static void picture(void)
{
    glClear(GL_COLOR_BUFFER_BIT);
    quarter(-1, 0, 1, 0, 0); quarter(0, 0, 0, 1, 0);
    quarter(-1, -1, 0, 0, 1); quarter(0, -1, .5f, .5f, .5f);
    SwapBuffers(dc);
}
static void part(BOOL draws)
{
    static char shown[] = "C:\\GLSCREEN.0", go[] = "C:\\GLGO.0";
    const DWORD start = GetTickCount();
    int turns = 0;
    MSG message;
    ++shown[sizeof shown - 2]; ++go[sizeof go - 2];
    do
    {
        while (PeekMessageA(&message, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&message);
        if (draws) picture();
        if (++turns == 20) CloseHandle(CreateFileA(shown, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
        Sleep(10);
    } while (GetFileAttributesA(go) == 0xffffffff && GetTickCount() - start < 15000);
}
static void pixels(const char *name)
{
    char line[160];
    DWORD done;
    wsprintfA(line, "%s %06x %06x %06x %06x\r\n", name, (int)GetPixel(dc, 200, 150), (int)GetPixel(dc, 600, 150),
              (int)GetPixel(dc, 200, 450), (int)GetPixel(dc, 600, 450));
    WriteFile(file, line, lstrlenA(line), &done, 0);
}
static HWND message(HWND window)
{
    const HWND over = CreateWindowExA(WS_EX_TOPMOST, "Static", "", WS_POPUP | WS_VISIBLE, 300, 200, 200, 200, window, 0, 0, 0);
    UpdateWindow(over);
    return over;
}
void mainCRTStartup(void)
{
    PIXELFORMATDESCRIPTOR format;
    WNDCLASSA type;
    DEVMODEA mode;
    HWND window, over;
    HGLRC context;
    RECT box = {300, 200, 500, 400};
    DWORD done;
    file = CreateFileA("C:\\GLSCREEN.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 800; mode.dmPelsHeight = 600; mode.dmBitsPerPel = DEPTH;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    ChangeDisplaySettingsA(&mode, CDS_FULLSCREEN);
    memset(&type, 0, sizeof type);
    type.style = CS_OWNDC; type.lpfnWndProc = DefWindowProcA; type.lpszClassName = "GlScreen";
    RegisterClassA(&type);
    window = CreateWindowExA(WS_EX_TOPMOST, "GlScreen", "", WS_POPUP | WS_VISIBLE, 0, 0, 800, 600, 0, 0, 0, 0);
    SetForegroundWindow(window);
    SetCursorPos(400, 20);
    ShowCursor(0);
    dc = GetDC(window);
    memset(&format, 0, sizeof format);
    format.nSize = sizeof format; format.nVersion = 1;
    format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    format.cColorBits = DEPTH;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &format), &format);
    context = wglCreateContext(dc);
    wglMakeCurrent(dc, context);
    part(TRUE);
    pixels("game");
    ShowCursor(1);
    part(TRUE);
    ShowCursor(0);
    part(TRUE);
    over = message(window);
    part(FALSE);
    part(TRUE);
    DestroyWindow(over);
    part(TRUE);
    FillRect(dc, &box, GetStockObject(WHITE_BRUSH));
    part(FALSE);
    part(TRUE);
    wglMakeCurrent(0, 0);
    wglDeleteContext(context);
    pixels("end");
    part(FALSE);
    CloseHandle(file);
    ExitProcess(0);
}
