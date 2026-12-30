# TODO: from Neo98 to neoME

## Why this branch must not be merged into Neo98

neoME is meant to be its own program, in its own repository. It runs Windows
Millennium Edition; Neo98 runs Windows 98.

This branch turns Neo98 into neoME instead of adding ME beside 98: its own
name, folders and app identity, and an installer for ME's CD only. The core
follows the Windows on the drive, and a Windows 98 installed by Neo98 still
runs with it (version, colours and MS-DOS version checked). Merged into Neo98
as it is, it would take away the name and the installer of Windows 98.

It exists to show that ME can run on Neo98's core, and to collect what that
takes. The developer of Neo98 is welcome to look at it and decide what, if
anything, to do with it.

## State

Windows ME (4.90.3000, English retail) installs from its CD with the setup
assistant's installer and starts: desktop, Start menu, taskbar, Paint, and the
welcome video in Media Player 7. Of the existing tests, only those of the
installer, the names and the packages have been run on this branch.

- `[x]` done or checked, nothing left to do
- `[~]` works in this branch as a probe, still to be built properly
- `[ ]` not started

## 1. Name and identity

- [x] **The name is neoME**: app, window titles, menus, setup assistant, messages, crash reports, device names in the Device Manager, System Properties, README
  - The documents in `docs/` still describe Neo98
- [x] Decided: neoME is a separate program
- [ ] Give it its own repository
- [x] New icon: a window with a dark blue "Me" on a glow of four colours, like ME's welcome screen. At 16 and 32 pixels only the letters, a window does not fit there
  - Drawn in three places: `draw_icon` in `tools/mac_app.py`, System Properties (`src/neo98_oem_logo.h`) and Linux (`ICON` in `tools/linux_app.py`)
  - ME's own logo green is `#66CC33`; it was too pale to read at small sizes
- [ ] New screenshots
- [~] Own bundle identifier, so both apps can be installed side by side (`tools/mac_app.py`, `tools/host_dock.mm`, `tools/host_game_machine.h`, `tools/host_game_menu.mm`). The probe uses `local.neome`; choose a real one
- [~] Own data, settings and log folders: `~/neoME`, `~/Library/Application Support/neoME`, `~/Library/Logs/neoME` (`tools/host_settings.h`, `tools/setup_winme.py`), and no moving of folders of Neo98 or its older name
- [~] The updater must not install a Neo98 release over neoME (`tools/update_app.py`); see below for its address
- [x] The Windows user is `neoME` and the computer `NEOME`, no longer `NEO98` (`answer_file` in `tools/setup_winme.py`)
  - Only for new installations: a drive that exists keeps "Log Off NEO98..."
  - Setup writes the user name into `USER.EXE`, so checksums recorded after installation depend on it (`USER_NAME_VARIANTS` in `tools/win98_c.py`)
  - Maybe let the user choose the name in the setup assistant
- [~] File names of the build: `neoME.app`, `neoME.dmg`, `neoME-x86_64.AppImage`, release workflow. The disk image and the Linux files have not been built yet
- [ ] Linux: `neo98.desktop`, `share/neo98` and `lib/neo98` still carry the old name and would clash with an installed Neo98
- [x] Decided: internal names stay (`neo98.py`, `NEO98_*`, `src/win98_*`, driver files, hardware identifiers, the log prefix `NEO98 HOST`). That keeps merging from Neo98 easy, and drives that exist keep working
- [x] `tools/setup_win98.py` is now `tools/setup_winme.py`, for it installs only Windows Me. An exception to the line above; changes Neo98 makes to its `setup_win98.py` have to be merged into it (git follows the rename)
- [ ] Neo98 installs Windows 98 without QEMU since 0.2.43, with Windows' own Setup engine (`tools/direct_setup.py` there). It is written for the CD, INFs and registry of 98, so neoME left it out and installs in QEMU as before. A version for ME would shorten the installation to a few minutes
- [ ] The updater still looks at the releases of Neo98 (`REPOSITORY` in `tools/update_app.py`). Builds that are no release do not look at all; change it before the first release
- [~] Texts that say "Windows 98": changed in the menu, the About panel and System Properties. Left: game machines, error messages, and `ProductName` in `src/win98_kernel_misc.h`

## 2. Know which Windows is on the drive

- [x] Detect 98 SE or ME from the installed files, in one place: `src/windows_version.h`, set by `tools/host_windows_data.h` from the version of `KERNEL32.DLL`
- [x] Report 4.90.3000 on ME and 4.10.2222 on 98, to 32-bit, 16-bit and DOS programs. Programs ME's `WIN.INI` marks with `0x00080000` get 4.10, as from ME itself
- [x] MS-DOS 8.00 on ME, 7.10 on 98. The MS-DOS Prompt closed at once on ME: its `COMMAND.COM` ends under any other version

## 3. Read ME's system files

