/* SPDX-License-Identifier: GPL-2.0-or-later
 * The keyboard layouts of a session as a program sees them
 * (tools/test_keyboard_layouts_host.py). The command line says what to do:
 *   api      LoadKeyboardLayout, ActivateKeyboardLayout and
 *            UnloadKeyboardLayout with layouts out of the files of Windows
 *   preload  puts the French layout into HKCU\Keyboard Layout\Preload\1, as
 *            the Keyboard applet does for the default language
 *   type     opens a window, writes C:\READY.TXT and notes every character
 *            and every change of the layout until Return comes
 * The answers go to C:\LAYOUTS.TXT. */
#include <windows.h>

void *memset(void *to, int value, size_t size)
{
    volatile char *bytes = to;
    while (size--) *bytes++ = (char)value;
    return to;
}
static char text[4096];
static int at;

static void note(const char *format, ...)
{
    va_list values;
    va_start(values, format);
    at += wvsprintfA(text + at, format, values);
    va_end(values);
}
static void store(const char *path, const char *bytes, DWORD length)
{
    DWORD written;
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (file == INVALID_HANDLE_VALUE) return;
    WriteFile(file, bytes, length, &written, 0);
    CloseHandle(file);
}
static void layouts(const char *what)
{
    HKL list[16];
    char name[KL_NAMELENGTH] = "";
    int i, count = GetKeyboardLayoutList(16, list);
    GetKeyboardLayoutNameA(name);
    note("%s list", what);
    for (i = 0; i < count; ++i) note(" %08x", (UINT)(UINT_PTR)list[i]);
    note(" current %08x name %s\r\n", (UINT)(UINT_PTR)GetKeyboardLayout(0), name);
}
static UINT load(const char *name, UINT flags)
{
    HKL layout;
    SetLastError(0);
    layout = LoadKeyboardLayoutA(name, flags);
    note("load %s %x: %08x", name, flags, (UINT)(UINT_PTR)layout);
    if (!layout) note(" error %u", GetLastError());
    note("\r\n");
    return (UINT)(UINT_PTR)layout;
}
static void translate(HKL layout, UINT key, UINT next)
{
    BYTE state[256] = {0};
    WORD out[2] = {0, 0};
    int count = ToAsciiEx(key, 0, state, out, 0, layout);
    note("key %02x: %d %02x", key, count, out[0]);
    if (count < 0) { out[0] = 0; count = ToAsciiEx(next, 0, state, out, 0, layout); note(" then %d %02x", count, out[0]); }
    note("\r\n");
}
static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m)
    {
    case WM_CHAR:
        if (w == '\r') DestroyWindow(h);
        else note("char %02x\r\n", (UINT)w);
        return 0;
    case WM_INPUTLANGCHANGE: note("change %08x charset %u\r\n", (UINT)l, (UINT)w); break;
    case WM_TIMER: note("no Return\r\n"); DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
static HWND window(void)
{
    WNDCLASSA klass = {0};
    klass.lpfnWndProc = procedure;
    klass.hInstance = GetModuleHandleA(0);
    klass.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    klass.lpszClassName = "KeyboardLayouts";
    RegisterClassA(&klass);
    return CreateWindowA("KeyboardLayouts", "Keyboard layouts", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 400, 300, 0, 0, klass.hInstance, 0);
}
static void api(void)
{
    /* ActivateKeyboardLayout is for a thread with a window. */
    HKL first = GetKeyboardLayout(0), swedish;
    window();
    layouts("start");
    swedish = (HKL)(UINT_PTR)load("0000041d", 0);
    layouts("loaded");
    note("scan %04x %04x %04x\r\n", (WORD)VkKeyScanExA('\xe5', swedish), (WORD)VkKeyScanExA('@', swedish), (WORD)VkKeyScanA('\xe5'));
    note("map %x %x\r\n", MapVirtualKeyExA(0x1a, 1, swedish), MapVirtualKeyExA(0xdd, 0, swedish));
    translate(swedish, 0xdb, 'E'); /* the dead acute accent and e */
    note("activate %08x\r\n", (UINT)(UINT_PTR)ActivateKeyboardLayout(swedish, 0));
    layouts("active");
    note("scan %04x\r\n", (WORD)VkKeyScanA('\xe5'));
    note("map %x char %x\r\n", MapVirtualKeyA(0x1a, 1), MapVirtualKeyA(0xdb, 2));
    /* A second layout of a language takes the place of the first. */
    load("00020409", KLF_SUBSTITUTE_OK);
    ActivateKeyboardLayout((HKL)(UINT_PTR)0x0409, 0);
    layouts("dvorak");
    note("e is on %x\r\n", MapVirtualKeyA('E', 0));
    load("00000409", 0);
    layouts("back");
    load("00000abc", 0);
    load("0001041d", 0);
    note("unload %d\r\n", UnloadKeyboardLayout(swedish));
    layouts("unloaded");
    note("unload %d\r\n", UnloadKeyboardLayout(first));
}
static void preload(void)
{
    HKEY key;
    if (RegCreateKeyA(HKEY_CURRENT_USER, "Keyboard Layout\\Preload\\1", &key)) return;
    note("set %ld\r\n", RegSetValueExA(key, "", 0, REG_SZ, (const BYTE *)"0000040C", 9));
    RegCloseKey(key);
}
static void type(void)
{
    MSG message;
    HWND h;
    layouts("start");
    h = window();
    SetFocus(h);
    SetTimer(h, 1, 90000, 0);
    store("C:\\READY.TXT", "ready\r\n", 7);
    while (GetMessageA(&message, 0, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    layouts("end");
}
static int asked(const char *what)
{
    const char *line = GetCommandLineA();
    int i, j;
    for (i = 0; line[i]; ++i)
    {
        for (j = 0; what[j] && line[i + j] == what[j]; ++j) {}
        if (!what[j]) return 1;
    }
    return 0;
}
void mainCRTStartup(void)
{
    if (asked(" api")) api();
    if (asked(" preload")) preload();
    if (asked(" type")) type();
    store("C:\\LAYOUTS.TXT", text, (DWORD)at);
    ExitProcess(0);
}
