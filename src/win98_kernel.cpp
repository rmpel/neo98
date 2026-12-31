// SPDX-License-Identifier: GPL-2.0-or-later
#include "win98_kernel.h"
namespace Win98
{
unsigned HandleCount(unsigned requested) { return requested > 256 ? 256 : requested; }
unsigned UnsupportedResult(unsigned encoding)
{
    switch ((encoding >> 4) & 15)
    {
    case 15:
        return 0xffffffff;
    case 14:
        return 120;
    case 13:
        return 50;
    case 2:
        // MMSYSERR_NOTSUPPORTED, the answer of the WINMM contracts.
        return 8;
    case 1:
        return 1;
    default:
        return 0;
    }
}
unsigned Version(unsigned flags)
{
    // NT: the build in the high word, whose first bit is clear.
    if (WindowsVersion::Nt)
        return WindowsVersion::Build() << 16 | WindowsVersion::Word();
    if (flags & 0x200000)
        return 0xa03;
    if (flags & 0x80000000)
        return 0xc0000004;
    // Windows Me says 4.10 to a program its WIN.INI marks with 00080000h.
    return 0xc0000000 | (flags & 0x80000 ? 0x0a04 : WindowsVersion::Word());
}
} // namespace Win98
