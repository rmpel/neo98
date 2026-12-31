# SPDX-License-Identifier: GPL-2.0-or-later
"""The registry of a new Windows 2000, and its files ("regf" version 1.3).

Setup of Windows 2000 makes the registry out of the AddReg lists of its INF
files. `Registry.add` takes what tools/nt_inf.py reads from them, and `file`
gives SYSTEM, SOFTWARE or DEFAULT the way src/nt_registry_hive.h (and Windows)
reads them.
"""
import struct


class Key:
    def __init__(self, name):
        self.name, self.keys, self.values = name, {}, {}

    def open(self, path):
        key = self
        for part in path.split("\\"):
            if part:
                key = key.keys.setdefault(part.lower(), Key(part))
        return key


class Registry:
    # Where a root of an INF file goes: the hive and the key in it.
    ROOTS = (("hklm\\system\\currentcontrolset", "SYSTEM", "ControlSet001"), ("hklm\\system", "SYSTEM", ""),
             ("hklm\\software", "SOFTWARE", ""), ("hkcr", "SOFTWARE", "Classes"), ("hkcu", "DEFAULT", ""),
             ("hku\\.default", "DEFAULT", ""))

    def __init__(self):
        self.hives = {name: Key("$$$PROTO.HIV") for name in ("SYSTEM", "SOFTWARE", "DEFAULT")}

    def key(self, path):
        low = path.lower() + "\\"
        for root, hive, start in self.ROOTS:
            if low.startswith(root + "\\"):
                return self.hives[hive].open(start + "\\" + path[len(root):])
        return None         # HARDWARE and SAM: made at every start, or not here

    def add(self, path, name=None, kind=1, data=b"", keep=False):
        """A value, or the key alone; `keep` leaves one that is there."""
        key = self.key(path)
        if key is None or name is None or (keep and name.lower() in key.values):
            return
        if isinstance(data, str):
            data = (data + "\0").encode("utf-16-le")
        elif isinstance(data, int):
            kind, data = 4, struct.pack("<I", data & 0xffffffff)
        key.values[name.lower()] = (name, kind, data)

    def file(self, hive):
        out = bytearray(32)

        def cell(data):
            at = len(out)
            size = (len(data) + 4 + 7) & ~7
            out.extend(struct.pack("<i", -size) + data + bytes(size - 4 - len(data)))
            return at

        def text(name):
            try:
                return name.encode("ascii"), True
            except UnicodeEncodeError:
                return name.encode("utf-16-le"), False

        def write(key, parent, root=False):
            name, narrow = text(key.name)
            at = cell(bytes(76) + name)
            children = [write(k, at) for _, k in sorted(key.keys.items(), key=lambda item: item[0].upper())]
            subkeys = cell(b"li" + struct.pack(f"<H{len(children)}I", len(children), *children)) if children else 0xffffffff
            values = []
            for value, kind, data in key.values.values():
                label, plain = text(value)
                if len(data) <= 4:
                    size, where = len(data) | 0x80000000, int.from_bytes(data.ljust(4, b"\0"), "little")
                else:
                    size, where = len(data), cell(data)
                values.append(cell(b"vk" + struct.pack("<HIIIHH", len(label), size, where, kind, plain, 0) + label))
            listed = cell(struct.pack(f"<{len(values)}I", *values)) if values else 0xffffffff
            head = struct.pack("<2sHQIIIIIIIII", b"nk", (0x2c if root else 0) | (0x20 if narrow else 0), 0, 0, parent,
                               len(children), 0, subkeys, 0xffffffff, len(values), listed, 0xffffffff)
            head += struct.pack("<I5I", 0xffffffff, 0, 0, 0, 0, 0)
            out[at + 4:at + 4 + 72] = head.ljust(72, b"\0")[:72]
            struct.pack_into("<HH", out, at + 4 + 72, len(name), 0)
            return at

        root = write(self.hives[hive], 0, True)
        out.extend(bytes(-len(out) % 4096))
        struct.pack_into("<4sII", out, 0, b"hbin", 0, len(out))
        top = bytearray(4096)
        struct.pack_into("<4sIIQIIIIIII", top, 0, b"regf", 1, 1, 0, 1, 3, 0, 1, root, len(out), 1)
        total = 0
        for (word,) in struct.iter_unpack("<I", top[:508]):
            total ^= word
        struct.pack_into("<I", top, 508, total)
        return bytes(top + out)
