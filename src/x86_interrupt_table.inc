// SPDX-License-Identifier: GPL-2.0-or-later
// The interrupt table of the processor, as far as a Win32 program can tell.
//
// Windows 98 keeps the IDT and the handlers it names in memory that every
// program can read and write. SafeDisc, the protection of many games of 1998
// to 2000, uses that to reach ring 0 without a driver: it writes a few
// instructions over the handler of the division error, divides by zero, and
// the handler returns into the program with the code selector of ring 0. There
// it uses a debug register and returns to ring 3 the same way.
//
// SIDT (each engine in its own way, GuestIdtBase) names a table here whose
// entries all lead to a handler of eight bytes. An untouched handler means
// nothing: the interrupt takes the usual path to SEH. A handler that a program
// has written is carried out here, instruction by instruction, up to its
// IRET. The program itself never leaves the one privilege level this port has;
// the thread is only marked as one in ring 0, and just then the instructions
// of Ring0Instruction are open to it.
namespace
{
constexpr unsigned InterruptVectors = 256, HandlerBytes = 8,
                   InterruptHandlers = GuestIdtBase + InterruptVectors * 8;
// The code selectors of Windows 98: ring 0 in the VMM; ring 3 is whatever CS
// this port gives a program.
constexpr unsigned Ring0Code = 0x28;
constexpr unsigned char UntouchedHandler[HandlerBytes] = {0x6a, 0xff, 0x90, 0x90, 0x90, 0x90, 0x90, 0xcf};
static_assert(GuestIdtLimit == InterruptVectors * 8 - 1, "the table SIDT names has every vector");
static_assert(GuestIdtBase == Application::SystemPageBase + 0x1000 &&
              InterruptHandlers + InterruptVectors * HandlerBytes == Application::MainTeb, "a free page of the system pages");
}
void Application::InitializeInterruptTable()
{
    unsigned char table[InterruptVectors * 8], handlers[InterruptVectors * HandlerBytes];
    for (unsigned vector = 0; vector < InterruptVectors; ++vector)
    {
        const unsigned handler = InterruptHandlers + vector * HandlerBytes;
        // An interrupt gate, 32 bits, for ring 0; the breakpoint, the overflow
        // and the services of int 2Eh are open to a program.
        const unsigned access = vector == 3 || vector == 4 || vector == 0x2e ? 0xee00 : 0x8e00;
        const unsigned gate[2] = {Ring0Code << 16 | (handler & 0xffff), (handler & 0xffff0000u) | access};
        memcpy(table + vector * 8, gate, 8);
        memcpy(handlers + vector * HandlerBytes, UntouchedHandler, HandlerBytes);
    }
    Store(GuestIdtBase, table, sizeof table);
    Store(InterruptHandlers, handlers, sizeof handlers);
}
bool Application::ChangedInterruptHandler(unsigned vector)
{
    unsigned gate[2];
    unsigned char code[16];
    if (vector >= InterruptVectors || Win16Process() || Arm64Process() || !Read(GuestIdtBase + vector * 8, gate, sizeof gate))
        return false;
    unsigned at = (gate[0] & 0xffff) | (gate[1] & 0xffff0000u);
    if (!(gate[1] & 0x8000) || !virtual_memory.Access(at, HandlerBytes, false) || !Read(at, code, HandlerBytes) ||
        !memcmp(code, UntouchedHandler, HandlerBytes))
        return false;
    // The frame the processor pushes. Ring 0 has a stack of its own; here
    // the handler works on the one of the program, on which a frame without
    // SS:ESP comes out even in both directions.
    const unsigned thread = threads[current_thread].id, user_code = Register(Reg::Cs);
    bool ring0 = ring0_thread == thread;
    unsigned registers[8], stack[24], depth = 0;
    for (int i = 0; i < 8; ++i) registers[i] = Register(Reg::Eax + i);
    stack[depth++] = Register(Reg::Eflags);
    stack[depth++] = ring0 ? Ring0Code : user_code;
    stack[depth++] = Register(Reg::Eip);
    for (unsigned step = 0; step < 32; ++step)
    {
        unsigned char opcode = 0;
        if (!virtual_memory.Access(at, 1, false) || !Read(at, &opcode, 1)) return false;
        ++at;
        if (opcode == 0x90) continue;
        // ESP itself would show the difference of the stacks.
        if (opcode >= 0x50 && opcode <= 0x5f && (opcode & 7) != 4)
        {
            if (opcode < 0x58)
            {
                if (depth == sizeof stack / sizeof *stack) return false;
                stack[depth++] = registers[opcode & 7];
            }
            else
            {
                if (!depth) return false;
                registers[opcode & 7] = stack[--depth];
            }
            continue;
        }
        if (opcode == 0x0e)
        {
            if (depth == sizeof stack / sizeof *stack) return false;
            stack[depth++] = Ring0Code;
            continue;
        }
        if (opcode != 0xcf || depth != 3) return false;
        const unsigned target = stack[2], selector = stack[1] & 0xffff, flags = stack[0];
        // On Linux the program runs on a code selector of the system there and
        // reads that one from CS (user_code is the one this port gives it), so
        // any selector of ring 3 is the way back.
        if (selector != Ring0Code && selector != user_code && (selector & 3) != 3) return false;
        for (int i = 0; i < 8; ++i) if (i != 4) Register(Reg::Eax + i, registers[i]);
        Register(Reg::Eflags, flags);
        Register(Reg::Eip, target);
        ring0 = selector == Ring0Code;
        ring0_thread = ring0 ? thread : ring0_thread == thread ? 0 : ring0_thread;
        // Once: SafeDisc goes there and back thousands of times.
        if (log && !interrupt_reported)
        {
            interrupt_reported = true;
            char text[96];
            snprintf(text, sizeof text, "INTERRUPT %02x handler of the program returns to %08x in ring %u", vector, target, ring0 ? 0 : 3);
            log(text);
        }
        return true;
    }
    return false;
}
// MOV to and from a debug register, in ring 0 only.
bool Application::Ring0Instruction()
{
    if (!ring0_thread || ring0_thread != threads[current_thread].id) return false;
    const unsigned at = Register(Reg::Eip);
    unsigned char code[3];
    if (!virtual_memory.Access(at, sizeof code, false) || !Read(at, code, sizeof code) || code[0] != 0x0f ||
        (code[1] != 0x21 && code[1] != 0x23) || code[2] < 0xc0)
        return false;
    static constexpr int debug[] = {Reg::Dr0, Reg::Dr1, Reg::Dr2, Reg::Dr3, Reg::Dr6, Reg::Dr7, Reg::Dr6, Reg::Dr7};
    const int source = debug[code[2] >> 3 & 7], general = Reg::Eax + (code[2] & 7);
    if (code[1] == 0x21) Register(general, Register(source));
    else Register(source, Register(general));
    Register(Reg::Eip, at + sizeof code);
    return true;
}
// The instructions of the system in a Win32 program, which runs in ring 3
// with IOPL 0. The processor refuses them all with a general protection
// fault; the VMM of Windows 98 passes over most of them, and the register they
// would have filled keeps its value. Measured in Windows 98 SE under QEMU with
// tools/system_instruction_fixture.c. Tomb Raider III reads CR4 while it finds
// out about the processor, MSO.DLL of Office XP brackets its own
// InterlockedCompareExchange for Windows 95 with CLI and STI.
Application::SystemInstructionResult Application::SystemInstruction()
{
    const unsigned at = Register(Reg::Eip);
    unsigned char code[3] = {};
    if (Win16Process() || Arm64Process() || !virtual_memory.Access(at, 1, false) || !Read(at, code, 1)) return SystemInstructionResult::Other;
    unsigned length = 0;
    if (code[0] == 0xf4 || code[0] == 0xfa || code[0] == 0xfb) length = 1; // HLT, CLI, STI
    else if (code[0] == 0x0f && virtual_memory.Access(at, 2, false) && Read(at, code, 2))
    {
        const bool operand = virtual_memory.Access(at, 3, false) && Read(at, code, 3), memory = code[2] < 0xc0;
        const unsigned extension = code[2] >> 3 & 7;
        switch (code[1])
        {
        case 0x06: case 0x08: case 0x09: length = 2; break; // CLTS, INVD, WBINVD
        case 0x20: case 0x22: if (operand) length = 3; break; // MOV from and to CR0 to CR4
        case 0x21: case 0x23: // MOV from and to a debug register: DR0 to DR3 are there, DR6 and DR7 are passed over
            if (!operand) break;
            length = 3;
            if (extension < 4)
            {
                static constexpr int debug[] = {Reg::Dr0, Reg::Dr1, Reg::Dr2, Reg::Dr3};
                const int general = Reg::Eax + (code[2] & 7);
                if (code[1] == 0x21) Register(general, Register(debug[extension]));
                else Register(debug[extension], Register(general));
            }
            break;
        case 0x30: case 0x32: case 0x33: return SystemInstructionResult::Fault; // WRMSR, RDMSR, RDPMC
        case 0x00: if (operand && (extension == 2 || extension == 3)) return SystemInstructionResult::Fault; break; // LLDT, LTR
        case 0x01: // LGDT, LIDT, LMSW, INVLPG
            if (operand && (extension == 6 || (memory && (extension == 2 || extension == 3 || extension == 7)))) return SystemInstructionResult::Fault;
            break;
        }
    }
    if (!length) return SystemInstructionResult::Other;
    Register(Reg::Eip, at + length);
    return SystemInstructionResult::PassedOver;
}
