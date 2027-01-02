#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A program with an old Direct3D device is not given compressed textures.

tools/old_texture_formats_fixture.c lists the texture formats of the devices
of DirectX 3, 5 and 6. Only the last may name DXT1 to DXT5: Tomb Raider III
looks for the red mask of every format it is given and never ends its search
in one without masks. The runtime of DirectX 7 keeps them from the old
devices; with the one of Windows 98 SE the display driver has to.

    build/analysis-venv/bin/python tools/test_old_texture_formats_host.py [--no-build] [--binary HOST]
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


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    out = neo98.output_directory('old-texture-formats')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('old_texture_formats_fixture.c', drive / 'FORMATS.EXE',
                        ('kernel32', 'user32', 'ddraw', 'dxguid'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\FORMATS.EXE', r'C:\FORMATS.TXT', seconds=60)
    seen = {m[1]: (int(m[2]), int(m[3]))
            for m in (re.fullmatch(r'(\w+) formats (\d+) compressed (\d+)', line) for line in lines) if m}
    if lines[-1:] != ['end'] or set(seen) != {'first', 'directx5', 'beside', 'directx3', 'last'}:
        print('FAIL', lines, log[-600:])
        return 1
    if not seen['first'][1]:
        print('SKIP: this GPU has no compressed textures')
        return 77
    checks = {
        'DirectX 6 has them': seen['first'][1] == 5,
        'DirectX 5 does not, and has others': seen['directx5'][1] == 0 and seen['directx5'][0] >= 7,
        'DirectX 3 does not, and has others': seen['directx3'] == seen['directx5'],
        'DirectX 6 beside an old device': seen['beside'] == seen['first'],
        'DirectX 6 after an old device': seen['last'] == seen['first'],
    }
    for name, good in checks.items():
        print(('ok   ' if good else 'FAIL ') + name)
    print(f'OLD TEXTURE FORMATS {"PASS" if all(checks.values()) else "FAIL"}: '
          + ', '.join(f'{name} {total} ({compressed} compressed)' for name, (total, compressed) in seen.items()))
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
