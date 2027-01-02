/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The texture states that are render states for a device of DirectX 5
   (filters, addresses, the mip bias): the same picture, a texture with mip
   levels drawn larger and smaller, from a device of DirectX 5, from one of
   DirectX 6 with the same render states, and from one of DirectX 6 with the
   states of texture stage 0 that say the same. A line for every case: how
   many pixels of the first two are different from the third, and a sum over
   the third. */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
int _fltused = 1;
void *memset(void *p, int c, unsigned n) { for (char *q = p; n--;) *q++ = (char)c; return p; }
void *memcpy(void *p, const void *s, unsigned n) { char *q = p; const char *r = s; while (n--) *q++ = *r++; return p; }
enum { Size = 64 };
static HANDLE report;
static void line(const char *format, ...)
{
    char text[200]; DWORD n; va_list list;
    va_start(list, format); wvsprintfA(text, format, list); va_end(list);
    lstrcatA(text, "\r\n"); WriteFile(report, text, lstrlenA(text), &n, 0);
}
static void check(HRESULT hr, int step) { if (FAILED(hr)) { line("step %d failed %08x", step, hr); ExitProcess(step); } }
static IDirectDraw4 *dd;
static IDirectDrawSurface4 *make(DWORD caps, int size, BOOL texture, int step)
{
    DDSURFACEDESC2 desc = {0}; IDirectDrawSurface4 *surface;
    desc.dwSize = sizeof desc; desc.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS | DDSD_PIXELFORMAT;
    desc.dwWidth = desc.dwHeight = size; desc.ddsCaps.dwCaps = caps | DDSCAPS_VIDEOMEMORY;
    desc.ddpfPixelFormat.dwSize = sizeof desc.ddpfPixelFormat; desc.ddpfPixelFormat.dwFlags = DDPF_RGB;
    desc.ddpfPixelFormat.dwRGBBitCount = 32; desc.ddpfPixelFormat.dwRBitMask = 0xff0000;
    desc.ddpfPixelFormat.dwGBitMask = 0xff00; desc.ddpfPixelFormat.dwBBitMask = 0xff;
    if (texture) { desc.dwFlags |= DDSD_MIPMAPCOUNT; desc.dwMipMapCount = 4; }
    check(IDirectDraw4_CreateSurface(dd, &desc, &surface, 0), step);
    return surface;
}
/* A checker in cells of four, two, one and one texel, every level with its
   own two colours. */
static void fill(IDirectDrawSurface4 *level, int step)
{
    static const DWORD colors[4][2] = {{0xff0000, 0x00ff00}, {0x0000ff, 0xffffff}, {0xffff00, 0x404040}, {0x00ffff, 0x800000}};
    DDSCAPS2 next = {0}; next.dwCaps = DDSCAPS_TEXTURE | DDSCAPS_MIPMAP;
    for (int n = 0; n < 4; ++n)
    {
        DDSURFACEDESC2 desc = {0}; IDirectDrawSurface4 *smaller; desc.dwSize = sizeof desc;
        check(IDirectDrawSurface4_Lock(level, 0, &desc, DDLOCK_WAIT, 0), step);
        for (unsigned y = 0; y < desc.dwHeight; ++y)
            for (unsigned x = 0; x < desc.dwWidth; ++x)
                ((DWORD *)((char *)desc.lpSurface + y * desc.lPitch))[x] = colors[n][((x ^ y) & (n < 3 ? 4 >> n : 1)) != 0];
        check(IDirectDrawSurface4_Unlock(level, 0), step + 1);
        if (n == 3) return;
        check(IDirectDrawSurface4_GetAttachedSurface(level, &next, &smaller), step + 2);
        level = smaller;
    }
}
static DWORD pictures[3][Size][Size];
static void take(IDirectDrawSurface4 *target, int which)
{
    DDSURFACEDESC2 desc = {0}; desc.dwSize = sizeof desc;
    check(IDirectDrawSurface4_Lock(target, 0, &desc, DDLOCK_WAIT, 0), 90);
    for (int y = 0; y < Size; ++y)
        for (int x = 0; x < Size; ++x)
            pictures[which][y][x] = ((DWORD *)((char *)desc.lpSurface + y * desc.lPitch))[x] & 0xffffff;
    IDirectDrawSurface4_Unlock(target, 0);
}
static void corners(D3DTLVERTEX *v, float texels)
{
    static const float at[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; ++i)
    {
        v[i].sx = at[i][0] * Size; v[i].sy = at[i][1] * Size; v[i].sz = 0.5f; v[i].rhw = 1;
        v[i].color = 0xffffffff; v[i].specular = 0;
        v[i].tu = at[i][0] * texels - 0.2f; v[i].tv = at[i][1] * texels - 0.2f;
    }
}
/* A case: the old states, and what they are for the stage. */
struct Case { const char *name; float texels; DWORD old[2][2], stage[3][2]; };
#define MIN_FILTER(name, value, min, mip) \
    {name, 5, {{D3DRENDERSTATE_TEXTUREMIN, value}}, {{D3DTSS_MINFILTER, min}, {D3DTSS_MIPFILTER, mip}}}
