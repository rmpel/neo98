# TODO: from Neo98 to neoME

## Why this branch must not be merged into Neo98

neoME is meant to be its own program, in its own repository. It runs Windows
Millennium Edition; Neo98 runs Windows 98.

This branch turns Neo98 into neoME instead of adding ME beside 98. It reports
Windows 4.90 to every program, reads some tables at the places they have in
ME's files, and uses ME's colours, its own folders and its own app identity.
Merged into Neo98, it would break Windows 98.

It exists to show that ME can run on Neo98's core, and to collect what that
takes. The developer of Neo98 is welcome to look at it and decide what, if
anything, to do with it. Parts may be useful there once they follow the
Windows version on the drive.

## State

Windows ME (4.90.3000, English retail) installs in QEMU and starts: desktop,
Start menu, taskbar, Paint, and the welcome video in Media Player 7. The
installer in this branch cannot install ME yet; that was done with a separate
script. The existing tests have not been run on this branch.

- `[x]` done or checked, nothing left to do
- `[~]` works in this branch as a probe, still to be built properly
- `[ ]` not started

The `[~]` items of section 5 (installer) worked in that separate script and
are not in this branch.

## 1. Name and identity

- [x] **The name is neoME**: app, window titles, menus, setup assistant, messages, crash reports, device names in the Device Manager, System Properties, README
  - The documents in `docs/` still describe Neo98
- [x] Decided: neoME is a separate program
- [ ] Give it its own repository
- [ ] New icon: the background goes from Windows 98's teal to the distinctive blue of the Windows ME desktop, and the "98" in the little window becomes "ME"
  - The blue is `#3A6EA5`, the desktop colour in ME's own `USER.EXE`
  - The dark blue title bar and letters must stay readable on the blue background
  - The app icon is drawn by code: `build_icon` in `tools/mac_app.py`. Update `docs/images/icon.png` to match, and check the Linux icon
  - The same picture is drawn again for System Properties (`src/neo98_oem_logo.h`)
- [ ] New screenshots
- [~] Own bundle identifier, so both apps can be installed side by side (`tools/mac_app.py`, `tools/host_dock.mm`, `tools/host_game_machine.h`, `tools/host_game_menu.mm`). The probe uses `local.neome`; choose a real one
- [~] Own data, settings and log folders: `~/neoME`, `~/Library/Application Support/neoME`, `~/Library/Logs/neoME` (`tools/host_settings.h`, `tools/setup_win98.py`), and no moving of folders of Neo98 or its older name
- [~] The updater must not install a Neo98 release over neoME (`tools/update_app.py`); see below for its address
- [~] The Windows user is `neoME` and the computer `NEOME`, no longer `NEO98` (`answer_file` in `tools/setup_win98.py`)
  - Only for new installations: a drive that exists keeps "Log Off NEO98..."
  - Setup writes the user name into `USER.EXE`, so checksums recorded after installation depend on it (`USER_NAME_VARIANTS` in `tools/win98_c.py`)
  - Maybe let the user choose the name in the setup assistant
- [~] File names of the build: `neoME.app`, `neoME.dmg`, `neoME-x86_64.AppImage`, release workflow. The disk image and the Linux files have not been built yet
- [ ] Linux: `neo98.desktop`, `share/neo98` and `lib/neo98` still carry the old name and would clash with an installed Neo98
- [x] Decided: internal names stay (`neo98.py`, `NEO98_*`, `src/win98_*`, driver files, hardware identifiers, the log prefix `NEO98 HOST`). That keeps merging from Neo98 easy, and drives that exist keep working
- [ ] The updater still looks at the releases of Neo98 (`REPOSITORY` in `tools/update_app.py`). Builds that are no release do not look at all; change it before the first release
- [~] Texts that say "Windows 98": changed in the menu, the About panel and System Properties. Left: the setup assistant (it still installs 98 SE), game machines, error messages, and `ProductName` in `src/win98_kernel_misc.h`

## 2. Know which Windows is on the drive

- [ ] Detect 98 SE or ME from the installed files, in one place (`kernel_version` in `tools/win98_c.py` already does this for the Python tools)
- [~] Report 4.90.3000 (`src/win98_kernel.cpp`, `src/win98_kernel.h`, `src/ne_loader.cpp`). The probe hardcodes it; it must follow the detected version

## 3. Read ME's system files

