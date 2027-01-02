/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Turned fonts without a TrueType name (tools/test_turned_font_host.py):
 * each is created with an escapement of 90 or 270 degrees, and C:\TURNED.TXT
 * gets whether it exists, its face, and whether a word drawn with it is
 * higher than wide.
 */
#include <windows.h>
void *memset(void *p, int c, unsigned n) { unsigned char *q = p; while (n--) *q++ = (unsigned char)c; return p; }
static HANDLE out;
static void put(const char *text) { DWORD n; WriteFile(out, text, lstrlenA(text), &n, 0); WriteFile(out, "\r\n", 2, &n, 0); }
static void look(const char *name, int family, int escapement)
{
    char face[40] = "", line[200];
    LOGFONTA l;
    HFONT font;
    int left = 200, top = 200, right = -1, bottom = -1;
    memset(&l, 0, sizeof l);
    l.lfHeight = -11;
    l.lfWeight = 400;
    l.lfEscapement = l.lfOrientation = escapement;
    l.lfOutPrecision = OUT_TT_ONLY_PRECIS;
    l.lfClipPrecision = CLIP_LH_ANGLES;
    l.lfPitchAndFamily = (BYTE)family;
    lstrcpyA(l.lfFaceName, name);
    font = CreateFontIndirectA(&l);
    if (font)
    {
        HDC screen = GetDC(0), dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, 200, 200);
        SelectObject(dc, bitmap);
        PatBlt(dc, 0, 0, 200, 200, WHITENESS);
        SelectObject(dc, font);
        GetTextFaceA(dc, sizeof face, face);
        TextOutA(dc, 100, 100, "Turned text", 11);
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 200; ++x)
                if (GetPixel(dc, x, y) != 0xffffff)
                {
                    if (x < left) left = x;
                    if (x > right) right = x;
                    if (y < top) top = y;
                    if (y > bottom) bottom = y;
                }
        DeleteDC(dc);
        ReleaseDC(0, screen);
    }
    wsprintfA(line, "[%s] family=%02x escapement=%d: font=%d face=%s upright=%d", name, family, escapement, font != 0, face,
              right >= left && bottom - top > 2 * (right - left));
    put(line);
}
void mainCRTStartup(void)
{
    out = CreateFileA("C:\\TURNED.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    look("Arial", FF_SWISS, 900);
    look("", FF_SWISS, 900);
    look("", FF_SWISS, 2700);
    look("", 0, 900);
    look("", FF_ROMAN, 900);
    look("", FF_MODERN | FIXED_PITCH, 900);
    look("MS Sans Serif", FF_SWISS, 900);
    look("No such face", FF_ROMAN, 2700);
    put("DONE");
    ExitProcess(0);
}
