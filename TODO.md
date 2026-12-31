# TODO: from Neo98 to NeoNT4

**WIP: this is not fully working yet.**

## Why this branch must not be merged into Neo98

NeoNT4 is meant to be its own program, in its own repository. It runs Windows
NT Workstation 4.0; Neo98 runs Windows 98. It started from NeoNT35, the same
thing for Windows NT 3.51 (branch `neont35-do-not-merge-upstream`), which came
from neoME (branch `neome-do-not-merge-upstream`). Their `TODO.md` files have
the history.

## How it works

As NeoNT35: the core of Neo98 plays the system, and the programs and the other
libraries come from the CD of Windows NT. What differs for 4.0:

- **`NEONT4.DLL`** (`guest/neont4`) gives the functions Windows NT has and
  Windows 98 does not; `nt4.h` holds what 4.0 adds. The core looks there first.
- **Setup** (`tools/setup_winnt.py`) also carries out the INF files of the CD
  (`tools/nt_inf.py`): files, registry values and shortcuts.
- **`LINKS.EXE`** (`guest/neont4/links.c`) makes the shortcuts of the Start
  menu at the first start.
- **The shell** is `EXPLORER.EXE`. There is no service manager; the layer
  answers as if the services have started, or are not there.

- `[x]` done or checked, `[~]` works but not finished, `[ ]` not started

## Works

- [x] Installing from the CD image with the script, without a product key
- [x] The desktop, Start menu and taskbar; My Computer, folder windows and Windows NT Explorer
- [x] Control Panel with its 28 items; System and Display open, and a
  change of the screen size works
- [x] Command Prompt, WordPad, Paint, Notepad, Calculator, Minesweeper, File Manager, Windows Help

## Left to do

- [x] The app and its setup assistant
- [x] Task Manager opens; its processes and memory show
- [ ] Task Manager: Applications stays empty, and the processor time and the
  memory of each process are 0, as the core does not measure them
- [ ] The app renews NEONT4.DLL on a drive that an older build made, but not the
  registry values Setup writes
- [x] TrueType fonts: Windows 98 has its font driver in GDI32.DLL, NT in
  WIN32K.SYS, so FreeType does it here (`src/truetype_freetype.cpp`). On the
  17 fonts of NT 99 % of the pixels are those of the driver of Windows 98
- [ ] The font viewer (FONTVIEW.EXE) says that a TrueType file is not a valid font
- [ ] TrueType: slanted and turned text differs a little more from the original
- [x] The five 3D screen savers, on the OpenGL driver of the core
- [ ] Services and the event log: Windows 98 has only empty functions for them
  (`OpenSCManager`, `RegisterEventSource`...); also `ArcTo`, `PolyDraw`, `SetWorldTransform`, named pipes
- [ ] The picture in System Properties has a pink background
- [ ] `RTUTILS.DLL` (dial-up networking) and `MOUSE.DLL` (Control Panel) are not found
- [ ] Sound and media
- [ ] The other Control Panel items, the administrative tools and the services
- [ ] Test Office from CD, and programs from the time of Windows 98 and Me
- [ ] The rest of the regression tests
- [ ] Setup from a CD in the drive; the server version, other languages and service packs
- [ ] Linux: the assistant and the package still install Windows Me
- [ ] An icon of its own; bundle identifier and address for updates
- [ ] Take the fixes that also help over to NeoNT35: Unicode notifications (`WM_NOTIFYFORMAT`), the start-up title, `NtCreateFile`

## Found on the way, and also in Neo98

- [x] 16-bit `TEXTMETRIC` had the order of the 32-bit one: overhang before the nine bytes instead of after them (`src/win98_win16_user.h`). Write read the space character, 32, as the overhang, took it off every width, and showed empty pages
- [x] OpenGL contexts of one window had a picture each instead of the one of the window: the pipes of 3D Pipes with several pipes flashed in turn (`src/opengl_context.cpp`, branch `fix/opengl-window-buffers`)