- [~] Halftone palette (`GDI.EXE`), character set table (`GDI32.DLL`) and OEM strip table (`USER.EXE`) are at other places (`tools/host_windows_data.h`)
- [ ] Find those tables by pattern instead of by fixed offsets
- [~] `USER.EXE` has no dialog 200 (the "no mouse" message)
- [ ] `USER.EXE` has new dialogs 14 and 15 (hibernation)
- [~] More than 12 date or time formats in one locale (`tools/host_windows_locale.h`, `src/windows_runtime_locale.h`)
- [~] `GDI32.DLL`, with the TrueType driver, loads at BFF10000h instead of BFF20000h (`src/truetype_machine.cpp`)
- [~] **Registry: ME has a third file, `C:\WINDOWS\CLASSES.DAT`**, which holds everything below `HKLM\Software\CLASSES`. Neo98 loads only `SYSTEM.DAT` and `USER.DAT`, so most component registrations are missing and Explorer quits while creating the desktop (`src/registry_hives.h`, `src/registry.h`, `src/registry.cpp`, `tools/host_registry.h`)
- [ ] The same third file in game machines (`tools/host_game_machine.h`), hive replacement (`src/x86_registry_hives.cpp`) and `tools/import_registry.py`
- [~] Default colours: ME's `USER.EXE` has a new table (blue desktop `#3A6EA5`, window grey `#D4D0C8`); Neo98 has 98's built in (`src/user_draw.cpp`). Read it from the file
- [x] Thunk contracts between 32-bit and 16-bit DLLs: compared, no change needed

## 4. Windows functions that are new in ME

Used by ME's own programs, so first:

- [ ] KERNEL32: `EnumSystemGeoID`, `GetGeoInfoA`, `GetUserGeoID`, `SetUserGeoID` (Regional Settings)
- [ ] ADVAPI32: `CryptGetLocalKeyLimits` (the encryption providers)

The rest:

- [ ] KERNEL32: `GetGeoInfoW`, `OpenThread`, `EnumLanguageGroupLocalesA/W`, `EnumSystemLanguageGroupsA/W`, `EnumUILanguagesA/W`, `GetSystemDefaultUILanguage`, `GetUserDefaultUILanguage`, `IsValidLanguageGroup`
- [ ] USER32: `AllowSetForegroundWindow`, `GetMouseMovePointsEx`, `LockSetForegroundWindow`
Found missing during the first boot, none of them stopped it:

- [ ] 16-bit KERNEL: `GetTrueVersion`
- [ ] 16-bit MOUSE: `Inquire`
- [ ] `imm.dll` is not found by `grpconv.exe`; check whether 98 SE has the same
- [ ] `MSWEBAPI.DLL` is not found; check whether it matters

- [ ] Export ordinals: most of KERNEL32, USER32 and ADVAPI32 moved, so the ordinal tables need an ME version

## 5. Installer

- [ ] Recognize the ME CD: a profile in `tools/win98_isos.json`; its `SETUPPP.INF` has no `OS_VERSION`, so identify it another way
- [ ] Setup folder `WIN9X` instead of `WIN98`, and other cabinet names (boot files in `BASE2.CAB`, not `BASE5.CAB`)
- [~] The retail CD is not bootable: build the floppy with `WINBOOT.EBD` as `IO.SYS`
- [~] Take the FAT12 boot sector from ME's own `SYS.COM`; the bundled FreeDOS one hangs with ME
- [~] Leave out `HIMEM.SYS`; ME has a memory manager built in
- [~] ME's DOS cannot write to `COM1`: report progress with a small program that writes to the serial port itself
- [~] Write the partition start (2048) into the FAT32 boot sector's hidden sectors field; without it the first start from the hard disk hangs
- [~] Run QEMU with ACPI off (chosen as a precaution, not shown to be needed)
- [ ] ME's texts for the setup pages that are recognized on the screen
- [ ] Notice a hang during setup and say so, instead of waiting for the two hour limit
- [ ] Autostart cleanup for ME (`tools/win98_folder.py`)
- [ ] Without a settings file the app shows the setup assistant, even when `~/neoME/C` is there. For now `settings.ini` has to name the folder (`machine = ...`)
- [ ] Setup assistant texts and the "Use existing installation" route for ME

## 6. First boot in Neo98

- [~] Installation completes in QEMU
- [~] Import the drive with the existing tools
- [~] ME's own programs start and the first-logon jobs run to the end
- [~] Explorer, desktop icons, Start menu, taskbar and tray
- [~] The welcome video in Media Player 7
- [~] Paint opens
- [ ] Internet Explorer and Control Panel closed at once when started on their own; try them from the desktop
- [ ] Notepad, compressed folders
- [ ] Movie Maker, Help and Support
- [ ] System Restore and PC Health: support them or switch them off
- [ ] Hibernation: hide it or handle it
- [ ] DirectX, sound, DOS programs and games

Add what breaks here.

## 7. Tests and docs

- [ ] Run the existing tests on an ME drive and sort out which expect 98 SE only
- [ ] README, ARCHITECTURE.md and docs for ME
