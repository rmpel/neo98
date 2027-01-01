/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Where MapViewOfFile puts a view, in two processes
 * (tools/test_shared_view_host.py).
 *
 * Process A makes a named mapping of the paging file, an unnamed one (its
 * handle inherited by B) and a named mapping of a file, maps each and
 * writes a word into each view; it maps the named one a second time, and a
 * part of a larger mapping at an offset. Then it starts B with the
 * addresses on its command line. B first reads each address of A as it is,
 * without mapping anything (IsBadReadPtr and the word there), then opens
 * the mappings by name or by the inherited handle, maps them and writes
 * where its views are and what they hold. B writes a word through its view
 * of the named mapping and A reads it through its own.
 *
 *   a.named=address    a.unnamed=   a.file=   a.again=  (second view of
 *   a.offset=address   the named mapping)   (64 KB into a mapping of
 *   a.private=address  128 KB)   (VirtualAlloc, for comparison)
 *   b.direct.N=readable,word        (B reads A's address N as it is)
 *   b.named=address,same,word       (B's view: at A's address?, its word)
 *   b.unnamed=..., b.file=..., b.own=address (a mapping of B's own)
 *   a.back=word                     (what B wrote, seen in A's view)
 *   shared=1 when every view of B lies at A's address
 *
 * The addresses are written as numbers; the test compares the places, not
 * the numbers. Every line goes into C:\SHVIEW\RESULT.TXT and to COM1, the
 * last "MEASURE_DONE": the same program measures the real Windows under
 * QEMU.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static unsigned long number(const char **p)
{
    unsigned long value = 0;
    while (**p == ' ')
        ++*p;
    while (**p >= '0' && **p <= '9')
        value = value * 10 + (unsigned long)(*(*p)++ - '0');
    return value;
}

#define WORD_A 0x41414141ul
static const char *names[4] = {"named", "unnamed", "file", "offset"};

static void run_b(const char *arguments)
{
    char text[300];
    unsigned long address[4], handle;
    void *view[4] = {0, 0, 0, 0};
    HANDLE mapping[4] = {0, 0, 0, 0};
    HANDLE own;
    int i, shared = 1;
    void *mine;
    out = CreateFileA("C:\\SHVIEW\\B.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    handle = number(&arguments);
    for (i = 0; i < 4; ++i)
        address[i] = number(&arguments);
    for (i = 0; i < 4; ++i)
    {
        const DWORD *p = (const DWORD *)address[i];
        int readable = !IsBadReadPtr(p, 4);
        wsprintfA(text, "b.direct.%s=%d,%lx", names[i], readable, readable ? (unsigned long)*p : 0ul);
        line(text);
    }
    mapping[0] = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, "NeoSharedView");
    mapping[1] = (HANDLE)handle;
    mapping[2] = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, "NeoSharedFile");
    mapping[3] = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, "NeoSharedLarge");
    for (i = 0; i < 4; ++i)
    {
        view[i] = mapping[i] ? MapViewOfFile(mapping[i], FILE_MAP_ALL_ACCESS, 0, i == 3 ? 0x10000 : 0, 4096) : 0;
        if (!view[i] || (unsigned long)view[i] != address[i])
            shared = 0;
        wsprintfA(text, "b.%s=%lu,%d,%lx,%lu", names[i], (unsigned long)view[i],
                  (unsigned long)view[i] == address[i], view[i] ? (unsigned long)*(DWORD *)view[i] : 0ul,
                  view[i] ? 0ul : GetLastError());
        line(text);
    }
    // Map each inherited SEC_RESERVE handle. A hole between two committed
    // pages must stay reserved, and writes must reach the parent's view.
    for (i = 0; i < 2; ++i)
    {
        HANDLE sparse = (HANDLE)number(&arguments);
        DWORD *base = MapViewOfFile(sparse, FILE_MAP_ALL_ACCESS, 0, 0, 0);
        MEMORY_BASIC_INFORMATION info;
        if (base && VirtualQuery(base + 1024, &info, sizeof info) && info.State == MEM_RESERVE &&
            base[0] == WORD_A && base[2048] == WORD_A + 1)
            base[2048] = 0x42424242;
    }
    // The named mapping of a file, inherited before A has a view of it.
    {
        const HANDLE unseen = (HANDLE)number(&arguments);
        const DWORD *base = MapViewOfFile(unseen, FILE_MAP_READ, 0, 0, 0);
        wsprintfA(text, "b.unseen=%lx", base ? *base : 0ul);
        line(text);
    }
    own = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 65536, 0);
    mine = own ? MapViewOfFile(own, FILE_MAP_ALL_ACCESS, 0, 0, 0) : 0;
    wsprintfA(text, "b.own=%lu", (unsigned long)mine);
    line(text);
    if (view[0])
        *(DWORD *)view[0] = 0x42424242ul;
    wsprintfA(text, "shared=%d", shared);
    line(text);
    CloseHandle(out);
}

