#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install Windows NT Workstation 4.0 from its original CD (or an image of it).

    python3 tools/setup_winnt.py --iso ISO --target FOLDER [--user] [--work FOLDER]

The setup of Windows NT only unpacks files, puts them where TXTSETUP.SIF says
and fills in a few values in the registry it has on the CD. This does the same
without starting it, so it needs no QEMU and no other tools. The CD has no
product key to check (the OEM number is only noted by the original).

Every step prints one `setup: ...` line. Exit code 0 when drive C: is ready,
2 when cancelled, 1 for every failure; an unfinished folder is removed.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import signal
import struct
import sys
import time
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nt_inf  # noqa: E402
import win98_c  # noqa: E402
import win98_folder  # noqa: E402
import win98_source  # noqa: E402

SECTOR = 2048
ROOT = "WINNT"
SPACE = 500 << 20
# Files of the CD the installation cannot do without.
NEEDED = ("TXTSETUP.SIF", "NTDLL.DLL", "SYSSETUP.INF", "DEFAULT", "SOFTWARE", "SYSTEM")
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
    """The files of \\I386 of a Windows NT 4.0 Workstation CD."""
    image.seek(16 * SECTOR)
    volume = image.read(SECTOR)
    if volume[:6] != b"\1CD001":
        raise RuntimeError("This is not an image of a CD.")
    root = read_folder(image, *struct.unpack_from("<I4xI", volume, 158))
    if "I386" not in root:
        other = "Windows Me" if "WIN9X" in root else "Windows 98" if "WIN98" in root else None
        raise RuntimeError(f"This is a {other} CD; NeoNT4 installs Windows NT Workstation 4.0." if other else
                           "This CD has no I386 folder; expected a Windows NT Workstation 4.0 CD.")
    label = volume[40:72].decode("latin-1").strip()
    files = read_folder(image, *root["I386"][:2])
    if "TXTSETUP.SIF" not in files:
        raise RuntimeError("The I386 folder of this CD has no TXTSETUP.SIF; expected Windows NT Workstation 4.0.")
    return label, {name: entry for name, entry in files.items() if not entry[2]}


# --- The cabinets: one file each, MSZIP -----------------------------------

LENGTH = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258]
LENGTH_BITS = [0] * 8 + [1] * 4 + [2] * 4 + [3] * 4 + [4] * 4 + [5] * 4 + [0]
DISTANCE = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
            6145, 8193, 12289, 16385, 24577]
DISTANCE_BITS = [0, 0, 0, 0] + [i // 2 for i in range(2, 28)]
ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15]


def _codes(lengths):
    code, table = 0, {}
    for n in range(1, 16):
        for symbol, length in enumerate(lengths):
            if length == n:
                table[n, code] = symbol
                code += 1
        code <<= 1
    return table


def inflate_1995(data, before):
    """Deflate as the tools of 1995 wrote it: a stored block may lack the
    complement of its length, which zlib refuses."""
    at, out = 0, bytearray(before)

    def bits(n):
        nonlocal at
        value = 0
        for i in range(n):
            value |= (data[at >> 3] >> (at & 7) & 1) << i
            at += 1
        return value

    def symbol(table):
        code = 0
        for n in range(1, 16):
            code = code << 1 | bits(1)
            if (n, code) in table:
                return table[n, code]
        raise ValueError("bad code")

    last = 0
    while not last:
        last, kind = bits(1), bits(2)
        if kind == 0:
            p = (at + 7) // 8
            n = int.from_bytes(data[p:p + 2], "little")
            p += 4 if int.from_bytes(data[p + 2:p + 4], "little") == n ^ 0xFFFF else 2
            out += data[p:p + n]
            at = (p + n) * 8
            continue
        if kind == 1:
            letters, distances = _codes([8] * 144 + [9] * 112 + [7] * 24 + [8] * 8), _codes([5] * 30)
        elif kind == 2:
            count, far, lengths = bits(5) + 257, bits(5) + 1, [0] * 19
            for i in range(bits(4) + 4):
                lengths[ORDER[i]] = bits(3)
            table, lengths = _codes(lengths), []
            while len(lengths) < count + far:
                s = symbol(table)
                lengths += ([s] if s < 16 else [lengths[-1]] * (3 + bits(2)) if s == 16
                            else [0] * (3 + bits(3)) if s == 17 else [0] * (11 + bits(7)))
            letters, distances = _codes(lengths[:count]), _codes(lengths[count:])
        else:
            raise ValueError("bad block")
        while (s := symbol(letters)) != 256:
            if s < 256:
                out.append(s)
                continue
            n = LENGTH[s - 257] + bits(LENGTH_BITS[s - 257])
            s = symbol(distances)
            back = DISTANCE[s] + bits(DISTANCE_BITS[s])
            for _ in range(n):
                out.append(out[-back])
    return bytes(out[len(before):])


