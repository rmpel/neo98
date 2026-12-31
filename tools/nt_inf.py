# SPDX-License-Identifier: GPL-2.0-or-later
"""The INF files with which the setup of Windows NT 4.0 adds its accessories.

SYSSETUP.INF names the INF files; each has a list of parts, and a part names
the files to copy, the values for the registry and, as lines for SETUP.INI, its
shortcuts in the Start menu. `parts()` gives all three as plain lists.
"""
import csv
import io
import re
import struct

# The folders the numbers in an INF file stand for. 53 is the user's profile.
PROFILE = r"C:\WINNT\Profiles\Administrator"
COMMON = r"C:\WINNT\Profiles\All Users"
FOLDERS = {"10": r"C:\WINNT", "11": r"C:\WINNT\System32", "17": r"C:\WINNT\inf", "18": r"C:\WINNT\Help",
           "20": r"C:\WINNT\Fonts", "24": "C:", "25": r"C:\WINNT", "53": PROFILE}
ROOTS = {"HKLM": "HKEY_LOCAL_MACHINE", "HKCR": r"HKEY_LOCAL_MACHINE\Software\CLASSES", "HKCU": r"HKEY_USERS\.Default"}
# The mail program needs a server of its time and asks for it at every start.
LEFT_OUT = {"MSMAIL.INF"}


class Inf:
    def __init__(self, text):
        self.sections, current = {}, None
        for line in re.sub(r"\\[ \t]*\r?\n", "", text).splitlines():
            line = line.strip()
            if match := re.match(r"\[([^]]+)\]", line):
                current = self.sections.setdefault(match[1].lower(), [])
            elif current is not None and line and line[0] != ";":
                current.append(line)
        self.strings = {}
        for line in self.sections.get("strings", []):
            key, _, value = line.partition("=")
            self.strings[key.strip().lower()] = (self.fields(value) or [""])[0]

    def expand(self, text):
        def one(match):
            key = match[1].lower()
            return "%" if not key else FOLDERS.get(key) or self.strings.get(key, match[0])
        for _ in range(4):  # a text may name another one
            text = re.sub(r"%([^%]*)%", one, text)
        return text

    @staticmethod
    def fields(line):
        """The fields of a line; quotes keep commas, a semicolon starts a remark."""
        out, text, quoted, i = [], "", False, 0
        while i < len(line):
            c = line[i]
            if c == '"':
                if quoted and line[i + 1:i + 2] == '"':
                    text += '"'
                    i += 1
                else:
                    quoted = not quoted
                    text = text if text.strip() else ""
            elif c == ";" and not quoted:
                break
            elif c == "," and not quoted:
                out.append(text)
                text = ""
            elif quoted or not c.isspace() or text:
                text += c if quoted else " " if c.isspace() else c
            i += 1
        return [f.rstrip() for f in (*out, text)]

    def lines(self, section):
        return [[self.expand(f) for f in self.fields(line)] for line in self.sections.get(section.lower(), [])]

    def value(self, section, key):
        """`Key = a, b` of a section, as a list."""
        for line in self.sections.get(section.lower(), []):
            name, equal, rest = line.partition("=")
            if equal and name.strip().lower() == key.lower():
                return [self.expand(f) for f in self.fields(rest) if f]
        return []


def registry_values(inf, section):
    """(path, name, type, data) of an AddReg section; no type for a key alone."""
    for root, path, *rest in inf.lines(section):
        if root.upper() not in ROOTS:
            continue
        path = ROOTS[root.upper()] + "\\" + path.strip("\\")
        name, flags, *data = [*rest, "", ""][:max(len(rest), 2)] if rest else (None, "")
        if name is None:
            yield path, None, None, None
            continue
        flags = int(flags, 0) if flags else 0
        if flags & 4:
            continue  # takes a value away; a new installation has none
        if flags & 0x10000 and flags & 1:
            yield path, name, 4, struct.pack("<I", int(data[0], 0) & 0xffffffff)
        elif flags & 1:
            yield path, name, 3, bytes(int(b, 16) for b in ",".join(data).split(",") if b.strip())
        elif flags & 8:
            continue  # adds to a list that another part made
        else:
            yield path, name, 2 if flags & 0x20000 else 1, ",".join(data).encode("cp1252", "replace") + b"\0"


