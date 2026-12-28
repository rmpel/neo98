/* SPDX-License-Identifier: GPL-2.0-or-later
 * DirectDraw color fills of a subrectangle on an odd-width video surface.
 * Inspect all bytes on the next lock, including untouched pixels and padding. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>

void *memset(void *address, int value, size_t bytes)
{
    volatile BYTE *p = address;
    for (size_t i = 0; i < bytes; ++i) p[i] = (BYTE)value;
    return address;
}

static void CheckRows(IDirectDraw *dd, DWORD depth)
{
    IDirectDrawSurface *surface = NULL;
    DDSURFACEDESC desc = {0};
    desc.dwSize = sizeof(desc);
    desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
    desc.dwWidth = 37;
    desc.dwHeight = 9;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;
    if (IDirectDraw_SetDisplayMode(dd, 640, 480, depth)) ExitProcess(10 + depth);
    if (IDirectDraw_CreateSurface(dd, &desc, &surface, NULL)) ExitProcess(50 + depth);
    const DWORD values[] = {0, 0xffffffff, 0x70707070, 0x13429eca};
    const int bytes = depth / 8;
    for (int i = 0; i < 4; ++i)
    {
        DDSURFACEDESC row = {0};
        row.dwSize = sizeof(row);
        if (IDirectDrawSurface_Lock(surface, NULL, &row, DDLOCK_WAIT, NULL)) ExitProcess(90 + i);
        if (row.lPitch < bytes * 37 || row.ddpfPixelFormat.dwRGBBitCount != depth) ExitProcess(100 + i);
        memset(row.lpSurface, 0x65, row.lPitch * 9);
        if (IDirectDrawSurface_Unlock(surface, row.lpSurface)) ExitProcess(110 + i);
        RECT rect = {3, 2, 34, 7};
        DDBLTFX fx = {0};
        fx.dwSize = sizeof(fx);
        fx.dwFillColor = values[i];
        if (IDirectDrawSurface_Blt(surface, &rect, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx))
            ExitProcess(120 + i);
        if (IDirectDrawSurface_Lock(surface, NULL, &row, DDLOCK_WAIT, NULL)) ExitProcess(130 + i);
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < row.lPitch; ++x)
            {
                const int pixel = x / bytes;
                const BYTE expected = y >= 2 && y < 7 && pixel >= 3 && pixel < 34
                    ? (BYTE)(values[i] >> ((x % bytes) * 8)) : 0x65;
                if (((BYTE *)row.lpSurface)[y * row.lPitch + x] != expected)
                    ExitProcess(140 + i + (depth == 32 ? 10 : 0));
            }
        if (IDirectDrawSurface_Unlock(surface, row.lpSurface)) ExitProcess(160 + i);
    }
    IDirectDrawSurface_Release(surface);
}

void mainCRTStartup(void)
{
    WNDCLASSA c = {0};
    IDirectDraw *dd = NULL;
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "FillRows";
    RegisterClassA(&c);
    HWND w = CreateWindowA(c.lpszClassName, "rows", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, NULL, NULL, NULL, NULL);
    if (!w || DirectDrawCreate(NULL, &dd, NULL)) ExitProcess(1);
    if (IDirectDraw_SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN)) ExitProcess(2);
    CheckRows(dd, 16);
    CheckRows(dd, 32);
    IDirectDraw_RestoreDisplayMode(dd);
    IDirectDraw_Release(dd);
    ExitProcess(0);
}
