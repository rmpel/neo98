# SPDX-License-Identifier: GPL-2.0-or-later
"""The INF files with which the setup of Windows 2000 adds its parts.

HIVE*.INF fill the registry, SYSSETUP.INF names INF files to install always,
the DLLs that register themselves and the Start menu, and SYSOC.INF names the
components. A part of an INF file names the files to copy, the values for the
registry and its shortcuts. `parts()` gives them as plain lists.
"""
import csv
import io
import re

# The folders the numbers in an INF file stand for. 53 is the user's profile,
# from 16384 on it is a CSIDL of the shell.
PROFILE = r"C:\Documents and Settings\Administrator"
COMMON = r"C:\Documents and Settings\All Users"
PROGRAMS = r"C:\Program Files"
FOLDERS = {"10": r"C:\WINNT", "11": r"C:\WINNT\System32", "12": r"C:\WINNT\System32\drivers", "17": r"C:\WINNT\inf",
           "18": r"C:\WINNT\Help", "20": r"C:\WINNT\Fonts", "24": "C:", "25": r"C:\WINNT", "30": "C:",
           "50": r"C:\WINNT\System", "53": PROFILE,
           "16406": COMMON + r"\Start Menu", "16407": COMMON + r"\Start Menu\Programs",
           "16408": COMMON + r"\Start Menu\Programs\Startup", "16409": COMMON + r"\Desktop",
           "16419": COMMON + r"\Application Data", "16420": r"C:\WINNT", "16421": r"C:\WINNT\System32", "16422": PROGRAMS,
           "16424": PROFILE, "16427": PROGRAMS + r"\Common Files", "16430": COMMON + r"\Documents"}
ROOTS = ("HKLM", "HKCR", "HKCU", "HKU")
HIVES = ("HIVEDEF.INF", "HIVESYS.INF", "HIVESFT.INF", "HIVECLS.INF", "HIVEUSD.INF")
# The components of SYSOC.INF that make the Start menu of Professional.
COMPONENTS = ("ACCESSOR.INF", "WORDPAD.INF", "OPTIONAL.INF", "MULTIMED.INF", "MMOPT.INF", "GAMES.INF", "PINBALL.INF", "COMMUNIC.INF")


def text(data):
    return data.decode("utf-16") if data[:2] == b"\xff\xfe" else data.decode("cp1252", "replace")


class Inf:
    def __init__(self, text):
        self.sections, current = {}, None
        text = re.sub(r"\\[ \t]*(;[^\r\n]*)?[\r\n]+", "", text)
        for line in text.splitlines():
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
        """Every `Key = a, b` of a section, as one list."""
        found = []
        for line in self.sections.get(section.lower(), []):
            name, equal, rest = line.partition("=")
            if equal and name.strip().lower() == key.lower():
                found += [self.expand(f) for f in self.fields(rest)]
        return found


def number(text):
    text = text.strip().lower()
    match = re.match(r"(-?)(0x[0-9a-f]+|[0-9]+)", text)
    return (-1 if match[1] else 1) * int(match[2], 16 if match[2].startswith("0x") else 10) if match else 0


def registry_values(inf, section):
    """(path, name, type, data, keep what is there) of an AddReg section; no
    name for a key alone."""
    for root, path, *rest in (line for line in inf.lines(section) if len(line) > 1):
        if root.upper() not in ROOTS:
            continue
        path = root + "\\" + path.strip("\\")
        name, flags, *data = [*rest, "", ""]
        flags = number(flags)
        data = data[:-2] if len(rest) >= 2 else []
        if flags & 4:
            continue        # takes a value away; a new installation has none
        if flags & 0x10 or not rest:
            yield path, None, None, None, False
            continue
        kind, keep = flags >> 16, bool(flags & 2)
        if not flags & 1:
            if kind == 1:
                yield path, name, 7, "".join(part + "\0" for part in data if part), keep
            else:
                yield path, name, 2 if kind == 2 else 1, ",".join(data), keep
        elif kind == 1 and len(data) == 1:
            yield path, name, 4, number(data[0]), keep
        else:
            try:
                raw = bytes(int(b, 16) for part in data for b in part.split() if b)
            except ValueError:
                continue    # no number: Windows leaves the value out too
            yield path, name, {0: 3, 1: 4, 2: 0}.get(kind, kind), raw, keep


def profile_item(inf, section):
    """The shortcut of a ProfileItems section of Windows 2000."""
    name = inf.value(section, "Name")
    command = inf.value(section, "CmdLine")
    if not name or len(command) < 3:
        return None         # takes an old shortcut away
    flags = number(name[1]) if len(name) > 1 and name[1] else 0

    def path(fields):
        return "\\".join(f for f in (FOLDERS[fields[0]], *fields[1:]) if f) if fields[0] in FOLDERS else ""
    if flags & 2:
        return None
    menu = (COMMON if flags & 1 else PROFILE) + r"\Start Menu\Programs"
    folder = [menu, *inf.value(section, "SubDir")[:1]]
    icon = inf.value(section, "IconPath")
    program, exe, arguments = re.match(r"(.*?)(\.exe|$)(.*)", path(command), re.I).groups()
    return ("\\".join([*(f for f in folder if f), name[0] + ".lnk"]), program + exe, arguments.strip(), path(icon) if len(icon) > 2 else "",
            (inf.value(section, "IconIndex") or ["0"])[0] or "0", path(inf.value(section, "WorkingDir") or ["11"]))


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