- [~] Halftone palette (`GDI.EXE`), character set table (`GDI32.DLL`) and OEM strip table (`USER.EXE`) are at other places (`tools/host_windows_data.h`)
- [ ] Find those tables by pattern instead of by fixed offsets
- [~] `USER.EXE` has no dialog 200 (the "no mouse" message)
- [ ] `USER.EXE` has new dialogs 14 and 15 (hibernation)
- [~] More than 12 date or time formats in one locale (`tools/host_windows_locale.h`, `src/windows_runtime_locale.h`)
- [~] `GDI32.DLL`, with the TrueType driver, loads at BFF10000h instead of BFF20000h (`src/truetype_machine.cpp`)
- [~] **Registry: ME has a third file, `C:\WINDOWS\CLASSES.DAT`**, which holds everything below `HKLM\Software\CLASSES`. Neo98 loads only `SYSTEM.DAT` and `USER.DAT`, so most component registrations are missing and Explorer quits while creating the desktop (`src/registry_hives.h`, `src/registry.h`, `src/registry.cpp`, `tools/host_registry.h`)
- [ ] The same third file in game machines (`tools/host_game_machine.h`), hive replacement (`src/x86_registry_hives.cpp`) and `tools/import_registry.py`
- [x] `LOCALE.NLS`: a record has one more value, `LOCALE_IDIGITSUBSTITUTION`, and what follows stands two characters later (`tools/host_windows_locale.h`). Read as 98's, no program got a date and amounts had one decimal
- [ ] `GetLocaleInfoA` does not answer `LOCALE_IDIGITSUBSTITUTION` (1014h) itself
- [x] Network: ME has Client for Microsoft Networks instead of Family Logon, and an NDIS 5 `NETAMD.INF`. The network card was left out without a message, and Internet Explorer began with the Internet Connection Wizard (`src/registry_hives.h`, `tools/network_setup.py`)
- [ ] `tools/test_registry_hives_native.py` does not know `CLASSES.DAT` and the ME hives without a CD-ROM drive: 6 of its 18 checks fail on ME, though both imports are equal
- [ ] `tools/test_locale_formats_host.py` expects 98's German short dates; ME's list begins with one more, `dd.MM.yyyy`
- [x] Default colours: ME's come from its `USER.EXE`, 98's stay built in (`src/user_draw.cpp`)
- [x] Thunk contracts between 32-bit and 16-bit DLLs: compared, no change needed

## 4. Windows functions that are new in ME

Used by ME's own programs, so first:

- [x] KERNEL32: `EnumSystemGeoID`, `GetGeoInfoA`, `GetUserGeoID`, `SetUserGeoID` (Regional Settings), from ME's `GEO.NLS`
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

Done, and proven with one complete installation from the retail CD (32 minutes):

- [x] Recognize the ME CD by its system files (`tools/win98_isos.json`); it names neither version nor language. A Windows 98 CD gets a message of its own
- [x] Setup folder `WIN9X`, ME's cabinet names, and `CATALOG.CAB`, which is no cabinet
- [x] Always a boot floppy made of files of the CD (`tools/win98_boot.py`): `WINBOOT.EBD` as `IO.SYS`, the boot sector out of `SYS.COM`, no `HIMEM.SYS`. The FreeDOS boot sector of Neo98 is gone
- [x] No `SYS C:`: ME's refuses an empty drive, Setup makes C: bootable itself
- [x] `SAY.COM` for the progress reports; ME's DOS cannot write to `COM1`
- [x] The partition start in the FAT32 boot sector's hidden sectors field; without it the first start from the hard disk hangs
- [x] QEMU with ACPI off (a precaution, not shown to be needed)
- [x] ME's texts for the setup pages. None of the pages came up in the test, the answer file covers them
- [x] A hang ends the installation after 5 minutes without a disk write (47 seconds was the longest pause)
- [x] Without a settings file the app uses `~/neoME` when Windows is there
- [x] Texts of the setup assistant
- [x] The logon refused its own empty password for a user name with small letters (`StartPasswordList` in `src/x86_shell.cpp`). Neo98 has the same error, it only never shows with the name NEO98

Left:

- [ ] Other CDs: OEM, other languages, Upgrade. Each needs its own checksums and a test
- [ ] "Use existing installation" with the ME of a real PC has not been tried
- [x] New installations have System Restore switched off, with ME's own switch (`system_restore_off` in `tools/setup_winme.py`). Its first restore point held up the desktop: the first taskbar came after 77 seconds, now after 30
- [ ] Autostart cleanup for ME (`tools/win98_folder.py`)
- [ ] The setup assistant on Linux: texts changed, never built or run

## 6. First boot in Neo98

- [~] Installation completes in QEMU
- [~] Import the drive with the existing tools
- [~] ME's own programs start and the first-logon jobs run to the end
- [~] Explorer, desktop icons, Start menu, taskbar and tray
- [~] The welcome video in Media Player 7
- [~] Paint opens
- [x] Internet Explorer and Control Panel from the desktop: both work, with 14 items of Control Panel opened. RetroZilla 2.3 installs and opens https pages
- [ ] Notepad, compressed folders
- [ ] Movie Maker, Help and Support
- [ ] System Restore: off in new installations. Does it work when somebody turns it on? Imported drives keep their setting
- [ ] PC Health (`PCHSchd` in `Run`): support it or switch it off
- [ ] Hibernation: hide it or handle it
- [ ] DirectX, sound, DOS programs and games
- [ ] Keyboard input after loading a saved session: the simulated keys of a test do nothing, on 98 and in older builds too. Check whether real keys work

Add what breaks here.

## 7. Tests and docs

- [ ] Run the existing tests on an ME drive and sort out which expect 98 SE only
- [ ] README, ARCHITECTURE.md and docs for ME
