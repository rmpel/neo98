#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A turned font without a TrueType name exists and draws upright.

tools/turned_font_fixture.c creates fonts turned by 90 and 270 degrees with no
name, the name of a raster face and a name nobody has. Neo98 refused them all;
CorelDRAW 10 asks for one without a name for its panels, and came up without
its toolbox. The choice of the face by pitch and family follows the
documentation; it is not measured in Windows 98.

    build/analysis-venv/bin/python tools/test_turned_font_host.py [--no-build]
"""
from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

if not shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
    print('SKIP: needs i686-w64-mingw32-gcc')
    sys.exit(77)

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = [
    '[Arial] family=20 escapement=900: font=1 face=Arial upright=1',
    '[] family=20 escapement=900: font=1 face=Arial upright=1',
    '[] family=20 escapement=2700: font=1 face=Arial upright=1',
    '[] family=00 escapement=900: font=1 face=Arial upright=1',
    '[] family=10 escapement=900: font=1 face=Times New Roman upright=1',
    '[] family=31 escapement=900: font=1 face=Courier New upright=1',
    '[MS Sans Serif] family=20 escapement=900: font=1 face=Arial upright=1',
    '[No such face] family=10 escapement=2700: font=1 face=Times New Roman upright=1',
    'DONE',
]


def main():
    out = neo98.output_directory('turned-font')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/turned_font_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lgdi32', '-o', str(drive / 'TURNED.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\TURNED.EXE', 'C:\\TURNED.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    failed = 0
    for index, line in enumerate(EXPECTED):
        mine = got[index] if index < len(got) else None
        failed += mine != line
        print(f'ok   {line}' if mine == line else f'FAIL {line}\n     Neo98: {mine}')
    if failed or len(got) != len(EXPECTED):
        print(f'turned font host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'turned font host: all {len(EXPECTED)} lines')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
