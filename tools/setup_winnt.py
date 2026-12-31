#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install Windows 2000 Professional from its original CD (or an image of it).

    python3 tools/setup_winnt.py --iso ISO --target FOLDER [--user] [--work FOLDER]

The setup of Windows 2000 unpacks files, puts them where TXTSETUP.SIF says and
makes the registry out of the lists in its INF files (tools/nt_inf.py). This
does the same without starting it, so it needs no QEMU. The DLLs that register
themselves do so at the first start (guest/neont4/links.c). The files are LZX
cabinets, which bsdtar of the Mac unpacks (libarchive on Linux).

Every step prints one `setup: ...` line. Exit code 0 when drive C: is ready,
2 when cancelled, 1 for every failure; an unfinished folder is removed.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nt_hive  # noqa: E402
import nt_inf  # noqa: E402
import win98_c  # noqa: E402
import win98_folder  # noqa: E402
import win98_source  # noqa: E402

SECTOR = 2048
ROOT = "WINNT"
SPACE = 1500 << 20
# Files of the CD the installation cannot do without.
NEEDED = ("TXTSETUP.SIF", "NTDLL.DLL", "SYSSETUP.INF", *nt_inf.HIVES)
# The drivers, and what a service pack has newer of them.
CABINETS = ("DRIVER.CAB", "SP1.CAB", "SP2.CAB", "SP3.CAB", "SP4.CAB")
FILES = Path(__file__).resolve().parents[1]


# --- The CD ---------------------------------------------------------------

