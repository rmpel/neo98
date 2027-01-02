#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows goes on while a program reads a CD in a slow drive.

An installer that copied from a CD stopped the pointer and every window for
each of its reads, and CopyFile for the whole file. NEO98_SLOW_CD gives the
CD of the test the speed of an old drive; tools/slow_cd_fixture.c copies from
it, once out of a folder (a CD in a real drive is one) and once out of an
image, and says how long another thread stood still.

    build/analysis-venv/bin/python tools/test_slow_cd_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import random
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
import win98_c  # noqa: E402
from test_win98_iso import iso_bytes  # noqa: E402

KB_A_SECOND = 1500
BLOCK = 1 << 20  # of the fixture: 0.7 seconds
# Three blocks and a part of one, each with its number in front.
SIZE = 3 * BLOCK + 300001
LONGEST = 350  # milliseconds; the read of a block alone takes twice that


def payload():
    data = bytearray(random.Random(98).randbytes(SIZE))
    for block in range(4):
        data[block * BLOCK:block * BLOCK + 4] = block.to_bytes(4, 'little')
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    top = neo98.output_directory('slow-cd')
    shutil.rmtree(top, ignore_errors=True)
    data, good = payload(), True
    folder = top / 'disc'
    (folder / 'WIN98').mkdir(parents=True)  # where iso_bytes puts the files
    (folder / 'WIN98' / 'BIG.BIN').write_bytes(data)
    image = top / 'disc.iso'
    image.write_bytes(iso_bytes([('BIG.BIN', data)]))
    for kind, disc in (('folder', folder), ('image', image)):
        out = top / kind
        out.mkdir()
        drive = plain_fixture.drive_for(out)
        plain_fixture.build('slow_cd_fixture.c', drive / 'SLOW.EXE', ('kernel32', 'user32'))
        lines, log = plain_fixture.run(out, binary, drive, r'C:\SLOW.EXE', r'C:\SLOW.TXT', seconds=60,
                                       env_extra={'NEO98_SLOW_CD': str(KB_A_SECOND)}, arguments=('--cdrom', f'D={disc}'))
        seen = {m[1]: (int(m[2], 16), int(m[3]), int(m[4]))
                for m in (re.fullmatch(r'(\w+) result (\w+) ms (\d+) worst (\d+)', line) for line in lines) if m}
        if lines[-1:] != ['end'] or set(seen) != {'read', 'copy', 'shared', 'closed'}:
            print('FAIL', kind, lines, log[-600:])
            return 1

        def same(name):
            file = win98_c.path(name, drive)
            return bool(file) and file.read_bytes() == data
        slowest = SIZE / 1024 / KB_A_SECOND * 1000
        checks = {
            'ReadFile reads all of it': seen['read'][0] == SIZE and same(r'C:\READ.BIN'),
            'CopyFile copies all of it': seen['copy'][0] == 1 and same(r'C:\COPY.BIN'),
            'the drive was slow': seen['read'][1] > slowest * 0.8 and seen['copy'][1] > slowest * 0.8,
            'two threads share the blocks of one handle': seen['shared'][0] == 0xf,
            'a handle closed meanwhile is no handle': seen['closed'][0] == 6,
            **{f'Windows goes on: {name}, {values[2]} ms at most': values[2] < LONGEST for name, values in seen.items()
               if name != 'closed'},
        }
        for name, okay in checks.items():
            print(('ok   ' if okay else 'FAIL ') + f'{kind}: {name}')
        good = good and all(checks.values())
    print(f'SLOW CD {"PASS" if good else "FAIL"}')
    return 0 if good else 1


if __name__ == '__main__':
    raise SystemExit(main())
