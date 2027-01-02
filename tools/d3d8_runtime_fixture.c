/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Direct3D 8 with everything that reaches the driver through a handle: managed
   textures and ones out of system memory, a vertex and an index buffer, and
   the filter between mip levels, whose numbers are others than in DirectX 7.
   DDRAW frees the record of each of them right after it was named, so the
   program makes all its textures first and draws them afterwards. Once with
   the vertex processing of the runtime and once with that of the driver. */
#define COBJMACROS
#include <windows.h>
#include <d3d8.h>
void *memset(void *p, int c, unsigned n) { for (char *q = p; n--;) *q++ = (char)c; return p; }
void *memcpy(void *p, const void *s, unsigned n) { char *q = p; const char *r = s; while (n--) *q++ = *r++; return p; }
int _fltused;
enum { Textures = 24 };
struct corner { float x, y, z, w, u, v; };
static HANDLE report;
static void line(const char *format, ...)
{
    char text[200]; DWORD n; va_list list;
    va_start(list, format); wvsprintfA(text, format, list); va_end(list);
    lstrcatA(text, "\r\n"); WriteFile(report, text, lstrlenA(text), &n, 0);
}
static void check(HRESULT hr, int step) { if (FAILED(hr)) { line("step %d failed %08x", step, hr); ExitProcess(step); } }
static DWORD colour(unsigned i) { return 0xff000000 | (i * 10 + 8) << 16 | (250 - i * 9) << 8 | (i & 1 ? 0xe0 : 0x20); }
/* Each level of a texture in a colour of its own. */
static void fill(IDirect3DTexture8 *map, unsigned size, unsigned levels, DWORD first, DWORD second)
{
    for (unsigned level = 0; level < levels; ++level)
    {
        D3DLOCKED_RECT locked;
        check(IDirect3DTexture8_LockRect(map, level, &locked, 0, 0), 10);
        for (unsigned y = 0; y < size >> level; ++y)
            for (unsigned x = 0; x < size >> level; ++x)
                ((DWORD *)((char *)locked.pBits + y * locked.Pitch))[x] = level ? second : first;
        check(IDirect3DTexture8_UnlockRect(map, level), 11);
    }
}
static DWORD drawn(IDirect3DDevice8 *dev, IDirect3DSurface8 *target, IDirect3DSurface8 *copy, IDirect3DTexture8 *map)
{
    D3DLOCKED_RECT locked; DWORD value;
    check(IDirect3DDevice8_SetTexture(dev, 0, (IDirect3DBaseTexture8 *)map), 20);
    check(IDirect3DDevice8_Clear(dev, 0, 0, D3DCLEAR_TARGET, 0xff000000, 0, 0), 21);
    check(IDirect3DDevice8_BeginScene(dev), 22);
    check(IDirect3DDevice8_DrawIndexedPrimitive(dev, D3DPT_TRIANGLELIST, 0, 4, 0, 2), 23);
    check(IDirect3DDevice8_EndScene(dev), 24);
    check(IDirect3DDevice8_CopyRects(dev, target, 0, 0, copy, 0), 25);
    check(IDirect3DSurface8_LockRect(copy, &locked, 0, D3DLOCK_READONLY), 26);
    value = ((DWORD *)((char *)locked.pBits + 32 * locked.Pitch))[32] & 0xffffff;
    IDirect3DSurface8_UnlockRect(copy);
    return value;
}
static void pictures(IDirect3DDevice8 *dev, IDirect3DSurface8 *target, IDirect3DSurface8 *copy, const char *processing)
{
    static const struct corner corners[4] = {
        {0, 0, .5f, 1, 0, 0}, {64, 0, .5f, 1, 1, 0}, {0, 64, .5f, 1, 0, 1}, {64, 64, .5f, 1, 1, 1}};
    static const WORD order[6] = {0, 1, 2, 2, 1, 3};
    static const struct { DWORD value; const char *name; } filters[] = {
        {D3DTEXF_NONE, "none"}, {D3DTEXF_POINT, "point"}, {D3DTEXF_LINEAR, "linear"}};
    IDirect3DTexture8 *maps[Textures], *system, *loaded, *levels; IDirect3DVertexBuffer8 *vertices; IDirect3DIndexBuffer8 *indices;
    BYTE *bytes;
    check(IDirect3DDevice8_CreateVertexBuffer(dev, sizeof corners, D3DUSAGE_WRITEONLY, D3DFVF_XYZRHW | D3DFVF_TEX1, D3DPOOL_MANAGED, &vertices), 30);
    check(IDirect3DVertexBuffer8_Lock(vertices, 0, 0, &bytes, 0), 31);
    memcpy(bytes, corners, sizeof corners);
    IDirect3DVertexBuffer8_Unlock(vertices);
    check(IDirect3DDevice8_CreateIndexBuffer(dev, sizeof order, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &indices), 32);
    check(IDirect3DIndexBuffer8_Lock(indices, 0, 0, &bytes, 0), 33);
    memcpy(bytes, order, sizeof order);
    IDirect3DIndexBuffer8_Unlock(indices);
    for (unsigned i = 0; i < Textures; ++i)
    {
        check(IDirect3DDevice8_CreateTexture(dev, 64, 64, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &maps[i]), 34);
        fill(maps[i], 64, 1, colour(i), 0);
    }
    check(IDirect3DDevice8_CreateTexture(dev, 64, 64, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &system), 35);
    check(IDirect3DDevice8_CreateTexture(dev, 64, 64, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &loaded), 36);
    fill(system, 64, 1, 0xff4080c0, 0);
    check(IDirect3DDevice8_UpdateTexture(dev, (IDirect3DBaseTexture8 *)system, (IDirect3DBaseTexture8 *)loaded), 37);
    /* Twice as large as it is drawn: the second level is the one to show. */
    check(IDirect3DDevice8_CreateTexture(dev, 128, 128, 2, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &levels), 38);
    fill(levels, 128, 2, 0xffff0000, 0xff00ff00);
    IDirect3DDevice8_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice8_SetRenderState(dev, D3DRS_LIGHTING, FALSE);
    IDirect3DDevice8_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    check(IDirect3DDevice8_SetVertexShader(dev, D3DFVF_XYZRHW | D3DFVF_TEX1), 40);
    check(IDirect3DDevice8_SetStreamSource(dev, 0, vertices, sizeof corners[0]), 41);
    check(IDirect3DDevice8_SetIndices(dev, indices, 0), 42);
    for (unsigned i = 0; i < Textures; ++i)
        line("%s texture %u %06x %06x", processing, i, drawn(dev, target, copy, maps[i]), colour(i) & 0xffffff);
    line("%s loaded %06x 4080c0", processing, drawn(dev, target, copy, loaded));
    for (unsigned i = 0; i < 3; ++i)
    {
        IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_MIPFILTER, filters[i].value);
        line("%s mip %s %06x %s", processing, filters[i].name, drawn(dev, target, copy, levels), i ? "00ff00" : "ff0000");
    }
    IDirect3DDevice8_SetTexture(dev, 0, 0);
    IDirect3DDevice8_SetStreamSource(dev, 0, 0, 0);
    IDirect3DDevice8_SetIndices(dev, 0, 0);
    for (unsigned i = 0; i < Textures; ++i) IDirect3DTexture8_Release(maps[i]);
    IDirect3DTexture8_Release(system); IDirect3DTexture8_Release(loaded); IDirect3DTexture8_Release(levels);
    IDirect3DVertexBuffer8_Release(vertices); IDirect3DIndexBuffer8_Release(indices);
}
void mainCRTStartup(void)
{
    D3DPRESENT_PARAMETERS present = {0}; IDirect3D8 *d3d; IDirect3DDevice8 *dev; IDirect3DSurface8 *target, *copy; D3DDISPLAYMODE mode;
    IDirect3D8 *(WINAPI *create)(UINT);
    const HWND window = CreateWindowExA(0, "STATIC", "eight", WS_POPUP | WS_VISIBLE, 0, 0, 64, 64, 0, 0, 0, 0);
    report = CreateFileA("C:\\EIGHT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    create = (void *)GetProcAddress(LoadLibraryA("D3D8.DLL"), "Direct3DCreate8");
    /* The SDK number of DirectX 8.1, then that of 8.0. */
    if (!create || (!(d3d = create(220)) && !(d3d = create(120)))) { line("DirectX 8 missing"); ExitProcess(3); }
    check(IDirect3D8_GetAdapterDisplayMode(d3d, 0, &mode), 4);
    present.Windowed = TRUE; present.SwapEffect = D3DSWAPEFFECT_DISCARD; present.BackBufferFormat = mode.Format;
    present.BackBufferWidth = present.BackBufferHeight = 64; present.hDeviceWindow = window;
    for (unsigned hardware = 0; hardware < 2; ++hardware)
    {
        check(IDirect3D8_CreateDevice(d3d, 0, D3DDEVTYPE_HAL, window, hardware ? D3DCREATE_HARDWARE_VERTEXPROCESSING : D3DCREATE_SOFTWARE_VERTEXPROCESSING, &present, &dev), 1);
        check(IDirect3DDevice8_CreateRenderTarget(dev, 64, 64, D3DFMT_A8R8G8B8, 0, FALSE, &target), 2);
        check(IDirect3DDevice8_CreateImageSurface(dev, 64, 64, D3DFMT_A8R8G8B8, &copy), 3);
        check(IDirect3DDevice8_SetRenderTarget(dev, target, 0), 5);
        pictures(dev, target, copy, hardware ? "hardware" : "software");
        IDirect3DSurface8_Release(copy); IDirect3DSurface8_Release(target); IDirect3DDevice8_Release(dev);
    }
    line("end");
    CloseHandle(report); ExitProcess(0);
}