def shortcuts(inf, section, folder):
    """(shortcut, program, arguments, icon file, icon, folder) of a list for SETUP.INI."""
    groups = {}
    for file, key, _, *text in inf.lines(section):
        if file.lower() != "setup.ini" or not text:
            continue
        text = ",".join(text)
        if key.lower() == "progman.groups":
            name, _, path = text.partition("=")
            groups[name.lower()] = path
            continue
        item = [*next(csv.reader(io.StringIO(text), skipinitialspace=True)), *[""] * 7]
        if key.lower() not in groups or not item[1]:
            continue
        command = item[1].strip()
        if command.startswith('"'):
            program, _, arguments = command[1:].partition('"')
        else:
            match = re.match(r"(.*?\.(?:exe|cpl|com|hlp|txt))(?:\s+(.*))?$", command, re.I)
            program, arguments = (match[1], match[2] or "") if match else (command, "")
        yield (rf"{folder}\{groups[key.lower()]}\{item[0]}.lnk", program, arguments.strip(), item[2], item[3] or "0", item[5])


def parts(files):
    """All parts: files as (source, target path), registry values, shortcuts."""
    copies, values, links = [], [], []
    programs = PROFILE + r"\Start Menu\Programs"
    setup = Inf(files["SYSSETUP.INF"].decode("latin-1"))
    names = [line[0].upper() for line in setup.lines("BaseWinOptionsInfs")]
    names += [line[0].upper() for line in setup.lines("Infs.Always")]
    for name in names:
        if name in LEFT_OUT or name not in files:
            continue
        inf = Inf(files[name].decode("latin-1"))
        sections = [line[0] for key in ("BaseWinOptions", "Optional Components") for line in inf.lines(key)]
        for section in sections or ["DefaultInstall"]:
            for listed in inf.value(section, "CopyFiles"):
                lines = [[listed[1:]]] if listed.startswith("@") else inf.lines(listed)
                where = inf.value("DestinationDirs", listed) or inf.value("DestinationDirs", "DefaultDestDir")
                if not where or where[0] not in FOLDERS:
                    continue
                target = "\\".join([FOLDERS[where[0]], *where[1:]])
                for new, *old in lines:
                    copies.append(((old and old[0] or new).upper(), f"{target}\\{new}"))
            for listed in inf.value(section, "AddReg"):
                values += registry_values(inf, listed)
            for listed in inf.value(section, "UpdateInis"):
                links += shortcuts(inf, listed, programs)
    # The groups of SYSSETUP.INF: 1 for all users, 0 for this one.
    groups = {key.strip().lower(): inf_line for key, _, inf_line in
              (line.partition("=") for line in setup.sections.get("startmenugroups", []))}
    lists = [("StartMenuItems", programs)]
    for key, rest in groups.items():
        title, shared = (setup.expand(f) for f in setup.fields(rest)[:2])
        lists.append((key, (COMMON + r"\Start Menu\Programs" if shared == "1" else programs) + "\\" + title))
    for section, folder in lists:
        for line in setup.sections.get(section.lower(), []):
            title, _, rest = line.partition("=")
            binary, command, icon, number = ([setup.expand(f) for f in setup.fields(rest)] + [""] * 4)[:4]
            if binary.upper() in files:
                where = r"C:\WINNT" if binary.lower() == "explorer.exe" else r"C:\WINNT\System32"
                icon = icon and (r"C:\WINNT" if icon.lower() == "explorer.exe" else r"C:\WINNT\System32") + "\\" + icon
                links.append((rf"{folder}\{setup.expand(title.strip())}.lnk", f"{where}\\{command}", "", icon, number or "0", ""))
    return copies, values, links, [folder for _, folder in lists[1:]]