def hives(files):
    """The registry values of the HIVE*.INF files."""
    for name in HIVES:
        yield from (v for v in registry_values(Inf(text(files[name])), "AddReg") if not setup_only(v, []))


def parts(files):
    """All parts: files as (source, target path), registry values, shortcuts,
    folders of the Start menu, and the DLLs that register themselves."""
    copies, values, links = [], [], []
    programs = PROFILE + r"\Start Menu\Programs"
    setup = Inf(text(files["SYSSETUP.INF"]))
    sources = [(line[0].upper(), line[1]) for line in setup.lines("Infs.Always") if len(line) > 1]
    # ATL.DLL of the second list first: many others register with its help.
    dlls = [line for name in ("DarwinDlls", "OleControlDlls") for line in setup.lines(name) if len(line) > 2]
    for name in COMPONENTS:
        if name in files:
            sources += [(name, line[0]) for line in Inf(text(files[name])).lines("Optional Components")]
    if "INTL.INF" in files:
        # The language of the disc and its group: code pages, keyboards, fonts.
        intl = Inf(text(files["INTL.INF"]))
        locale = (intl.value("DefaultValues", "Locale") or ["00000409"])[0]
        group = (intl.value("Locales", locale) + ["", "", "1"])[2] or "1"
        sources += [("INTL.INF", f"LG_INSTALL_{group}"), ("INTL.INF", locale)]
    parsed = {}
    for name, section in sources:
        if name not in files:
            continue
        inf = parsed.setdefault(name, None) or Inf(text(files[name]))
        parsed[name] = inf
        for listed in filter(None, inf.value(section, "CopyFiles")):
            lines = [[listed[1:]]] if listed.startswith("@") else inf.lines(listed)
            where = inf.value("DestinationDirs", listed) or inf.value("DestinationDirs", "DefaultDestDir")
            if not where or where[0] not in FOLDERS:
                continue
            target = "\\".join([FOLDERS[where[0]], *filter(None, where[1:])])
            if "%" in target:
                continue    # a folder of another language
            for new, *old in lines:
                copies.append(((old and old[0] or new).upper(), f"{target}\\{new}"))
        for listed in filter(None, inf.value(section, "AddReg")):
            values += registry_values(inf, listed)
        for listed in filter(None, inf.value(section, "UpdateInis")):
            links += shortcuts(inf, listed, programs)
        for listed in filter(None, inf.value(section, "ProfileItems")):
            if item := profile_item(inf, listed):
                links.append(item)
        for listed in filter(None, inf.value(section, "RegisterDlls")):
            dlls += [line for line in inf.lines(listed) if len(line) > 2]
    # The groups of SYSSETUP.INF: 1 for all users, 0 for this one.
    groups = {key.strip().lower(): inf_line for key, _, inf_line in
              (line.partition("=") for line in setup.sections.get("startmenugroups", []))}
    lists = [("StartMenuItems", programs)]
    for key, rest in groups.items():
        title, shared = ([setup.expand(f) for f in setup.fields(rest)] + ["0"])[:2]
        menu = COMMON if shared == "1" else PROFILE
        lists.append((key, menu + r"\Start Menu" + ("" if key == "startmenucommon" else "\\Programs\\" + title)))
    for section, folder in lists:
        for line in setup.sections.get(section.lower(), []):
            title, _, rest = line.partition("=")
            binary, command, icon, index = ([setup.expand(f) for f in setup.fields(rest)] + [""] * 4)[:4]
            if binary.upper() in files:
                program, _, arguments = command.partition(" ")
                where = r"C:\WINNT" if program.lower() == "explorer.exe" else r"C:\WINNT\System32"
                icon = icon and (r"C:\WINNT" if icon.lower() == "explorer.exe" else r"C:\WINNT\System32") + "\\" + icon
                links.append((rf"{folder}\{setup.expand(title.strip())}.lnk", f"{where}\\{program}", arguments, icon, index or "0", ""))
    register = []
    for number_, folder, file, *how in dlls:
        path = "\\".join(f for f in (FOLDERS.get(number_, ""), folder, file) if f)
        if FOLDERS.get(number_) and all(path.lower() != old[0].lower() for old in register):
            register.append((path, (how or [""])[0].upper() or "R", how[2] if len(how) > 2 else ""))
    return copies, [v for v in values if not setup_only(v, register)], links, [folder for _, folder in lists[1:]], register


def setup_only(value, register):
    """What Windows would run once after its setup is not kept: the DLLs among
    it join the others that register themselves, the rest (Outlook Express,
    NetMeeting, management services) is left out."""
    path, name, _, data, _ = value
    low = path.lower()
    if "\\currentversion\\runonce" in low:
        if match := re.search(r'([a-z]:\\[^"|:]*?\.(?:dll|ocx|ax))"?(\|DllRegisterServer)?$', str(data), re.I):
            if ("regsvr32" in data.lower() or match[2]) and all(match[1].lower() != old[0].lower() for old in register):
                register.append((match[1], "R", ""))
        return True
    return "active setup\\installed components" in low and (name or "").lower() == "stubpath" and not (
        re.search(r"ie4uinit|shell32", str(data), re.I))
