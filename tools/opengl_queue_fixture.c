/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Guest side of tools/test_opengl_queue_host.py.

   A game of the time hands every corner of its surfaces over in calls of their
   own. Most of them wait in a queue and cross to the host together. This
   program uses each of these functions, also with pointers to values it
   changes right after the call, asks for state in between, and writes a sum of
   every picture; the last picture is a gradient on the screen. */
#include <windows.h>
#include <GL/gl.h>
int _fltused = 1;
void *memset(void *at, int value, size_t bytes)
{
    volatile char *p = at;
    while (bytes--) *p++ = (char)value;
    return at;
}
typedef void (APIENTRY *Texture)(GLenum);
typedef void (APIENTRY *Coord1)(GLenum, GLfloat);
typedef void (APIENTRY *Coord2)(GLenum, GLfloat, GLfloat);
typedef void (APIENTRY *Coord3)(GLenum, GLfloat, GLfloat, GLfloat);
#define SIDE 128
static HANDLE file;
static char line[512];
static unsigned pixels[SIDE * SIDE], image[16 * 16];
static void end(void)
{
    DWORD done;
    lstrcatA(line, "\r\n");
    WriteFile(file, line, lstrlenA(line), &done, 0);
}
/* The picture as it is now, what the errors were and where the state stands. */
static void picture(const char *name)
{
    unsigned sum = 2166136261u, lit = 0;
    GLfloat color[4], normal[3], coord[4], matrix[16];
    GLint depth = -1, attributes = -1;
    int i;
    glGetFloatv(GL_CURRENT_COLOR, color);
    glGetFloatv(GL_CURRENT_NORMAL, normal);
    glGetFloatv(GL_CURRENT_TEXTURE_COORDS, coord);
    glGetFloatv(GL_MODELVIEW_MATRIX, matrix);
    glGetIntegerv(GL_MODELVIEW_STACK_DEPTH, &depth);
    glGetIntegerv(GL_ATTRIB_STACK_DEPTH, &attributes);
    glReadPixels(0, 0, SIDE, SIDE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (i = 0; i < SIDE * SIDE; ++i)
    {
        sum = (sum ^ (pixels[i] & 0xffffff)) * 16777619u;
        lit += (pixels[i] & 0xffffff) != 0;
    }
    wsprintfA(line, "%s sum %08x lit %u error %x color %d %d %d %d normal %d %d %d coord %d %d %d %d at %d %d stacks %d %d", name, sum, lit,
              glGetError(), (int)(color[0] * 1000), (int)(color[1] * 1000), (int)(color[2] * 1000), (int)(color[3] * 1000),
              (int)(normal[0] * 1000), (int)(normal[1] * 1000), (int)(normal[2] * 1000),
              (int)(coord[0] * 1000), (int)(coord[1] * 1000), (int)(coord[2] * 1000), (int)(coord[3] * 1000),
              (int)(matrix[12] * 1000), (int)(matrix[13] * 1000), depth, attributes);
    end();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
#define SPOIL(a) do { volatile char *spoil = (volatile char *)(a); int n = sizeof(a); while (n--) *spoil++ = 0x55; } while (0)
static void corners(int kind)
{
    static const float at[4][2] = {{-0.9f, -0.9f}, {0.9f, -0.9f}, {0.9f, 0.9f}, {-0.9f, 0.9f}};
    int i;
    for (i = 0; i < 4; ++i)
    {
        const float x = at[i][0], y = at[i][1];
        const int ix = x > 0 ? 1 : -1, iy = y > 0 ? 1 : -1;
        switch (kind)
        {
        case 0: { GLfloat c[4], v[4]; c[0] = x > 0; c[1] = y > 0; c[2] = 0.5f; c[3] = 1; v[0] = x; v[1] = y; v[2] = 0; v[3] = 1;
                  glColor4fv(c); SPOIL(c); glVertex4fv(v); SPOIL(v); break; }
        case 1: { GLfloat c[3], v[3]; c[0] = y > 0; c[1] = 0.25f; c[2] = x > 0; v[0] = x; v[1] = y; v[2] = 0.25f;
                  glColor3fv(c); SPOIL(c); glVertex3fv(v); SPOIL(v); break; }
        case 2: { GLubyte c[4]; GLfloat v[2]; c[0] = 200; c[1] = (GLubyte)(i * 60); c[2] = (GLubyte)(255 - i * 60); c[3] = 255; v[0] = x; v[1] = y;
                  glColor4ubv(c); SPOIL(c); glVertex2fv(v); SPOIL(v); break; }
        case 3: { GLint c[4], v[4]; c[0] = 0x7fffffff; c[1] = i * 0x20000000; c[2] = 0; c[3] = 0x7fffffff; v[0] = ix; v[1] = iy; v[2] = 0; v[3] = 1;
                  glColor4iv(c); SPOIL(c); glVertex4iv(v); SPOIL(v); break; }
        case 4: { GLint c[3], v[3]; c[0] = i * 0x20000000; c[1] = 0x7fffffff; c[2] = 0x40000000; v[0] = ix; v[1] = iy; v[2] = 0;
                  glColor3iv(c); SPOIL(c); glVertex3iv(v); SPOIL(v); break; }
        case 5: { GLuint c[4]; GLint v[2]; c[0] = 0xffffffffu; c[1] = i * 0x40000000u; c[2] = 0x80000000u; c[3] = 0xffffffffu; v[0] = ix; v[1] = iy;
                  glColor4uiv(c); glColor3uiv(c); SPOIL(c); glVertex2iv(v); SPOIL(v); break; }
        case 6: { GLdouble v[2]; v[0] = x; v[1] = y; glColor3us(0xffff, (GLushort)(i * 0x4000), 0); glVertex2dv(v); SPOIL(v); break; }
        case 7: glColor4us(0, 0xffff, (GLushort)(i * 0x4000), 0xffff); glVertex2d(x, y); break;
        case 8: glColor3b((GLbyte)(i * 40), 127, 30); glVertex2s((GLshort)ix, (GLshort)iy); break;
        case 9: glColor4b(127, 10, (GLbyte)(i * 40), 127); glVertex3s((GLshort)ix, (GLshort)iy, 0); break;
        case 10: glColor3s((GLshort)(i * 0x2000), 0, 0x7fff); glVertex4s((GLshort)ix, (GLshort)iy, 0, 1); break;
        case 11: glColor4s(0x7fff, (GLshort)(i * 0x2000), 0, 0x7fff); glVertex2i(ix, iy); break;
        case 12: glColor3i(0x7fffffff, 0, i * 0x20000000); glVertex3i(ix, iy, 0); break;
        case 13: glColor4i(0, i * 0x20000000, 0x7fffffff, 0x7fffffff); glVertex4i(ix, iy, 0, 1); break;
        case 14: glColor3ui(i * 0x40000000u, 0xffffffffu, 0); glVertex2f(x, y); break;
        case 15: glColor4ui(0xffffffffu, 0, i * 0x40000000u, 0xffffffffu); glVertex3f(x, y, 0); break;
        case 16: glColor3ub((GLubyte)(i * 80), 90, 200); glVertex4f(x, y, 0, 1); break;
        default: glColor4ub(90, (GLubyte)(i * 80), 200, 255); glVertex2f(x, y); break;
        }
    }
}
static void textured(int kind)
{
    int i;
    for (i = 0; i < 4; ++i)
    {
        const int s = i == 1 || i == 2, t = i >= 2;
        switch (kind)
        {
        case 0: { GLfloat c[4]; c[0] = (float)s; c[1] = (float)t; c[2] = 0; c[3] = 1; glTexCoord2fv(c); SPOIL(c); break; }
        case 1: { GLfloat c[4]; c[0] = 2.0f * s; c[1] = 2.0f * t; c[2] = 0; c[3] = 2; glTexCoord4fv(c); SPOIL(c); break; }
        case 2: { GLfloat c[3]; c[0] = 0.5f * s; c[1] = 0.5f * t; c[2] = 0; glTexCoord3fv(c); SPOIL(c); break; }
        case 3: { GLfloat c[1]; c[0] = (float)s; glTexCoord1fv(c); SPOIL(c); break; }
        case 4: { GLint c[2]; c[0] = s; c[1] = t; glTexCoord2iv(c); SPOIL(c); break; }
        case 5: { GLint c[1]; c[0] = s; glTexCoord1iv(c); SPOIL(c); break; }
        case 6: { GLdouble c[2]; c[0] = 3.0 * s; c[1] = 2.0 * t; glTexCoord2dv(c); SPOIL(c); break; }
        case 7: { GLdouble c[1]; c[0] = s; glTexCoord1dv(c); SPOIL(c); break; }
        case 8: glTexCoord1d(s); break;
        case 9: glTexCoord1f((float)s); break;
        case 10: glTexCoord1i(s); break;
        case 11: glTexCoord1s((GLshort)s); break;
        case 12: glTexCoord2d(s, t); break;
        case 13: glTexCoord2f((float)s, 1.5f * t); break;
        case 14: glTexCoord2i(t, s); break;
        case 15: glTexCoord2s((GLshort)s, (GLshort)t); break;
        case 16: glTexCoord3f((float)s, (float)t, 0); break;
        case 17: glTexCoord3i(s, t, 0); break;
        case 18: glTexCoord3s((GLshort)s, (GLshort)t, 0); break;
        case 19: glTexCoord4f((float)s, (float)t, 0, 2); break;
        case 20: glTexCoord4i(s, t, 0, 1); break;
        default: glTexCoord4s((GLshort)s, (GLshort)t, 0, 2); break;
        }
        glVertex2f(s ? 0.8f : -0.8f, t ? 0.8f : -0.8f);
    }
}
void mainCRTStartup(void)
{
    WNDCLASSA c;
    PIXELFORMATDESCRIPTOR p;
    HWND window;
    HDC dc;
    HGLRC gl;
    GLuint texture, list;
    Texture active;
    Coord1 coord1;
    Coord2 coord2;
    Coord3 coord3;
    char name[32];
    int i, n, x, y;
#ifdef DEPTH
    DEVMODEA mode;
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 640;
    mode.dmPelsHeight = 480;
    mode.dmBitsPerPel = DEPTH;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    ChangeDisplaySettingsA(&mode, CDS_FULLSCREEN);
#endif
    file = CreateFileA("C:\\GLQUEUE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    ZeroMemory(&c, sizeof c);
    c.style = CS_OWNDC;
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "GLQUEUE";
    RegisterClassA(&c);
    window = CreateWindowExA(WS_EX_TOPMOST, "GLQUEUE", "GLQUEUE", WS_POPUP | WS_VISIBLE, 0, 0, SIDE, SIDE, 0, 0, c.hInstance, 0);
    dc = GetDC(window);
    ZeroMemory(&p, sizeof p);
    p.nSize = sizeof p;
    p.nVersion = 1;
    p.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    p.cColorBits = DEPTH;
    p.cDepthBits = 24;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p);
    gl = wglCreateContext(dc);
    wglMakeCurrent(dc, gl);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    for (i = 0; i < 18; ++i)
    {
        glBegin(i & 1 ? GL_QUADS : GL_TRIANGLE_FAN);
        corners(i);
        glEnd();
        wsprintfA(name, "corners-%d", i);
        picture(name);
    }

    for (i = 0; i < 256; ++i) image[i] = 0xff000000u | (i * 0x10) << 16 | ((i & 15) * 0x11) << 8 | ((i ^ i >> 4) & 1 ? 0xf0 : 0x20);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, 4, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glEnable(GL_TEXTURE_2D);
    glColor4ub(255, 255, 255, 255);
    for (i = 0; i < 22; ++i)
    {
        glTexCoord4f(0, 0, 0, 1);
        glBegin(GL_POLYGON);
        textured(i);
        glEnd();
        wsprintfA(name, "texture-%d", i);
        picture(name);
    }

    /* Two textures: the functions of an extension stand in the queue too. */
    active = (Texture)wglGetProcAddress("glActiveTextureARB");
    coord1 = (Coord1)wglGetProcAddress("glMultiTexCoord1fARB");
    coord2 = (Coord2)wglGetProcAddress("glMultiTexCoord2fARB");
    coord3 = (Coord3)wglGetProcAddress("glMultiTexCoord3fARB");
    if (active && coord1 && coord2 && coord3)
    {
        active(0x84c1);
        glBindTexture(GL_TEXTURE_2D, texture);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        for (n = 0; n < 3; ++n)
        {
            glBegin(GL_QUADS);
            for (i = 0; i < 4; ++i)
            {
                const float s = (float)(i == 1 || i == 2), t = (float)(i >= 2);
                coord2(0x84c0, s, t);
                if (n == 0) coord1(0x84c1, 2 * s);
                else if (n == 1) coord2(0x84c1, t, 2 * s);
                else coord3(0x84c1, 3 * s, t, 0);
                glVertex2f(1.8f * s - 0.9f, 1.8f * t - 0.9f);
            }
            glEnd();
            wsprintfA(name, "units-%d", n);
            picture(name);
        }
        glDisable(GL_TEXTURE_2D);
        active(0x84c0);
    }
    glDisable(GL_TEXTURE_2D);

    /* Matrices, attributes and a display list between the corners. */
    list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    glPushMatrix();
    glScalef(0.4f, 0.4f, 1);
    glBegin(GL_QUADS);
    corners(2);
    glEnd();
    glPopMatrix();
    glEndList();
    for (i = 0; i < 5; ++i)
    {
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glPushMatrix();
        glTranslatef(i * 0.3f - 0.6f, 0.2f * i - 0.4f, -0.1f * i);
        glRotatef(i * 20.0f, 0, 0, 1);
        glEnable(GL_DEPTH_TEST);
        glCallList(list);
        if (i & 1) { glPopMatrix(); glPopAttrib(); }
    }
    picture("lists");
    for (i = 0; i < 4; ++i) { glPopMatrix(); glPopAttrib(); }   /* One too many: an error of its own. */
    picture("stacks");

    /* Light, fog, wide lines and points. */
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 180);
    glLighti(GL_LIGHT0, GL_LINEAR_ATTENUATION, 0);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 1);
    glLightModelf(GL_LIGHT_MODEL_LOCAL_VIEWER, 1);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 20);
    glMateriali(GL_FRONT, GL_SHININESS, 12);
    glHint(GL_FOG_HINT, GL_NICEST);
    for (n = 0; n < 6; ++n)
    {
        glBegin(GL_QUADS);
        for (i = 0; i < 4; ++i)
        {
            const float a = 0.3f * i - 0.4f;
            if (n == 0) { GLfloat v[3]; v[0] = a; v[1] = 0.2f; v[2] = 0.8f; glNormal3fv(v); SPOIL(v); }
            else if (n == 1) { GLint v[3]; v[0] = i << 28; v[1] = 0; v[2] = 0x70000000; glNormal3iv(v); SPOIL(v); }
            else if (n == 2) glNormal3f(0, a, 0.7f);
            else if (n == 3) glNormal3i(0, i << 28, 0x60000000);
            else if (n == 4) glNormal3s((GLshort)(i << 12), 0, 0x6000);
            else glNormal3b((GLbyte)(i << 4), 0, 100);
            glVertex2f(i == 1 || i == 2 ? 0.7f : -0.7f, i >= 2 ? 0.7f : -0.7f);
        }
        glEnd();
        wsprintfA(name, "light-%d", n);
        picture(name);
    }
    glDisable(GL_LIGHTING);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, -1);
    glFogf(GL_FOG_END, 1);
    glColor3f(1, 0.8f, 0.1f);
    glBegin(GL_QUADS);
    glVertex3f(-1, -1, 0.9f); glVertex3f(1, -1, 0.9f); glVertex3f(1, 1, -0.9f); glVertex3f(-1, 1, -0.9f);
    glEnd();
    picture("fog");
    glDisable(GL_FOG);
    glLineWidth(3);
    glPointSize(5);
    glBegin(GL_LINES); glVertex2f(-0.8f, -0.51f); glVertex2f(0.8f, -0.51f); glEnd();
    glBegin(GL_POINTS); glVertex2f(0.01f, 0.51f); glEnd();
    picture("lines");
    glEnable(GL_TEXTURE_2D);
    glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
    glTexGenf(GL_T, GL_TEXTURE_GEN_MODE, GL_OBJECT_LINEAR);
    glEnable(GL_TEXTURE_GEN_S);
    glEnable(GL_TEXTURE_GEN_T);
    glBegin(GL_QUADS); corners(17); glEnd();
    picture("generated");
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_TEXTURE_2D);

    /* Far more than the queue holds, without a question in between. */
    glPointSize(1);
    glBegin(GL_POINTS);
    for (i = 0; i < 4000; ++i)
    {
        GLfloat v[3];
        glColor3ub((GLubyte)i, (GLubyte)(i >> 4), 255);
        v[0] = ((i * 37) % 128 - 63.5f) / 64;
        v[1] = ((i * 11) / 128 % 128 - 63.5f) / 64;
        v[2] = 0;
        glVertex3fv(v);
    }
    glEnd();
    picture("many");
    glBegin(GL_POINTS); glBegin(GL_POINTS); glEnd(); glEnable(0x1234);
    picture("wrong");

    /* From black to a third of blue over the window, seen on the screen. */
    for (n = 0; n < 2; ++n)
    {
        if (n) glDisable(GL_DITHER);
        glBegin(GL_QUADS);
        glColor3f(0, 0, 0); glVertex2f(-1, -1);
        glColor3f(0.125f, 0.125f, 0.125f); glVertex2f(1, -1); glVertex2f(1, 1);
        glColor3f(0, 0, 0); glVertex2f(-1, 1);
        glEnd();
        SwapBuffers(dc);
        wsprintfA(line, "gradient-%d", n);
        for (x = 0; x < SIDE; x += 16)
        {
            char text[16];
            unsigned sum = 0;
            for (y = 0; y < 16; ++y)
                for (i = 0; i < 16; ++i)
                {
                    unsigned red = GetPixel(dc, x + i, 32 + y) & 255;
#if DEPTH == 16
                    /* GetPixel rounds the 32 steps upwards; the screen shows them evenly. */
                    red = (red == 255 ? 31 : red ? red / 8 - 1 : 0) * 255 / 31;
#endif
                    sum += red;
                }
            wsprintfA(text, " %d", sum * 10 / 256);
            lstrcatA(line, text);
        }
        end();
    }
    lstrcpyA(line, "end");
    end();
    CloseHandle(file);
    ExitProcess(0);
}