def unpack(data):
    """(name, bytes) of the file in a cabinet of the CD."""
    if data[:4] != b"MSCF":
        raise ValueError("not a cabinet")
    header = struct.unpack_from("<I", data, 16)[0]
    at, blocks, method = struct.unpack_from("<IHH", data, 36)
    size = struct.unpack_from("<I", data, header)[0]
    name = data[header + 16:data.index(b"\0", header + 16)].decode("latin-1").upper()
    out = bytearray()
    for _ in range(blocks):
        packed, plain = struct.unpack_from("<HH", data, at + 4)
        block = data[at + 8:at + 8 + packed]
        at += 8 + packed
        if method & 15 == 0:
            out += block
            continue
        if method & 15 != 1 or block[:2] != b"CK":
            raise ValueError("unknown compression")
        before = bytes(out[-32768:])
        try:
            part = zlib.decompressobj(-15, zdict=before).decompress(block[2:])
        except zlib.error:
            part = b""
        if len(part) != plain:
            part = inflate_1995(block[2:], before)
        if len(part) != plain:
            raise ValueError("wrong size of a block")
        out += part
    if len(out) != size:
        raise ValueError("wrong size")
    return name, bytes(out)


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
        string_value(card, "Device Description", "NeoNT4 Display Adapter"),
        value(card, "InstalledDisplayDrivers", 7, b"framebuf\0\0"),
        value(card, "HardwareInformation.ChipType", 3, wide("NeoNT4")),
        value(card, "HardwareInformation.DacType", 3, wide("NeoNT4")),
        value(card, "HardwareInformation.AdapterString", 3, wide("NeoNT4 Display Adapter")),
        value(card, "HardwareInformation.BiosString", 3, wide("NeoNT4")),
        value(card, "HardwareInformation.MemorySize", 4, number(16 << 20)),
    ]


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