void WINAPI mainCRTStartup(void)
{
    const char *command = GetCommandLineA(), *p;
    char text[300], path[MAX_PATH], arguments[200];
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, 0, TRUE};
    HANDLE named, unnamed, file, filemap, large, b_file, sparse[2], unseen;
    DWORD *pages[2];
    void *view[4], *again, *private_memory;
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    DWORD n;
    int i;
    for (p = command; *p; ++p)
        if (p[0] == ' ' && p[1] == '-' && p[2] == 'b' && p[3] == ' ')
        {
            run_b(p + 4);
            ExitProcess(0);
        }
    CreateDirectoryA("C:\\SHVIEW", 0);
    out = CreateFileA("C:\\SHVIEW\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);

    named = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 65536, "NeoSharedView");
    unnamed = CreateFileMappingA(INVALID_HANDLE_VALUE, &inherit, PAGE_READWRITE, 0, 65536, 0);
    file = CreateFileA("C:\\SHVIEW\\DATA.BIN", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                       CREATE_ALWAYS, 0, 0);
    {
        static char zero[4096];
        for (i = 0; i < 16; ++i)
            WriteFile(file, zero, sizeof zero, &n, 0);
    }
    filemap = CreateFileMappingA(file, 0, PAGE_READWRITE, 0, 0, "NeoSharedFile");
    large = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 131072, "NeoSharedLarge");
    view[0] = MapViewOfFile(named, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    view[1] = MapViewOfFile(unnamed, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    view[2] = MapViewOfFile(filemap, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    view[3] = MapViewOfFile(large, FILE_MAP_ALL_ACCESS, 0, 0x10000, 4096);
    again = MapViewOfFile(named, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    private_memory = VirtualAlloc(0, 65536, MEM_COMMIT, PAGE_READWRITE);
    for (i = 0; i < 4; ++i)
    {
        if (view[i])
            *(DWORD *)view[i] = WORD_A + (DWORD)i;
        wsprintfA(text, "a.%s=%lu", names[i], (unsigned long)view[i]);
        line(text);
    }
    wsprintfA(text, "a.again=%lu,%d,%lx", (unsigned long)again, again == view[0],
              again ? (unsigned long)*(DWORD *)again : 0ul);
    line(text);
    wsprintfA(text, "a.private=%lu", (unsigned long)private_memory);
    line(text);

    // Leave the middle page reserved in both the named and unnamed mappings.
    for (i = 0; i < 2; ++i)
    {
        sparse[i] = CreateFileMappingA(INVALID_HANDLE_VALUE, &inherit, PAGE_READWRITE | SEC_RESERVE,
                                       0, 65536, i ? 0 : "NeoSharedReserve");
        pages[i] = MapViewOfFile(sparse[i], FILE_MAP_ALL_ACCESS, 0, 0, 0);
        if (!pages[i] || !VirtualAlloc(pages[i], 4096, MEM_COMMIT, PAGE_READWRITE) ||
            !VirtualAlloc(pages[i] + 2048, 4096, MEM_COMMIT, PAGE_READWRITE))
            ExitProcess(10 + i);
        pages[i][0] = WORD_A;
        pages[i][2048] = WORD_A + 1;
    }
    file = CreateFileA("C:\\SHVIEW\\UNSEEN.DAT", GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    for (i = 0; i < 1024; ++i)
    {
        const DWORD word = 0x55555555;
        WriteFile(file, &word, sizeof word, &n, 0);
    }
    unseen = CreateFileMappingA(file, &inherit, PAGE_READONLY, 0, 0, "NeoSharedUnseen");
    GetModuleFileNameA(0, path, MAX_PATH);
    wsprintfA(arguments, " -b %lu %lu %lu %lu %lu %lu %lu %lu", (unsigned long)unnamed, (unsigned long)view[0],
              (unsigned long)view[1], (unsigned long)view[2], (unsigned long)view[3],
              (unsigned long)sparse[0], (unsigned long)sparse[1], (unsigned long)unseen);
    lstrcatA(path, arguments);
    memset(&info, 0, sizeof info);
    info.cb = sizeof info;
    if (CreateProcessA(0, path, 0, 0, TRUE, 0, 0, 0, &info, &process))
    {
        WaitForSingleObject(process.hProcess, 20000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    else
    {
        wsprintfA(text, "b=failed,%lu", GetLastError());
        line(text);
    }
    b_file = CreateFileA("C:\\SHVIEW\\B.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (b_file != INVALID_HANDLE_VALUE)
    {
        static char buffer[2048];
        DWORD got = 0;
        ReadFile(b_file, buffer, sizeof buffer - 1, &got, 0);
        if (out != INVALID_HANDLE_VALUE)
            WriteFile(out, buffer, got, &n, 0);
        if (serial != INVALID_HANDLE_VALUE)
            WriteFile(serial, buffer, got, &n, 0);
        CloseHandle(b_file);
    }
    wsprintfA(text, "a.back=%lx", view[0] ? (unsigned long)*(DWORD *)view[0] : 0ul);
    line(text);
    wsprintfA(text, "a.sparse=%lx,%lx", pages[0][2048], pages[1][2048]);
    line(text);
    line("done");
    if (serial != INVALID_HANDLE_VALUE)
    {
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    ExitProcess(0);
}
