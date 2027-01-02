/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What a Win32 program gets from an instruction that belongs to the system
 * (tools/test_system_instruction_host.py). Each one runs with EAX=11111111h
 * inside an exception frame of its own:
 *
 *   NAME=value              it was carried out or passed over; EAX afterwards
 *   NAME=exception CODE N A B  the program's handler was called with this
 *                           code, N parameters and the first two of them
 *
 * C:\SYSINS.TXT and COM1 get the lines, the last one is "MEASURE_DONE": the
 * same program measures the real Windows under QEMU.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *format, const char *name, unsigned a, unsigned b, unsigned c, unsigned d)
{
    DWORD n;
    char row[120];
    wsprintfA(row, format, name, a, b, c, d);
    lstrcatA(row, "\r\n");
    WriteFile(out, row, lstrlenA(row), &n, 0);
    FlushFileBuffers(out);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

volatile unsigned resume_eip __asm__("resume_eip"), resume_esp __asm__("resume_esp"), value __asm__("value");
static volatile unsigned raised, parameters, first, second;

static EXCEPTION_DISPOSITION __cdecl handler(EXCEPTION_RECORD *record, void *frame, CONTEXT *context, void *dispatcher)
{
    (void)frame;
    (void)dispatcher;
    if (record->ExceptionFlags & 6) /* unwinding */
        return ExceptionContinueSearch;
    raised = record->ExceptionCode;
    parameters = record->NumberParameters;
    first = parameters > 0 ? record->ExceptionInformation[0] : 0;
    second = parameters > 1 ? record->ExceptionInformation[1] : 0;
    context->Eip = resume_eip;
    context->Esp = resume_esp;
    return ExceptionContinueExecution;
}

#define TRY(name, instruction)                                                                                     \
    do                                                                                                             \
    {                                                                                                              \
        raised = 0;                                                                                                \
        __asm__ volatile("pushal\n\tmovl $1f, resume_eip\n\tmovl %%esp, resume_esp\n\t"                            \
                         "movl $0x11111111, %%eax\n\txorl %%ecx, %%ecx\n\tmovl $0x61, %%edx\n\t" instruction       \
                         "\n1:\tmovl %%eax, value\n\tpopal"                                                 \
                         ::: "memory", "cc");                                                                      \
        if (raised)                                                                                                \
            line("%s=exception %08lx %u %08lx %08lx", name, raised, parameters, first, second);                                                              \
        else                                                                                                       \
            line("%s=%08lx", name, value, 0, 0, 0);                                                                         \
    } while (0)

void mainCRTStartup(void)
{
    unsigned frame[2];
    DCB dcb;
    out = CreateFileA("C:\\SYSINS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (serial != INVALID_HANDLE_VALUE && GetCommState(serial, &dcb))
    {
        dcb.BaudRate = CBR_115200;
        SetCommState(serial, &dcb);
    }
    __asm__ volatile("movl %%fs:0, %%eax\n\tmovl %%eax, (%0)\n\tmovl %0, %%fs:0" ::"r"(frame) : "eax", "memory");
    frame[1] = (unsigned)handler;
    TRY("cli", "cli");
    TRY("sti", "sti");
    TRY("smsw", "smsw %%ax");
    TRY("read cr4", "movl %%cr4, %%eax");
    TRY("read cr0", "movl %%cr0, %%eax");
    TRY("read cr2", "movl %%cr2, %%eax");
    TRY("read cr3", "movl %%cr3, %%eax");
    TRY("read dr0", "movl %%db0, %%eax");
    TRY("read dr6", "movl %%db6, %%eax");
    TRY("read dr7", "movl %%db7, %%eax");
    TRY("in al,61h", "inb $0x61, %%al");
    TRY("in al,dx", "inb %%dx, %%al");
    TRY("out 80h,al", "outb %%al, $0x80");
    TRY("rdpmc", "rdpmc");
    TRY("rdmsr", "rdmsr");
    TRY("clts", "clts");
    TRY("invlpg", "invlpg (%%esp)");
    TRY("wbinvd", "wbinvd");
    TRY("hlt", "hlt");
    TRY("ud2", "ud2");
    TRY("read cr4 to ecx", "movl %%cr4, %%ecx\n\tmovl %%ecx, %%eax");
    TRY("invd", "invd");
    TRY("in ax,dx", "inw %%dx, %%ax");
    TRY("in eax,dx", "movl $0x378, %%edx\n\tinl %%dx, %%eax");
    TRY("in al,378h", "movl $0x378, %%edx\n\tinb %%dx, %%al");
    TRY("wrmsr", "wrmsr");
    TRY("lldt", "xorl %%eax, %%eax\n\tlldt %%ax");
    TRY("ltr", "ltr %%ax");
    TRY("lgdt", "lgdt (%%esp)");
    TRY("lidt", "lidt (%%esp)");
    TRY("lmsw", "smsw %%ax\n\tlmsw %%ax");
    TRY("write dr0", "movl %%eax, %%db0\n\txorl %%eax, %%eax\n\tmovl %%db0, %%eax");
    TRY("write dr7", "xorl %%eax, %%eax\n\tmovl %%eax, %%db7");
    TRY("write cr2", "movl %%eax, %%cr2");
    TRY("write cr0", "movl %%eax, %%cr0");
    TRY("write cr4", "movl %%eax, %%cr4");
    TRY("write cr3", "movl %%eax, %%cr3");
    line("%s", "MEASURE_DONE", 0, 0, 0, 0);
    __asm__ volatile("movl (%0), %%eax\n\tmovl %%eax, %%fs:0" ::"r"(frame) : "eax", "memory");
    CloseHandle(out);
    ExitProcess(0);
}
