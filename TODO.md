# TODO: from Neo98 to NeoNT35

**WIP: this is not fully working yet.**

## Why this branch must not be merged into Neo98

NeoNT35 is meant to be its own program, in its own repository. It runs Windows
NT Workstation 3.51; Neo98 runs Windows 98. It started from neoME, the same
thing for Windows Me (branch `neome-do-not-merge-upstream`, whose `TODO.md`
has the history of that version).

It has its own name, folders and icon, and an installer for the CD of Windows
NT 3.51 only.

## How it works

The core of Neo98 is an implementation of the system of Windows 98: KERNEL32,
USER32, GDI32, ADVAPI32 and WINMM. The programs and the other libraries come
from the CD of Windows NT.

- **`NEONT35.DLL`** (`guest/neont35`) gives the functions Windows NT has and
  Windows 98 does not: the Unicode ones, the NT services NTDLL asks for, and
  the process block programs read directly. The core looks there first.
- **The tables of Windows NT** (code pages, languages, sort order, cursors,
  icons, menus, colours) are read from its `*.NLS` files and `WINSRV.DLL`
  (`tools/host_windows_data_nt.h`).
- **The registry** starts from the hives of the CD (`src/nt_registry_hive.h`),
  and the settings files go to the registry the way NT maps them
  (`src/nt_ini_mapping.h`).
- **Setup** (`tools/setup_winnt.py`) reads the CD image, unpacks every file and
  puts it where `TXTSETUP.SIF` says. It needs no QEMU, no other programs and
  no product key, and takes a few seconds. Program Manager gets its groups at
  the first start, from NT's own list.

- `[x]` done or checked, `[~]` works but not finished, `[ ]` not started

## Works

- [x] Installing from the original CD image with the app; all 1682 files are the same as in a separate extraction
- [x] Start without any file of Windows 98 or Me; Program Manager with its groups and icons
- [x] File Manager, Control Panel, Command Prompt, Notepad, Write (reading), Paintbrush, Calculator, Clock, Cardfile, Character Map, Solitaire, Minesweeper, FreeCell, Registry Editor, Performance Monitor, Windows Help, WINMSD
- [x] Calculator, Minesweeper and FreeCell of Windows Me

## Left to do

- [ ] Text typed into a new document in Write gets a wrong, tiny font
- [ ] Sound and media: Media Player, CD Player and Volume Control find no driver
- [ ] Services: Print Manager, ClipBook, User Manager, Event Viewer, Chat and Mail start, but say that a service is missing
- [ ] Backup and Terminal find no tape drive or serial port; Books Online asks where its files are; Disk Administrator does not get past its first check
- [ ] Look: windows have the frames of Windows 95; NT 3.51 looks like Windows 3.1. NT 3.51 has no Marlett font, so the signs on the buttons are drawn here (`src/frame_glyphs.h`)
- [ ] The log-on window, and the user and computer name (`Administrator` on `MACHINENAME`)
- [ ] Test Office from CD, and more programs from the time of Windows 98 and Me. Many ask for functions Windows NT 3.51 never had (Notepad, Paint and WordPad of Me do); those need a program made for 3.51, as on a real one
- [ ] Setup from a CD in the drive; now an image (ISO, or in a ZIP or 7z)
- [ ] Setup of the server version, other languages, and Service Pack 5
- [ ] Use an existing drive with Windows NT (the import knows 98 and Me only)
- [ ] The app starts setup with the Python of the Xcode Command Line Tools; a release has to bring its own
- [ ] Linux: the assistant and the package still install Windows Me (`tools/linux_setup.py`, `tools/linux_app.py`)
- [ ] `tools/setup_winme.py` and what only it uses can go
- [ ] The documents in `docs/` and the messages in Spanish still describe Neo98 or neoME
- [ ] Own repository, bundle identifier (now `local.neont35`) and address for updates

## Found on the way, and also in Neo98

- [x] 16-bit `TEXTMETRIC` had the order of the 32-bit one: overhang before the nine bytes instead of after them (`src/win98_win16_user.h`). Write read the space character, 32, as the overhang, took it off every width, and showed empty pages