def read_folder(image, lba, size):
    """{UPPERCASE NAME: (LBA, size, is a folder)} of one ISO9660 directory."""
    image.seek(lba * SECTOR)
    data, at, found = image.read(size), 0, {}
    while at < len(data):
        length = data[at]
        if not length:
            at = (at // SECTOR + 1) * SECTOR
            continue
        entry = data[at:at + length]
        at += length
        if len(entry) < 34 or entry[33:33 + entry[32]] in (b"\0", b"\1"):
            continue
        name = entry[33:33 + entry[32]].decode("latin-1").upper().split(";")[0].rstrip(".")
        if "/" in name or "\\" in name:
            raise RuntimeError("The CD has a file name that is not valid.")
        found[name] = (*struct.unpack_from("<I4xI", entry, 2), bool(entry[25] & 2))
    return found


def open_cd(image):
    """The files of \\I386 of a Windows 2000 Professional CD."""
    image.seek(16 * SECTOR)
    volume = image.read(SECTOR)
    if volume[:6] != b"\1CD001":
        raise RuntimeError("This is not an image of a CD.")
    label = volume[40:72].decode("latin-1").strip()
    root = read_folder(image, *struct.unpack_from("<I4xI", volume, 158))
    # The CD of Professional, or the one with all four editions of 2000 on it.
    for path in (("I386",), ("ROOT", "W2KP", "I386")):
        files = root
        for name in path:
            files = read_folder(image, *files[name][:2]) if name in files and files[name][2] else {}
        if "TXTSETUP.SIF" in files:
            return label, {name: entry for name, entry in files.items() if not entry[2]}
    other = "Windows Me" if "WIN9X" in root else "Windows 98" if "WIN98" in root else None
    raise RuntimeError(f"This is a {other} CD; Neo2000 installs Windows 2000 Professional." if other else
                       "This CD has no I386 folder with TXTSETUP.SIF; expected a Windows 2000 Professional CD.")


# --- The cabinets ---------------------------------------------------------

def unpacker():
    """The bsdtar that reads cabinets."""
    for name in ("/usr/bin/bsdtar", "bsdtar"):
        if tool := shutil.which(name):
            return tool
    raise RuntimeError("bsdtar is missing; install the package libarchive-tools.")


def unpack(tool, data):
    """(name, bytes) of the file in a cabinet with one file."""
    header = struct.unpack_from("<I", data, 16)[0]
    size = struct.unpack_from("<I", data, header)[0]
    name = data[header + 16:data.index(b"\0", header + 16)].decode("latin-1").upper()
    done = subprocess.run([tool, "-xOf", "-"], input=data, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, close_fds=False)
    if done.returncode or len(done.stdout) != size:
        raise ValueError("damaged cabinet")
    return name, done.stdout


def unpack_all(tool, data):
    """{NAME: bytes} of a cabinet with many files."""
    with tempfile.TemporaryDirectory() as folder:
        if subprocess.run([tool, "-xf", "-", "-C", folder], input=data, capture_output=True).returncode:
            raise ValueError("damaged cabinet")
        return {p.name.upper(): p.read_bytes() for p in Path(folder).iterdir() if p.is_file() and not p.is_symlink()}


# --- Where the files go ---------------------------------------------------

def layout(text):
    """(folders, [(file, folder, new name)]) from TXTSETUP.SIF."""
    sections, name = {}, None
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("["):
            name = line[1:line.index("]")].lower()
        elif line and line[0] != ";" and name:
            sections.setdefault(name, []).append(line)
    texts = {}
    for line in sections.get("strings", []):
        key, _, value = line.partition("=")
        texts[key.strip().lower()] = value.strip().strip('"')
    for lines in sections.values():
        lines[:] = [re.sub("%([^%]+)%", lambda m: texts.get(m[1].lower(), m[0]), line) for line in lines]
    folders = {}
    for line in sections["winntdirectories"]:
        key, value = line.split("=", 1)
        folders[key.strip()] = value.strip().strip('"').strip("\\").replace("\\", "/")
    # Common files first, then those of the processor. After the folder come what
    # an upgrade and the text part of Setup do with the file, and its new name.
    # The parts Setup lets the user choose (games, wallpaper) are placed too.
    places = []
    for line in sections["sourcedisksfiles"] + sections["sourcedisksfiles.x86"]:
        key, value = (part.strip() for part in line.split("=", 1))
        value = [part.strip() for part in value.split(",")] + [""] * 12
        if value[7] in folders:
            places.append((key.upper(), folders[value[7]], value[10].strip('"').upper() or key.upper(), value[9] == "3"))
    return folders, places


def display_values():
    """The display card the way the kernel and a video driver of NT record it.

    Display Properties finds it by the device of DISPLAY1 (N_QueryDosDeviceW of
    guest/neont4). FRAMEBUF.DLL is the driver NT has for a plain frame buffer.
    """
    service = "HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Services\\neont4"
    card = service + "\\Device0"
    def value(path, name, kind, data):
        return win98_folder.journal_record(3, path, name) + struct.pack("<II", kind, len(data)) + data
    number = lambda n: struct.pack("<I", n)
    wide = lambda text: (text + "\0").encode("utf-16-le")
    drivers = "HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers"
    return [
        # The CD asks for a word about the new display at the first look.
        win98_folder.journal_record(2, drivers + "\\DetectDisplay"), win98_folder.journal_record(2, drivers + "\\NewDisplay"),
        string_value("HKEY_LOCAL_MACHINE\\HARDWARE\\DEVICEMAP\\VIDEO", "\\Device\\Video0",
                     "\\REGISTRY\\Machine\\System\\CurrentControlSet\\Services\\neont4\\Device0"),
        string_value(service, "Group", "Video"),
        string_value(service, "ImagePath", "System32\\DRIVERS\\neont4.sys"),
        value(service, "Type", 4, number(1)), value(service, "Start", 4, number(1)), value(service, "ErrorControl", 4, number(0)),
        string_value(card, "Device Description", "Neo2000 Display Adapter"),
        value(card, "InstalledDisplayDrivers", 7, b"framebuf\0\0"),
        value(card, "HardwareInformation.ChipType", 3, wide("Neo2000")),
        value(card, "HardwareInformation.DacType", 3, wide("Neo2000")),
        value(card, "HardwareInformation.AdapterString", 3, wide("Neo2000 Display Adapter")),
        value(card, "HardwareInformation.BiosString", 3, wide("Neo2000")),
        value(card, "HardwareInformation.MemorySize", 4, number(16 << 20)),
    ]


def service_pack(files):
    """The service pack on the CD, by the number its cabinet has."""
    found = [name for name in files if re.fullmatch(r"SP[1-9]\.CAT", name)]
    return f"Service Pack {max(found)[2]}" if found else ""


def owner():
    """The name of the person at this computer, for "Registered to"."""
    try:
        import pwd
        user = pwd.getpwuid(os.getuid())
        name = user.pw_gecos.split(",")[0].strip() or user.pw_name
        return name.encode("cp1252", "replace").decode("cp1252")
    except (ImportError, KeyError):
        return "User"


def string_value(path, name, value):
    data = value.encode("cp1252") + b"\0"
    return win98_folder.journal_record(3, path, name) + struct.pack("<II", 1, len(data)) + data


PROFILE_FOLDERS = ("Application Data", "Cookies", "Desktop", "Favorites", r"Local Settings\Application Data", r"Local Settings\Temp",
                   r"Local Settings\History", r"Local Settings\Temporary Internet Files", r"My Documents\My Pictures", "NetHood",
                   "PrintHood", "Recent", "SendTo", r"Start Menu\Programs\Startup", "Templates")


def place(folder, path):
    """The file on the new drive for C:\\... , in the folders that are there
    under any spelling; those that are not are made. A last part of "." gives
    the folder itself."""
    *parents, leaf = path.split("\\")[1:]
    for name in parents:
        same = [p for p in folder.iterdir() if p.name.upper() == name.upper()]
        folder = same[0] if same else folder / name
        folder.mkdir(exist_ok=True)
    if leaf == ".":
        return folder
    return next((p for p in folder.iterdir() if p.name.upper() == leaf.upper()), folder / leaf)


RASTER_FONTS = {"SSERIFE.FON": "MS Sans Serif 8,10,12,14,18,24 (VGA res)", "SERIFE.FON": "MS Serif 8,10,12,14,18,24 (VGA res)",
                "COURE.FON": "Courier 10,12,15 (VGA res)", "SYMBOLE.FON": "Symbol 8,10,12,14,18,24 (VGA res)",
                "SMALLE.FON": "Small Fonts (VGA res)", "ROMAN.FON": "Roman (All res)", "SCRIPT.FON": "Script (All res)",
                "MODERN.FON": "Modern (All res)"}


def truetype_name(data):
    """The full name (4) in the name table of a TrueType file."""
    for i in range(struct.unpack_from(">H", data, 4)[0]):
        tag, _, at, _ = struct.unpack_from(">4sIII", data, 12 + i * 16)
        if tag == b"name":
            count, text = struct.unpack_from(">HH", data, at + 2)
            for k in range(count):
                platform, _, language, name, length, offset = struct.unpack_from(">6H", data, at + 6 + k * 12)
                if (platform, language, name) == (3, 0x409, 4):
                    return data[at + text + offset:at + text + offset + length].decode("utf-16be")
    return None


def font_list(files, have):
    """The fonts as Setup registers them: a TrueType file by the name in it."""
    for file in sorted(have):
        if file in RASTER_FONTS:
            yield RASTER_FONTS[file], file
        elif file.endswith(".TTF") and file in files and file != "MARLETT.TTF" and (name := truetype_name(files[file])):
            yield name + " (TrueType)", file


def guest_file(name):
    for folder in (FILES / "guest-programs", FILES / "build/neont4-dll"):
        if (folder / name).is_file():
            return (folder / name).read_bytes()
    raise RuntimeError(f"{name} is missing; build Neo2000 first (guest/neont4/build.sh).")


def install(iso, folder, digest):
    with iso.open("rb") as image:
        label, cd = open_cd(image)

        def raw(name):
            lba, size, _ = cd[name]
            image.seek(lba * SECTOR)
            data = image.read(size)
            if len(data) != size:
                raise RuntimeError(f"The image ends before the end of {name}; it is not complete.")
            return data

        print("setup: unpacking the files of the CD", flush=True)
        tool, files, damaged, shown = unpacker(), {}, [], -1

        def single(name):
            data = raws[name]
            # A cabinet of one file is that file; one of more stays as it is.
            if data[:4] == b"MSCF" and struct.unpack_from("<H", data, 28)[0] == 1:
                try:
                    return unpack(tool, data)
                except (ValueError, IndexError, struct.error):
                    return name, None
            return name, data

        order = sorted(cd)
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as pool:
            for start in range(0, len(order), 200):
                raws = {name: raw(name) for name in order[start:start + 200]}
                for name, data in pool.map(single, list(raws)):
                    if data is None:
                        damaged.append(name)
                    else:
                        files[name] = data
                percent = start * 70 // len(cd)
                if percent != shown:
                    shown = percent
                    print(f"progress: {percent}", flush=True)
        for name in CABINETS:
            if name in files:
                for file, data in unpack_all(tool, files.pop(name)).items():
                    if name != "DRIVER.CAB" or file not in files:
                        files[file] = data
    damaged = [name for name in damaged if not name.startswith("IIS")]  # the web server is not installed
    if damaged:
        raise RuntimeError("These files of the CD cannot be read: " + ", ".join(damaged[:8]))
    missing = [name for name in NEEDED if name not in files]
    if missing:
        raise RuntimeError("The CD lacks " + ", ".join(missing) + "; expected Windows 2000 Professional.")
    if "5.00.2195".encode("utf-16le") not in files["NTDLL.DLL"]:
        raise RuntimeError("This is another version of Windows NT; Neo2000 needs Windows 2000.")

    print("setup: copying Windows NT", flush=True)
    folders, places = layout(files["TXTSETUP.SIF"].decode("latin-1"))
    root = folder / ROOT
    names = {}  # one spelling per folder, upper case as Setup writes them
    for path in folders.values():
        names[path.upper()] = root / path.upper()
        names[path.upper()].mkdir(parents=True, exist_ok=True)
    absent = []
    for key, path, name, chosen in places:
        if key in CABINETS:
            continue        # their files are in place; Windows keeps them for new hardware
        if key not in files:
            # A few of the parts to choose are named but not on the CD.
            if not chosen:
                absent.append(key)
            continue
        (names[path.upper()] / name).write_bytes(files[key])
    if absent:
        raise RuntimeError("The CD lacks files Windows NT needs: " + ", ".join(absent[:8]))
    system32 = root / "SYSTEM32"
    # Setup leaves this display driver on the CD; the core reads its colours.
    if "VGA256.DLL" in files:
        (system32 / "VGA256.DLL").write_bytes(files["VGA256.DLL"])
    for name in ("KERNEL32.DLL", "USER32.DLL", "WINSRV.DLL", "VGA256.DLL", "UNICODE.NLS"):
        if not (system32 / name).is_file():
            raise RuntimeError(f"{name} was not installed; expected Windows 2000 Professional.")
    (system32 / "CONFIG").mkdir(parents=True, exist_ok=True)
    (root / "TEMP").mkdir(exist_ok=True)
    print("progress: 90", flush=True)

    print("setup: adding Neo2000's own files", flush=True)
    for name in ("NEONT4.DLL", "LINKS.EXE"):
        (system32 / name).write_bytes(guest_file(name))
    present = {p.name.upper() for p in root.rglob("*") if p.is_file()}
    copies, values, links, folders, register = nt_inf.parts(files)
    for source, path in copies:
        if source in files:
            place(folder, path).write_bytes(files[source])
    for profile in (nt_inf.PROFILE, r"C:\Documents and Settings\Default User", nt_inf.COMMON):
        for name in PROFILE_FOLDERS if profile != nt_inf.COMMON else ("Desktop", r"Start Menu\Programs\Startup"):
            place(folder, f"{profile}\\{name}\\.").mkdir(exist_ok=True)
    for path in folders:
        place(folder, path + "\\.").mkdir(exist_ok=True)
    lines = ["\t".join(link) for link in links]
    (system32 / "LINKS.TXT").write_bytes("\n".join([*lines, ""]).encode("cp1252"))
    (system32 / "DLLS.TXT").write_bytes("\n".join(["\t".join(dll) for dll in register] + [""]).encode("cp1252"))
    fonts = "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"
    records = [string_value(fonts, name, file) for name, file in font_list(files, present)]
    registry = nt_hive.Registry()
    for value in [*nt_inf.hives(files), *values]:
        registry.add(*value)
    # What the network and video parts of Setup write.
    registry.add(r"HKLM\SYSTEM\CurrentControlSet\Control\NetworkProvider\HwOrder", "ProviderOrder", 1, "")
    registry.add(r"HKLM\SYSTEM\CurrentControlSet\Control\NetworkProvider\Order", "ProviderOrder", 1, "")
    registry.add(r"HKLM\SYSTEM\CurrentControlSet\Control", "Current User", 1, "Administrator")
    registry.add(r"HKLM\SYSTEM\CurrentControlSet\Control\ComputerName\ComputerName", "ComputerName", 1, "NEO2000")
    registry.add(r"HKLM\SYSTEM\CurrentControlSet\Control\ComputerName\ActiveComputerName", "ComputerName", 1, "NEO2000")
    version = r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion"
    for name, value in (("CurrentVersion", "5.0"), ("CurrentBuildNumber", "2195"), ("ProductName", "Microsoft Windows 2000"),
                        ("CSDVersion", service_pack(files)), ("SystemRoot", r"C:\WINNT"), ("PathName", r"C:\WINNT"),
                        ("CurrentType", "Uniprocessor Free"), ("RegisteredOwner", owner()), ("RegisteredOrganization", "")):
        registry.add(version, name, 1, value)
    registry.add(version + r"\Winlogon", "DefaultUserName", 1, "Administrator")
    registry.add(version + r"\ProfileList", "ProfilesDirectory", 2, r"%SystemDrive%\Documents and Settings")
    registry.add(version + r"\ProfileList", "AllUsersProfile", 1, "All Users")
    registry.add(version + r"\ProfileList", "DefaultUserProfile", 1, "Default User")
    windows = r"HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion"
    registry.add(windows, "ProgramFilesDir", 1, r"C:\Program Files")
    registry.add(windows, "CommonFilesDir", 1, r"C:\Program Files\Common Files")
    registry.add(windows, "ProgramFilesPath", 2, "%ProgramFiles%")
    for hive in registry.hives:
        (system32 / "CONFIG" / hive).write_bytes(registry.file(hive))
    records += display_values()
    win98_c.journal(folder).write_bytes(win98_folder.journal_bytes(records, b""))
    (folder / win98_c.SIDECAR).write_text("# NEO98 volume index 1: flags\tattributes\tcdate,ctime,chundredths\talias\tname\n")
    print("setup: recording checksums", flush=True)
    count = win98_c.write_checksums(folder)
    (folder / win98_c.MARKER).write_text(json.dumps({
        "iso": {"name": "Windows 2000 Professional", "size": iso.stat().st_size, "sha256": digest, "label": label},
        "created": time.strftime("%Y-%m-%dT%H:%M:%S"), "checksums": count}, indent=2) + "\n")
    print("progress: 100", flush=True)


def setup(source, folder):
    if win98_c.ready(folder):
        print(f"Windows NT is already installed in {folder}")
        return 0
    if folder.exists() and (not folder.is_dir() or any(p.name != ".DS_Store" for p in folder.iterdir())):
        raise RuntimeError(f"{folder} is not empty; choose another install location")
    near = folder
    while not near.exists():
        near = near.parent
    if shutil.disk_usage(near).free < SPACE:
        raise RuntimeError(f"Not enough free disk space to install Windows NT: {SPACE >> 20} MiB required.")
    # A new folder beside it, renamed at the end: a stop never leaves half a drive.
    unfinished = folder.with_name(folder.name + ".unfinished")
    journals = win98_c.journal(unfinished), win98_c.journal(folder)
    shutil.rmtree(unfinished, ignore_errors=True)
    unfinished.mkdir(parents=True)
    try:
        with win98_source.installation_iso(source) as iso:
            print("setup: checking the CD", flush=True)
            digest = hashlib.sha256()
            with iso.open("rb") as stream:
                while chunk := stream.read(1 << 20):
                    digest.update(chunk)
            install(iso, unfinished, digest.hexdigest())
        if folder.exists():
            (folder / ".DS_Store").unlink(missing_ok=True)
            folder.rmdir()
        journals[0].rename(journals[1])
        unfinished.rename(folder)
    except BaseException:
        shutil.rmtree(unfinished, ignore_errors=True)
        journals[0].unlink(missing_ok=True)
        raise
    print(f"Windows 2000 ready: drive C: is {folder}", flush=True)
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--iso", type=Path, required=True)
    parser.add_argument("--target", type=Path, required=True)
    parser.add_argument("--work", type=Path, help="folder for temporary files")
    parser.add_argument("--user", action="store_true", help="accepted for the app; there is nothing to leave out")
    args = parser.parse_args(argv)

    def stop(signum, frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, stop)
    if args.work and not os.environ.get("TMPDIR"):
        args.work.mkdir(parents=True, exist_ok=True)
        tempfile.tempdir = str(args.work)
    try:
        return setup(args.iso, args.target.expanduser().absolute())
    except KeyboardInterrupt:
        print("setup: cancelled", flush=True)
        return 2
    except (RuntimeError, OSError) as error:
        print(f"setup: ERROR: {error}", flush=True)
        return 1


if __name__ == "__main__":
    sys.exit(main())
