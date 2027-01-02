/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The texture formats each Direct3D device gives a program: the devices of
   DirectX 3, 5 and 6 one after another, the one of DirectX 6 before and after
   the older ones. For every device the number of formats, and how many of them
   are compressed ones, named by a FourCC and without colour masks. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
void *memset(void *p, int c, unsigned n) { for (char *q = p; n--;) *q++ = (char)c; return p; }
void *memcpy(void *p, const void *s, unsigned n) { char *q = p; const char *r = s; while (n--) *q++ = *r++; return p; }
static HANDLE report;
static void line(const char *format, ...)
{
    char text[200]; DWORD n; va_list list;
    va_start(list, format); wvsprintfA(text, format, list); va_end(list);
    lstrcatA(text, "\r\n"); WriteFile(report, text, lstrlenA(text), &n, 0);
}
static void check(HRESULT hr, int step) { if (FAILED(hr)) { line("step %d failed %08x", step, hr); ExitProcess(step); } }
static unsigned formats, compressed;
static void count(const DDPIXELFORMAT *f) { ++formats; if (f->dwFlags & DDPF_FOURCC) ++compressed; }
static HRESULT CALLBACK old_format(DDSURFACEDESC *d, void *context) { (void)context; count(&d->ddpfPixelFormat); return D3DENUMRET_OK; }
static HRESULT CALLBACK format(DDPIXELFORMAT *f, void *context) { (void)context; count(f); return D3DENUMRET_OK; }
static void say(const char *device) { line("%s formats %d compressed %d", device, formats, compressed); formats = compressed = 0; }
static IDirectDraw *base; static IDirectDraw4 *dd;
static void directx6(const char *name, int step)
{
    IDirect3D3 *d3d; IDirect3DDevice3 *dev; IDirectDrawSurface4 *target; DDSURFACEDESC2 desc = {0};
    desc.dwSize = sizeof desc; desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
    desc.dwWidth = desc.dwHeight = 64;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY;
    check(IDirectDraw4_QueryInterface(dd, &IID_IDirect3D3, (void **)&d3d), step);
    check(IDirectDraw4_CreateSurface(dd, &desc, &target, 0), step + 1);
    check(IDirect3D3_CreateDevice(d3d, &IID_IDirect3DHALDevice, target, &dev, 0), step + 2);
    check(IDirect3DDevice3_EnumTextureFormats(dev, format, 0), step + 3);
    say(name);
    IDirect3DDevice3_Release(dev); IDirectDrawSurface4_Release(target); IDirect3D3_Release(d3d);
}
void mainCRTStartup(void)
{
    IDirect3D2 *d3d; IDirect3DDevice2 *dev2; IDirect3DDevice *dev1; IDirectDrawSurface *target;
    DDSURFACEDESC desc = {0};
    report = CreateFileA("C:\\FORMATS.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    check(DirectDrawCreate(0, &base, 0), 1);
    check(IDirectDraw_QueryInterface(base, &IID_IDirectDraw4, (void **)&dd), 2);
    check(IDirectDraw4_SetCooperativeLevel(dd, 0, DDSCL_NORMAL), 3);
    directx6("first", 10);
    desc.dwSize = sizeof desc; desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
    desc.dwWidth = desc.dwHeight = 64;
    desc.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE | DDSCAPS_VIDEOMEMORY;
    check(IDirectDraw_CreateSurface(base, &desc, &target, 0), 20);
    check(IDirectDraw_QueryInterface(base, &IID_IDirect3D2, (void **)&d3d), 21);
    check(IDirect3D2_CreateDevice(d3d, &IID_IDirect3DHALDevice, target, &dev2), 22);
    check(IDirect3DDevice2_EnumTextureFormats(dev2, old_format, 0), 23);
    say("directx5");
    /* A device of DirectX 6 beside it has them, and after it. */
    directx6("beside", 30);
    IDirect3DDevice2_Release(dev2); IDirectDrawSurface_Release(target);
    check(IDirectDraw_CreateSurface(base, &desc, &target, 0), 40);
    check(IDirectDrawSurface_QueryInterface(target, &IID_IDirect3DHALDevice, (void **)&dev1), 41);
    check(IDirect3DDevice_EnumTextureFormats(dev1, old_format, 0), 42);
    say("directx3");
    IDirect3DDevice_Release(dev1);
    directx6("last", 50);
    line("end");
    CloseHandle(report); ExitProcess(0);
}
