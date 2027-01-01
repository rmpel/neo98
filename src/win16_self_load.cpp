// SPDX-License-Identifier: GPL-2.0-or-later
// Programs of the NE format that load themselves (flag 0800h of the header):
// segment one starts with a table of far pointers and holds a loader of its
// own, which places, unpacks and relocates the other segments. The packed
// 16-bit programs of the Blinker linker are made this way, and with them the
// "InstallShield Self-Extracting Stub" many downloads of 1996 to 2000 come in.
//
// The contract is the one of the Windows 3.1 SDK ("Self-Loading Windows
// Applications"), with the details KRNL386 of Windows 98 has:
//
//   +00  "A0"          the mark of the table
//   +04  BootApp       (hModule, hFile): makes the segments, not zero if it did
//   +08  LoadAppSeg    (hModule, hFile, segment): loads one, answers its handle
//   +10  MyAlloc       KERNEL's: (flags of the segment, size, shift), the
//                      handle in DX and the selector in AX
//   +14  EntryAddrProc KERNEL's: (hModule, ordinal), the far address
//   +18  ExitProc      the loader's own, for the end
//   +24  SetOwner      KERNEL's: (handle, hModule)
//
// KERNEL places segment one, fills its three pointers in and calls BootApp
// with the program's file open; what BootApp has not loaded KERNEL asks
// LoadAppSeg for. The loader works on the module database in memory, whose
// segment table has a fifth word for the handle, so such a module gets a
// database in that form (Win16SelfLoadDatabase).
//
// KRNL386 calls BootApp inside LoadModule, on the stack of the program that
// starts the new one. A program is a process of its own here: its first
// instruction is a gate on a small stack made for this, and the gate does the
// rest and leaves for the program's entry point.
#include "user.h"
#include "win16_machine.h"
#include "dll_routes.h"
#include "win98_ne_task.h"
#include <stdio.h>
#include <string.h>
namespace X86
{
namespace
{
constexpr unsigned LoaderMark = 0x3041; // "A0"
constexpr unsigned TableBoot = 0x04, TableLoad = 0x08, TableAlloc = 0x10, TableEntry = 0x14, TableOwner = 0x24;
constexpr unsigned TableBytes = 0x28;
// The gates of this file, by ordinal of a module name no program has.
constexpr char Gates[] = "NEO98NE";
enum : unsigned { GateOfStart = 1, GateOfAlloc, GateOfEntry, GateOfOwner };
// The module database in memory: a segment entry has the handle behind the
// four words of the file, and two bits of its flags are KERNEL's.
constexpr unsigned SegmentEntry = 10, SegmentAllocated = 2, SegmentLoaded = 4;
constexpr unsigned StartStackBytes = 0x4000;
} // namespace

// The database as KRNL386 keeps it: the header with the offsets of the tables
// behind it, the segments with five words each, the resources, the resident
// names, the modules (their handles), the imported names, the entries in
// bundles of {first, last, next} with five bytes each, and the file.
bool Application::Win16SelfLoadDatabase(Win16Module &module)
{
    const auto &image = module.image;
    const unsigned char *file = image.Data();
    const unsigned base = image.Base(), size = image.Bytes(), segments = image.Segments();
    const auto word = [&](unsigned at) { return at + 2 <= size ? unsigned(file[at] | file[at + 1] << 8) : 0u; };
    unsigned char *out = new unsigned char[65536]();
    unsigned at = 0x40;
    bool fits = true;
    const auto put = [&](unsigned where, unsigned value) {
        out[where] = (unsigned char)value;
        out[where + 1] = (unsigned char)(value >> 8);
    };
    const auto copy = [&](unsigned from, unsigned bytes) {
        const unsigned here = at;
        if (from > size || bytes > size - from || bytes > 65535 - at)
            fits = false;
        else
            memcpy(out + at, file + from, bytes), at += bytes;
        return here;
    };
    memcpy(out, file + base, 0x40);
    put(0x02, 1); // the use count
    put(0x06, 0); // the next module of KERNEL's list
    if (segments * SegmentEntry > 65535 - at)
        fits = false;
    else
    {
        put(0x22, at);
        const unsigned automatic = image.AutoDataSegment();
        put(0x08, automatic && automatic <= segments ? at + (automatic - 1) * SegmentEntry : 0);
        for (unsigned i = 0; i < segments; ++i, at += SegmentEntry)
        {
            memcpy(out + at, file + image.SegmentTable() + i * 8, 8);
            put(at + 4, word(image.SegmentTable() + i * 8 + 4) & ~(SegmentAllocated | SegmentLoaded));
        }
    }
    // The tables of the file follow each other up to the entry table.
    const unsigned resources = image.Resources(), names = image.ResidentNames(), modules = image.ModuleTable(),
                   imported = image.ImportedNames(), entries = image.EntryTable();
    if (names >= resources && modules >= names && imported >= modules && entries >= imported)
    {
        put(0x24, copy(resources, names - resources));
        put(0x26, copy(names, modules - names));
        put(0x28, copy(modules, image.Modules() * 2));
        put(0x2a, copy(imported, entries - imported));
    }
    else
        fits = false;
    const unsigned bundles = at;
    unsigned last_bundle = 0, first = 0, previous = 0;
    const unsigned count = image.EntryCount();
    for (unsigned ordinal = 1; fits && ordinal <= count; ++ordinal)
    {
        Win98Ne::Entry entry;
        if (!image.EntryAt(ordinal, entry))
            continue;
        if (at + 6 + 5 > 65535)
        {
            fits = false;
            break;
        }
        if (!last_bundle || ordinal != previous + 1)
        {
            if (last_bundle)
                put(last_bundle + 4, at);
            last_bundle = at;
            first = ordinal;
            put(at, first - 1);
            at += 6;
        }
        out[at] = (unsigned char)(entry.moveable ? 255 : entry.segment);
        out[at + 1] = (unsigned char)entry.flags;
        out[at + 2] = (unsigned char)entry.segment;
        put(at + 3, entry.offset);
        at += 5;
        previous = ordinal;
        put(last_bundle + 2, ordinal);
    }
    if (!last_bundle)
        at += 6; // an empty bundle
    put(0x04, bundles);
    // The file as OpenFile describes it (OFSTRUCT).
    const unsigned path = (unsigned)strlen(module.path);
    if (path > 127 || at + 8 + path + 1 > 65535)
        fits = false;
    else
    {
        put(0x0a, at);
        out[at] = (unsigned char)(8 + path);
        out[at + 1] = 1; // a fixed disk
        memcpy(out + at + 8, module.path, path + 1);
        at += 8 + path + 1;
    }
    const unsigned block = fits ? Allocate(at) : 0;
    const bool stored = block && Store(block, out, at);
    delete[] out;
    if (!stored)
        return false;
    module.database = block;
    module.handle = Win16Segment(block, at - 1, false, false);
    return module.handle != 0;
}

// Segment one is in place: the modules the program imports, whose handles the
// loader finds in the database, and KERNEL's pointers in its table.
bool Application::Win16SelfLoadPrepare(Win16Module &module, unsigned &error)
{
    const unsigned database = module.database, table = module.memory[1];
    Win98Ne::Segment segment;
    if (!module.image.SegmentAt(1, segment) || segment.allocation < TableBytes || Win16Word(table) != LoaderMark ||
        !(segment.flags & Win98Ne::SegmentMoveable) || !(segment.flags & Win98Ne::SegmentPreload))
    {
        error = Win98Ne::BadFormat;
        return false;
    }
    const unsigned entry = database + Win16Word(database + 0x22);
    Win16Word(entry + 4, Win16Word(entry + 4) | SegmentAllocated | SegmentLoaded);
    Win16Word(entry + 8, module.selector[1]);
    const unsigned modules = database + Win16Word(database + 0x28);
    char name[16];
    for (unsigned index = 1; index <= module.image.Modules(); ++index)
    {
        if (!module.image.ModuleName(index, name, sizeof name))
        {
            error = Win98Ne::BadFormat;
            return false;
        }
        unsigned handle = 0;
        if (DllRoutes::Win16System(name))
            handle = Win16SystemModule(name);
        else if (Win16Module *library = Win16Library(name, error))
            handle = library->handle;
        else
            return false;
        Win16Word(modules + (index - 1) * 2, handle);
    }
    const struct { unsigned at, gate; const char *name; } pointers[] = {
        {TableAlloc, GateOfAlloc, "MyAlloc"}, {TableEntry, GateOfEntry, "EntryAddrProc"}, {TableOwner, GateOfOwner, "SetOwner"}};
    for (const auto &pointer : pointers)
    {
        const unsigned gate = Win16Gate(Gates, pointer.name, pointer.gate);
        const unsigned address = gate ? Win16GatePointer(gate) : 0;
        if (!address)
        {
            error = Win98Ne::OutOfMemory;
            return false;
        }
        Write32(table + pointer.at, address);
    }
    return true;
}

// The task of such a program starts at the gate GateOfStart.
bool Application::Win16SelfLoadTask()
{
    auto &machine = *win16.state;
    const unsigned stack = Win16GlobalAlloc(Win98NeTask::ZeroInit, StartStackBytes, machine.modules[0].handle);
    const unsigned gate = Win16Gate(Gates, "Start", GateOfStart), start = gate ? Win16GatePointer(gate) : 0;
    if (!stack || !start)
    {
        Fail("Win16 program that loads itself got no stack");
        return false;
    }
    machine.stack_selector = stack;
    Register(Reg::Ds, stack);
    Register(Reg::Es, machine.prefix);
    Register(Reg::Ebp, 0);
    return Win16EnterRingThree(start >> 16, start & 0xffff, stack, StartStackBytes - 16);
}

// What LoadModule does with the program: BootApp, LoadAppSeg for each segment
// it left, and the entry point with the registers of a new task.
bool Application::Win16SelfLoadStart()
{
    auto &machine = *win16.state;
    auto &module = machine.modules[0];
    const unsigned database = module.database, table = module.memory[1];
    const auto refuse = [&](const char *what) {
        if (state == Failed || state == Exited)
            return false;
        char text[400];
        snprintf(text, sizeof text, "Win16 program %s loads itself and its loader failed: %s", module.path, what);
        last_error = Win98Ne::BadFormat;
        Fail(text);
        return false;
    };
    const unsigned name = Win16Scratch();
    if (!name)
        return false;
    Store(name, module.path, (unsigned)strlen(module.path) + 1);
    const unsigned open[] = {name, 0x40}; // to read, shared with everybody
    const unsigned native = Api("_lopen", open);
    const unsigned file = native == 0xffffffffu ? 0xffffu : Win16FileWord(native);
    if (file == 0xffff)
        return refuse("its file does not open");
    const auto call = [&](unsigned procedure, const unsigned *push, unsigned count) {
        bool returned = false;
        const unsigned answer =
            Win16HostedCall(Read32(table + procedure), push, count, machine.stack_selector, nullptr, &returned);
        return returned ? answer & 0xffff : 0u;
    };
    const unsigned boot[] = {module.handle, file};
    if (!call(TableBoot, boot, 2))
        return refuse("BootApp");
    const unsigned entries = database + Win16Word(database + 0x22);
    for (unsigned number = 2; number <= module.segments; ++number)
    {
        const unsigned entry = entries + (number - 1) * SegmentEntry;
        if (Win16Word(entry + 4) & SegmentLoaded)
            continue;
        const unsigned load[] = {module.handle, file, number};
        if (!call(TableLoad, load, 3) || !Win16Word(entry + 8))
            return refuse("LoadAppSeg");
    }
    const unsigned close[] = {native};
    Api("_lclose", close);
    Win16FileRelease(file);
    for (unsigned number = 2; number <= module.segments; ++number)
    {
        const unsigned handle = Win16Word(entries + (number - 1) * SegmentEntry + 8);
        // The local heap and the stack grow inside the segment, which has its
        // 64 KiB from the start (Win16LoadSegments).
        const bool automatic = number == module.image.AutoDataSegment();
        auto *block = Win16GlobalBlock(handle);
        if (automatic && block && block->size < 65536)
        {
            module.instance_bytes = block->size;
            Win16GlobalReAlloc(handle, 65536, Win98NeTask::ZeroInit);
            block = Win16GlobalBlock(handle);
        }
        if (!block || !block->memory)
            return refuse("a segment without memory");
        module.selector[number] = block->selector;
        module.memory[number] = block->memory;
        if (automatic)
            module.instance = block->selector;
        Win98Ne::Segment segment;
        if (module.image.SegmentAt(number, segment) && segment.Code())
        {
            MarkGuestCode(block->memory, block->size);
            cpu->InvalidateCode(block->memory, block->size);
        }
        Win16ToolhelpLoadSegment(module, number);
    }
    // The loader may have moved the entry point and the stack.
    const unsigned entry = Win16Word(database + 0x16), stack = Win16Word(database + 0x1a);
    const unsigned stack_segment = stack ? stack : module.image.AutoDataSegment();
    if (!entry || entry > module.segments || !stack_segment || stack_segment > module.segments)
        return refuse("no entry point or no stack");
    unsigned pointer = Win16Word(database + 0x18);
    machine.stack_selector = module.selector[stack_segment];
    if (!pointer)
        pointer = Win16Limit(machine.stack_selector) + 1;
    machine.instance_handle = module.instance;
    const unsigned task = Win16Linear(machine.task, 0);
    Win16Word(task + Win98NeTask::TaskInstance, module.instance);
    Win16Word(task + Win98NeTask::TaskStackSegment, machine.stack_selector);
    Win16Word(task + Win98NeTask::TaskStackPointer, pointer);
    if (log)
    {
        char text[400];
        snprintf(text, sizeof text, "WIN16 program %s loaded itself, entry=%04x:%04x data=%04x", module.path,
                 module.selector[entry], Win16Word(database + 0x14), module.instance);
        log(text);
    }
    Win16EntryRegisters(module);
    // The gate does not go back to anybody: it leaves for the entry point the
    // way Throw does (Win16Transition).
    machine.throw_pending = 1;
    machine.throw_ss = machine.stack_selector;
    machine.throw_sp = pointer & 0xfffe;
    machine.throw_cs = module.selector[entry];
    machine.throw_ip = Win16Word(database + 0x14);
    return state != Failed && state != Exited;
}

// The far address of an entry of a module by its ordinal, 0 without one.
unsigned Application::Win16SelfLoadEntry(unsigned handle, unsigned ordinal)
{
    if (!ordinal)
        return 0;
    for (unsigned i = 0; i < win16.state->module_count; ++i)
    {
        const auto &module = win16.state->modules[i];
        if (!module.handle || (module.handle | 3) != (handle | 3))
            continue;
        Win98Ne::Entry entry;
        if (!module.image.EntryAt(ordinal, entry) || entry.segment > module.segments)
            return 0;
        unsigned selector = module.selector[entry.segment];
        // A segment the loader has made while the program starts.
        if (!selector && module.image.SelfLoading())
            selector = Win16Word(module.database + Win16Word(module.database + 0x22) +
                                 (entry.segment - 1) * SegmentEntry + 8);
        return selector ? (selector | 1) << 16 | (entry.offset & 0xffff) : 0;
    }
    const char *name = Win16SystemModuleName(handle);
    if (!name)
        return 0;
    // The constants of KERNEL (__AHINCR, __WINFLAGS) are absolute entries: the
    // value in AX and FFFFh in DX.
    unsigned value = 0, error = 0;
    if (!strcmp(name, "KERNEL") && Win16KernelConstant(ordinal, value))
        return 0xffffu << 16 | (value & 0xffff);
    return Win16Import(name, "", ordinal, error);
}

bool Application::Win16SelfLoadCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    result = 0;
    switch (ordinal)
    {
    case GateOfStart:
        words = 0;
        return Win16SelfLoadStart();
    case GateOfAlloc: // MyAlloc(flags of the segment table, size, shift)
    {
        words = 3;
        const unsigned flags = frame.Word(2), kind = flags & 7, shift = frame.Word(0) & 31;
        unsigned global = 0;
        if (flags & Win98Ne::SegmentMoveable)
            global |= Win98NeTask::Moveable;
        if (flags & 0x80) // KRNL386 asks for a cleared block then
            global |= Win98NeTask::ZeroInit;
        if (flags & Win98Ne::SegmentDiscardable)
            global |= Win98NeTask::Discardable;
        const unsigned long long size = (unsigned long long)frame.Word(1) << shift;
        const unsigned handle = size > 0xffffffu ? 0u : Win16GlobalAlloc(global, unsigned(size));
        auto *block = handle ? Win16GlobalBlock(handle) : nullptr;
        if (!block)
            return true;
        if (!kind)
        {
            // The segment is code from its first descriptor on; the block
            // keeps its selector when the loader gives it its memory.
            if (auto *entry = selectors.Find(block->selector << 16))
                entry->code = true;
            Win16Descriptor(block->selector);
            if (block->memory)
                MarkGuestCode(block->memory, block->size);
        }
        result = block->handle << 16 | block->selector;
        return true;
    }
    case GateOfEntry: // EntryAddrProc(hModule, ordinal)
        words = 2;
        result = Win16SelfLoadEntry(frame.Word(1), frame.Word(0) & 0x7fff);
        // KRNL386 leaves the two words of the answer or'ed in CX, and the
        // loader of Blinker tests that.
        Register(Reg::Ecx, (result & 0xffff) | result >> 16);
        return state != Failed;
    case GateOfOwner: // SetOwner(handle, hModule)
        words = 2;
        if (auto *block = Win16GlobalBlock(frame.Word(1)))
            block->owner = frame.Word(0);
        return true;
    default:
        return false;
    }
}
} // namespace X86
