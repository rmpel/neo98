# TODO: from Neo98 to Neo2000

**WIP: this is not fully working yet.**

## Why this branch must not be merged into Neo98

Neo2000 is meant to be its own program, in its own repository. It runs Windows
2000 Professional; Neo98 runs Windows 98. It started from NeoNT4, the same
thing for Windows NT 4.0 (branch `neont4-do-not-merge-upstream`), which came
from NeoNT35 and neoME. Their `TODO.md` files have the history. The name is a
proposal.

## How it works

As NeoNT4: the core of Neo98 plays the system, and the programs and the other
libraries come from the CD. What differs for 2000:

- **`NEONT4.DLL`** (`guest/neont4`, the name is still that of NeoNT4) gives the
  functions Windows 98 does not have; `nt5.h` holds what 2000 adds, the text
  files the simple cases. `NTDLL.DLL` of the CD is loaded, and its functions
  that need NT's kernel are led to the layer.
- **Setup** (`tools/setup_winnt.py`) reads the INF files of the CD
  (`tools/nt_inf.py`) and writes the registry as hives (`tools/nt_hive.py`).
- **`LINKS.EXE`** (`guest/neont4/links.c`) registers about 300 libraries at the
  first start, makes the shortcuts, and restarts. That takes about 80 seconds.

- `[x]` done or checked, `[~]` works but not finished, `[ ]` not started

## Works

- [x] Installing Professional from the CD image, also from the disc with four versions
- [x] First start to the desktop, with "Getting Started with Windows 2000"
- [x] Start menu, taskbar, My Computer, Control Panel (21 items); Shut Down with log off, shut down and restart
- [x] Command Prompt, Paint, Notepad, Task Manager, winver
- [x] System, Display, Mouse, Date/Time, Regional, Sounds and Internet Options
- [x] Display Properties changes the screen size
- [x] The user is the administrator, with the groups and rights of one
- [x] Internet Explorer shows a local page; Computer Management opens

## Left to do

- [~] Add/Remove Programs opens, but without its styling and pictures
- [ ] Services and the event log: Windows 98 has only empty functions for them
- [ ] Not registered: DRMCLIEN, QMGR, ACTIVEDS, MNMSRVC, NetMeeting, IVFSRC; NTMSSVC hangs
- [ ] The desktop lacks Internet Explorer and My Network Places; Quick Launch shows one plain icon
- [ ] Task Manager: processor time and memory of each process are 0
- [ ] `NtConnectPort` and `NtPowerInformation`; named pipes, `SetWorldTransform`
- [ ] Sound and media, networking, printing
- [ ] Test Office from CD, and programs from the time of Windows 98 and Me
- [ ] The server versions, other languages, a CD without service pack
- [ ] Setup from a CD in the drive
- [ ] The regression tests
- [ ] Linux: the assistant and the package still install Windows Me
- [ ] Bundle identifier and address for updates

## Found on the way, and also in Neo98

- [x] `LoadImage` with `LR_LOADTRANSPARENT` took the first byte of a run-length bitmap for its first pixel (`src/x86_image.cpp`)
- [x] The space around a centred picture in a static control had red and blue swapped (`src/user.cpp`)

## Found on the way, and also in NeoNT4

- [x] Code pages were looked for in `C:\WINDOWS\SYSTEM`, and in the layout of Windows 98
- [x] No loader lock in the process block, 80 instead of 1088 TLS slots, no `NtMapViewOfSection`, no `ReadFile` at a place of an ordinary file
- [ ] To check there: the table of lowercase letters, `TryEnterCriticalSection`, `IsWindowUnicode`, display modes
