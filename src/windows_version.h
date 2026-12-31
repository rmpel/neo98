// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The Windows on drive C:, as its KERNEL32.DLL says at the start of the
// session (tools/host_windows_data.h). Only Windows Me (4.90) is told apart
// here; every other Windows gets the answers of Windows 98 SE.
namespace WindowsVersion
{
inline bool Me = false;
// Windows NT 3.51 in C:\\WINNT35 (tools/host_registry.h). Its programs run on
// the core like those of Windows 98, with NEONT35.DLL (guest/neont35) between.
inline bool Nt = false;
inline const char *Directory() { return Nt ? "C:\\WINNT35" : "C:\\WINDOWS"; }
inline const char *SystemDirectory() { return Nt ? "C:\\WINNT35\\SYSTEM32" : "C:\\WINDOWS\\SYSTEM"; }
// The version as GetVersion has it: the major in the low byte, the minor above.
inline unsigned Word() { return Nt ? 0x3303 : Me ? 0x5a04 : 0x0a04; }
// GetVersionEx, dwBuildNumber: major, minor and build.
inline unsigned Build() { return Nt ? 0x421 : Me ? 0x045a0bb8 : 0x040a08ae; }
// MS-DOS as INT 21h AX=3000h has it: 8.00 or 7.10, the major in the low byte.
// COMMAND.COM of each ends under any other.
inline unsigned Dos() { return Me ? 0x0008 : 0x0a07; }
// The same with the major first, the high word of the 16-bit GetVersion.
inline unsigned DosSwapped() { return Me ? 0x0800 : 0x070a; }
// USER.EXE's colours before WIN.INI or the registry name others, as 0xrrggbb.
// Set for Windows Me; for another Windows the table of src/user_draw.cpp.
inline unsigned Colors[29] = {};
}
