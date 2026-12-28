/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Prints a line on LPT1 and stays until it is ended. */
#include <windows.h>
void mainCRTStartup(void)
{
    DWORD n;
    const HANDLE port = CreateFileA("LPT1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    WriteFile(port, "printed\r\n", 9, &n, 0);
    CloseHandle(port);
    CreateWindowExA(0, "STATIC", "Printed", WS_POPUP | WS_VISIBLE, 0, 0, 64, 64, 0, 0, 0, 0);
    for (;;) Sleep(1000);
}
