/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The keyboard after the host's window lost the focus and got it back while
 * a loop of USER itself runs (tools/test_modal_return_host.py).
 *
 * No timer runs and no other thread: nothing but the return of the focus
 * and the key wakes the program.
 *
 *   M  a message box with OK and Cancel; Enter answers it: box=1
 *   D  a dialog with a button that has the focus; Enter: dialog=1
 *   K  counts as a key of the window itself: key=1
 *   Q  ends the program
 *
 * C:\MODRET\RESULT.TXT gets the lines.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE;
static void line(const char *name, int value)
{
    DWORD n;
    char row[64];
    wsprintfA(row, "%s=%d\r\n", name, value);
    WriteFile(out, row, lstrlenA(row), &n, 0);
}

/* DLGTEMPLATE: a frame with a caption and one default button, IDOK. */
static const WORD dialog_template[] = {
    0x0080, 0x90c8, 0, 0, 1, 20, 20, 120, 60, 0, 0, 'M', 'o', 'd', 'a', 'l', 0,
    /* the next item starts at a multiple of four bytes */
    0, 0x0001, 0x5001, 0, 0, 40, 30, 40, 14, IDOK, 0xffff, 0x0080, 'O', 'K', 0, 0};

static INT_PTR CALLBACK dialog(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    (void)lparam;
    if (message == WM_INITDIALOG)
        return 1;
    if (message == WM_COMMAND && (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL))
    {
        EndDialog(hwnd, LOWORD(wparam));
        return 1;
    }
    return 0;
}

static LRESULT CALLBACK window(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_KEYDOWN)
    {
        if (wparam == 'M')
            line("box", MessageBoxA(hwnd, "Modal", "Modal box", MB_OKCANCEL));
        else if (wparam == 'D')
            line("dialog", (int)DialogBoxIndirectParamA(GetModuleHandleA(0), (const DLGTEMPLATE *)dialog_template, hwnd,
                                                        dialog, 0));
        else if (wparam == 'K')
            line("key", 1);
        else if (wparam == 'Q')
            DestroyWindow(hwnd);
        return 0;
    }
    if (message == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, message, wparam, lparam);
}

void mainCRTStartup(void)
{
    static WNDCLASSA c;
    MSG m;
    HWND hwnd;
    CreateDirectoryA("C:\\MODRET", 0);
    out = CreateFileA("C:\\MODRET\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    c.lpfnWndProc = window;
    c.hInstance = GetModuleHandleA(0);
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "ModalReturn";
    RegisterClassA(&c);
    hwnd = CreateWindowA("ModalReturn", "Modal return", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 60, 60, 400, 300, 0, 0,
                         c.hInstance, 0);
    SetFocus(hwnd);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    line("done", 1);
    CloseHandle(out);
    ExitProcess(0);
}