static const struct Case cases[] = {
    {"plain", 1.4f, {{0}}, {{0}}},
    {"mag-nearest", 0.5f, {{D3DRENDERSTATE_TEXTUREMAG, D3DFILTER_NEAREST}}, {{D3DTSS_MAGFILTER, D3DTFG_POINT}}},
    {"mag-linear", 0.5f, {{D3DRENDERSTATE_TEXTUREMAG, D3DFILTER_LINEAR}}, {{D3DTSS_MAGFILTER, D3DTFG_LINEAR}}},
    MIN_FILTER("min-nearest", D3DFILTER_NEAREST, D3DTFN_POINT, D3DTFP_NONE),
    MIN_FILTER("min-linear", D3DFILTER_LINEAR, D3DTFN_LINEAR, D3DTFP_NONE),
    MIN_FILTER("min-mipnearest", D3DFILTER_MIPNEAREST, D3DTFN_POINT, D3DTFP_POINT),
    MIN_FILTER("min-miplinear", D3DFILTER_MIPLINEAR, D3DTFN_LINEAR, D3DTFP_POINT),
    MIN_FILTER("min-linearmipnearest", D3DFILTER_LINEARMIPNEAREST, D3DTFN_POINT, D3DTFP_LINEAR),
    MIN_FILTER("min-linearmiplinear", D3DFILTER_LINEARMIPLINEAR, D3DTFN_LINEAR, D3DTFP_LINEAR),
    {"address-clamp", 1.4f, {{D3DRENDERSTATE_TEXTUREADDRESS, D3DTADDRESS_CLAMP}}, {{D3DTSS_ADDRESS, D3DTADDRESS_CLAMP}}},
    {"address-mirror", 1.4f, {{D3DRENDERSTATE_TEXTUREADDRESS, D3DTADDRESS_MIRROR}}, {{D3DTSS_ADDRESS, D3DTADDRESS_MIRROR}}},
    {"address-u-clamp", 1.4f, {{D3DRENDERSTATE_TEXTUREADDRESSU, D3DTADDRESS_CLAMP}}, {{D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP}}},
    {"address-v-clamp", 1.4f, {{D3DRENDERSTATE_TEXTUREADDRESSV, D3DTADDRESS_CLAMP}}, {{D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP}}},
    {"bias", 1, {{D3DRENDERSTATE_TEXTUREMIN, D3DFILTER_MIPNEAREST}, {D3DRENDERSTATE_MIPMAPLODBIAS, 0x40000000}},
     {{D3DTSS_MINFILTER, D3DTFN_POINT}, {D3DTSS_MIPFILTER, D3DTFP_POINT}, {D3DTSS_MIPMAPLODBIAS, 0x40000000}}},
    /* Every state back: the first case once more. */
    {"back", 1.4f, {{0}}, {{0}}},
};
static const DWORD stage_defaults[][2] = {
    {D3DTSS_MAGFILTER, D3DTFG_POINT}, {D3DTSS_MINFILTER, D3DTFN_POINT}, {D3DTSS_MIPFILTER, D3DTFP_NONE},
    {D3DTSS_ADDRESS, D3DTADDRESS_WRAP}, {D3DTSS_ADDRESSU, D3DTADDRESS_WRAP}, {D3DTSS_ADDRESSV, D3DTADDRESS_WRAP},
    {D3DTSS_MIPMAPLODBIAS, 0},
};
/* The first six belong to the texture. */
enum { TextureDefaults = 6 };
static const DWORD defaults[][2] = {
    {D3DRENDERSTATE_TEXTUREMAG, D3DFILTER_NEAREST}, {D3DRENDERSTATE_TEXTUREMIN, D3DFILTER_NEAREST},
    {D3DRENDERSTATE_TEXTUREADDRESS, D3DTADDRESS_WRAP}, {D3DRENDERSTATE_TEXTUREADDRESSU, D3DTADDRESS_WRAP},
    {D3DRENDERSTATE_TEXTUREADDRESSV, D3DTADDRESS_WRAP}, {D3DRENDERSTATE_MIPMAPLODBIAS, 0},
    {D3DRENDERSTATE_ZENABLE, FALSE}, {D3DRENDERSTATE_CULLMODE, D3DCULL_NONE},
    {D3DRENDERSTATE_TEXTUREMAPBLEND, D3DTBLEND_MODULATE}, {D3DRENDERSTATE_TEXTUREPERSPECTIVE, TRUE},
    {D3DRENDERSTATE_DITHERENABLE, FALSE},
};
#define COUNT(a) (sizeof(a) / sizeof *(a))
void mainCRTStartup(void)
{
    IDirectDraw *base; IDirect3D2 *d3d2; IDirect3D3 *d3d3; IDirect3DDevice2 *dev2; IDirect3DDevice3 *dev3[3];
    IDirectDrawSurface4 *target[3], *texture[3]; IDirectDrawSurface *old; IDirect3DTexture2 *tex[3];
    IDirect3DViewport2 *view2; IDirect3DViewport3 *view3; D3DTEXTUREHANDLE handle; D3DVIEWPORT2 view = {0};
    DEVMODEA mode = {0};
    report = CreateFileA("C:\\STATES.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    mode.dmSize = sizeof mode; mode.dmFields = DM_BITSPERPEL; mode.dmBitsPerPel = 32;
    ChangeDisplaySettingsA(&mode, 0);
    check(DirectDrawCreate(0, &base, 0), 1);
    check(IDirectDraw_QueryInterface(base, &IID_IDirectDraw4, (void **)&dd), 2);
    check(IDirectDraw4_SetCooperativeLevel(dd, 0, DDSCL_NORMAL), 3);
    check(IDirectDraw4_QueryInterface(dd, &IID_IDirect3D2, (void **)&d3d2), 4);
    check(IDirectDraw4_QueryInterface(dd, &IID_IDirect3D3, (void **)&d3d3), 5);
    view.dwSize = sizeof view; view.dwWidth = view.dwHeight = Size; view.dvClipX = -1; view.dvClipY = 1;
    view.dvClipWidth = view.dvClipHeight = 2; view.dvMaxZ = 1;
    for (int i = 0; i < 3; ++i)
    {
        target[i] = make(DDSCAPS_OFFSCREENPLAIN | DDSCAPS_3DDEVICE, Size, FALSE, 10);
        texture[i] = make(DDSCAPS_TEXTURE | DDSCAPS_MIPMAP | DDSCAPS_COMPLEX, 32, TRUE, 11);
        fill(texture[i], 12);
        check(IDirectDrawSurface4_QueryInterface(texture[i], &IID_IDirect3DTexture2, (void **)&tex[i]), 15);
        if (!i) continue;
        check(IDirect3D3_CreateDevice(d3d3, &IID_IDirect3DHALDevice, target[i], &dev3[i], 0), 16);
        check(IDirect3D3_CreateViewport(d3d3, &view3, 0), 17);
        check(IDirect3DDevice3_AddViewport(dev3[i], view3), 18);
        check(IDirect3DViewport3_SetViewport2(view3, &view), 19);
        check(IDirect3DDevice3_SetCurrentViewport(dev3[i], view3), 20);
    }
    check(IDirectDrawSurface4_QueryInterface(target[0], &IID_IDirectDrawSurface, (void **)&old), 21);
    check(IDirect3D2_CreateDevice(d3d2, &IID_IDirect3DHALDevice, old, &dev2), 22);
    check(IDirect3D2_CreateViewport(d3d2, &view2, 0), 23);
    check(IDirect3DDevice2_AddViewport(dev2, view2), 24);
    check(IDirect3DViewport2_SetViewport2(view2, &view), 25);
    check(IDirect3DDevice2_SetCurrentViewport(dev2, view2), 26);
    check(IDirect3DTexture2_GetHandle(tex[0], dev2, &handle), 27);
    for (unsigned n = 0; n < COUNT(cases); ++n)
    {
        const struct Case *c = &cases[n]; D3DTLVERTEX v[4]; DWORD sum = 2166136261u; int different[2] = {0, 0};
        corners(v, c->texels);
        for (int i = 0; i < 3; ++i)
        {
            DDBLTFX clear = {0}; clear.dwSize = sizeof clear;
            check(IDirectDrawSurface4_Blt(target[i], 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, &clear), 40);
        }
        check(IDirect3DDevice2_BeginScene(dev2), 41);
        for (unsigned i = 0; i < COUNT(defaults); ++i) check(IDirect3DDevice2_SetRenderState(dev2, defaults[i][0], defaults[i][1]), 42);
        check(IDirect3DDevice2_SetRenderState(dev2, D3DRENDERSTATE_TEXTUREHANDLE, handle), 43);
        for (unsigned i = 0; i < COUNT(c->old); ++i)
            if (c->old[i][0]) check(IDirect3DDevice2_SetRenderState(dev2, c->old[i][0], c->old[i][1]), 44);
        check(IDirect3DDevice2_DrawPrimitive(dev2, D3DPT_TRIANGLEFAN, D3DVT_TLVERTEX, v, 4, 0), 45);
        check(IDirect3DDevice2_EndScene(dev2), 46);
        for (int d = 1; d < 3; ++d)
        {
            check(IDirect3DDevice3_BeginScene(dev3[d]), 51);
            for (unsigned i = d == 1 ? 0 : TextureDefaults; i < COUNT(defaults); ++i)
                check(IDirect3DDevice3_SetRenderState(dev3[d], defaults[i][0], defaults[i][1]), 52);
            check(IDirect3DDevice3_SetTexture(dev3[d], 0, tex[d]), 53);
            if (d == 1)
                for (unsigned i = 0; i < COUNT(c->old); ++i)
                    { if (c->old[i][0]) check(IDirect3DDevice3_SetRenderState(dev3[d], c->old[i][0], c->old[i][1]), 54); }
            else
            {
                for (unsigned i = 0; i < COUNT(stage_defaults); ++i)
                    check(IDirect3DDevice3_SetTextureStageState(dev3[d], 0, stage_defaults[i][0], stage_defaults[i][1]), 55);
                for (unsigned i = 0; i < COUNT(c->stage); ++i)
                    if (c->stage[i][0]) check(IDirect3DDevice3_SetTextureStageState(dev3[d], 0, c->stage[i][0], c->stage[i][1]), 56);
            }
            check(IDirect3DDevice3_DrawPrimitive(dev3[d], D3DPT_TRIANGLEFAN, D3DFVF_TLVERTEX, v, 4, 0), 57);
            check(IDirect3DDevice3_EndScene(dev3[d]), 58);
        }
        for (int i = 0; i < 3; ++i) take(target[i], i);
        for (int y = 0; y < Size; ++y)
            for (int x = 0; x < Size; ++x)
            {
                different[0] += pictures[0][y][x] != pictures[2][y][x];
                different[1] += pictures[1][y][x] != pictures[2][y][x];
                sum = (sum ^ pictures[2][y][x]) * 16777619;
            }
        line("%s directx5 %d directx6 %d sum %08x", c->name, different[0], different[1], sum);
    }
    line("end");
    CloseHandle(report); ExitProcess(0);
}
