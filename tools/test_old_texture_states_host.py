#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The texture filters and addresses of a program of DirectX 5.

tools/old_texture_states_fixture.c draws a texture with mip levels under
every filter, address and mip bias, once with the render states a device of
DirectX 5 has for them, once with the same render states on a device of
DirectX 6, and once with the states of texture stage 0. The three pictures
have to be the same, and every filter and address has to show. The runtime
hands the old states to the display driver as they are: Tomb Raider III had
its "Bilinear Filter" on and its textures were drawn without one.

    build/analysis-venv/bin/python tools/test_old_texture_states_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# The pictures of one list have the same vertices: each has to be different.
DISTINCT = {
    'larger': ('mag-nearest', 'mag-linear'),
    'smaller': ('min-nearest', 'min-linear', 'min-mipnearest', 'min-miplinear', 'min-linearmipnearest', 'min-linearmiplinear'),
    'addresses': ('plain', 'address-clamp', 'address-mirror', 'address-u-clamp', 'address-v-clamp'),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    out = neo98.output_directory('old-texture-states')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('old_texture_states_fixture.c', drive / 'STATES.EXE',
                        ('kernel32', 'user32', 'ddraw', 'dxguid'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\STATES.EXE', r'C:\STATES.TXT', seconds=60)
    seen = {m[1]: (int(m[2]), int(m[3]), m[4])
            for m in (re.fullmatch(r'([\w-]+) directx5 (\d+) directx6 (\d+) sum (\w+)', line) for line in lines) if m}
    wanted = {name for names in DISTINCT.values() for name in names} | {'bias', 'back'}
    if lines[-1:] != ['end'] or set(seen) != wanted:
        print('FAIL', lines, log[-600:])
        return 1
    checks = {f'{name} with the old render states': (old5, old6) == (0, 0) for name, (old5, old6, _) in seen.items()}
    for what, names in DISTINCT.items():
        checks[f'every picture of the {what} is its own'] = len({seen[name][2] for name in names}) == len(names)
    checks['the states go back'] = seen['back'][2] == seen['plain'][2]
    for name, good in checks.items():
        print(('ok   ' if good else 'FAIL ') + name)
    good = all(checks.values())
    print(f'OLD TEXTURE STATES {"PASS" if good else "FAIL"}: {len(seen)} pictures'
          + ('' if good else f', pixels that differ {[(name, *values[:2]) for name, values in seen.items() if any(values[:2])]}'))
    return 0 if good else 1


if __name__ == '__main__':
    raise SystemExit(main())