PROFILE_FOLDERS = ("Application Data", "Desktop", "Favorites", "NetHood", "Personal", "PrintHood", "Recent", "SendTo",
                   r"Start Menu\Programs\Startup", "Templates")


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
    raise RuntimeError(f"{name} is missing; build NeoNT4 first (guest/neont4/build.sh).")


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
        files, damaged, shown = {}, [], -1
        for count, name in enumerate(sorted(cd)):
            data = raw(name)
            if name.endswith("_"):
                try:
                    name, data = unpack(data)
                except (ValueError, IndexError, struct.error):
                    damaged.append(name)
                    continue
                files[name] = data
            else:
                files.setdefault(name, data)
            percent = count * 80 // len(cd)
            if percent != shown:
                shown = percent
                print(f"progress: {percent}", flush=True)
    if damaged:
        raise RuntimeError("These files of the CD cannot be read: " + ", ".join(damaged[:8]))
    missing = [name for name in NEEDED if name not in files]
    if missing:
        raise RuntimeError("The CD lacks " + ", ".join(missing) + "; expected Windows NT Workstation 4.0.")
    if "4.00".encode("utf-16le") not in files["NTDLL.DLL"]:
        raise RuntimeError("This is another version of Windows NT; NeoNT4 needs version 4.0.")

    print("setup: copying Windows NT", flush=True)
    folders, places = layout(files["TXTSETUP.SIF"].decode("latin-1"))
    root = folder / ROOT
    names = {}  # one spelling per folder, upper case as Setup writes them
    for path in folders.values():
        names[path.upper()] = root / path.upper()
        names[path.upper()].mkdir(parents=True, exist_ok=True)
    absent = []
    for key, path, name, chosen in places:
        if key not in files:
            # A few of the parts to choose are named but not on the CD.
            if not chosen:
                absent.append(key)
            continue
        (names[path.upper()] / name).write_bytes(files[key])
    if absent:
        raise RuntimeError("The CD lacks files Windows NT needs: " + ", ".join(absent[:8]))
    system32 = root / "SYSTEM32"
    for name in ("KERNEL32.DLL", "USER32.DLL", "WINSRV.DLL", "VGA256.DLL", "UNICODE.NLS"):
        if not (system32 / name).is_file():
            raise RuntimeError(f"{name} was not installed; expected Windows NT Workstation 4.0.")
    (system32 / "CONFIG").mkdir(parents=True, exist_ok=True)
    for hive in ("DEFAULT", "SOFTWARE", "SYSTEM"):
        (system32 / "CONFIG" / hive).write_bytes(files[hive])
    (root / "TEMP").mkdir(exist_ok=True)
    print("progress: 90", flush=True)

    print("setup: adding NeoNT4's own files", flush=True)
    for name in ("NEONT4.DLL", "LINKS.EXE"):
        (system32 / name).write_bytes(guest_file(name))
    present = {p.name.upper() for p in root.rglob("*") if p.is_file()}
    copies, values, links, folders = nt_inf.parts(files)
    for source, path in copies:
        if source in files:
            place(folder, path).write_bytes(files[source])
    for profile in (nt_inf.PROFILE, r"C:\WINNT\Profiles\Default User", nt_inf.COMMON):
        for name in PROFILE_FOLDERS if profile != nt_inf.COMMON else ("Desktop", r"Start Menu\Programs\Startup"):
            place(folder, f"{profile}\\{name}\\.").mkdir(exist_ok=True)
    for path in folders:
        place(folder, path + "\\.").mkdir(exist_ok=True)
    lines = ["\t".join(link) for link in links]
    (system32 / "LINKS.TXT").write_bytes("\n".join([*lines, ""]).encode("cp1252"))
    fonts = "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts"
    records = [string_value(fonts, name, file) for name, file in font_list(files, present)]
    for path, name, kind, data in values:
        if name is None:
            records.append(win98_folder.journal_record(1, path))
        else:
            records.append(win98_folder.journal_record(3, path, name) + struct.pack("<II", kind, len(data)) + data)
    # Two things Setup starts once: its own welcome, which is an empty line on
    # the CD and makes the Start menu here, and a list of old sound drivers.
    once = "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\RunOnce"
    records += [string_value(once, "Welcome", r"C:\WINNT\System32\LINKS.EXE"), win98_folder.journal_record(4, once, "MigrateMMDrivers"),
                string_value("HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control", "Current User", "Administrator")]
    version = "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"
    records += [string_value(version, "RegisteredOwner", owner()), string_value(version, "RegisteredOrganization", "")]
    records += display_values()
    win98_c.journal(folder).write_bytes(win98_folder.journal_bytes(records, b""))
    (folder / win98_c.SIDECAR).write_text("# NEO98 volume index 1: flags\tattributes\tcdate,ctime,chundredths\talias\tname\n")
    print("setup: recording checksums", flush=True)
    count = win98_c.write_checksums(folder)
    (folder / win98_c.MARKER).write_text(json.dumps({
        "iso": {"name": "Windows NT Workstation 4.0", "size": iso.stat().st_size, "sha256": digest, "label": label},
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
    print(f"Windows NT ready: drive C: is {folder}", flush=True)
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
        import tempfile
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
