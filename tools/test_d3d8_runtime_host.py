#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Direct3D 8 with the DirectX 8.1 it came with, and with DirectX 9.0c.

The D3D8.DLL of DirectX 8.1 never tells the driver its version. The driver
therefore took the record of every texture and buffer for one that stays, where
DDRAW frees it right after the call that names it: the textures and the
buffers were not found, nothing was drawn, and Max Payne ended with "Guest read
violates page protection" at its menu (GitHub issue #198).
tools/d3d8_runtime_fixture.c draws two dozen textures it made beforehand, one
loaded out of system memory and the filters between mip levels, all out of a
vertex and an index buffer. The test runs on the DirectX 8.1 copy of
tools/dx8_tree.py and on the DirectX 9 copy of tools/dx9_tree.py, whichever is
there, or on --tree DIR.

    build/analysis-venv/bin/python tools/test_d3d8_runtime_host.py [--no-build] [--binary HOST] [--tree DIR]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import dx8_tree  # noqa: E402
import dx9_tree  # noqa: E402
import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
from test_support import skip  # noqa: E402

LINES = 2 * (24 + 1 + 3)   # textures, the loaded one, the filters; software and hardware


def near(pixel, wanted):
    return all(abs((pixel >> shift & 255) - (wanted >> shift & 255)) <= 1 for shift in (16, 8, 0))


def check(name, tree, out, binary):
    """The failures of one run on a copy of `tree`."""
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    f'{tree.resolve()}/', str(drive)], check=True)
    plain_fixture.build('d3d8_runtime_fixture.c', drive / 'EIGHT.EXE', ('kernel32', 'user32'))
    lines, log = plain_fixture.run(out, binary, drive, r'C:\EIGHT.EXE', r'C:\EIGHT.TXT', seconds=60)
    failures = [] if lines[-1:] == ['end'] else [f'{name}: incomplete: {lines[-3:]} {log[-600:]}']
    pictures = [line.split() for line in lines if line.startswith(('software ', 'hardware '))]
    if len(pictures) != LINES:
        failures.append(f'{name}: {len(pictures)} pictures, not {LINES}')
    failures += [f'{name}: {" ".join(words[:-2])} is {words[-2]}, not {words[-1]}' for words in pictures
                 if not near(int(words[-2], 16), int(words[-1], 16))]
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    parser.add_argument('--tree', type=Path)
    args = parser.parse_args()
    trees = {'the tree': args.tree} if args.tree else {'DirectX 8.1': dx8_tree.tree(), 'DirectX 9.0c': dx9_tree.tree()}
    trees = {name: tree for name, tree in trees.items() if tree}
    if not trees:
        skip(f'{dx8_tree.skip_reason()}; {dx9_tree.skip_reason()}')
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    out = neo98.output_directory('d3d8-runtime')
    failures = []
    for number, (name, tree) in enumerate(trees.items()):
        failures += check(name, tree, out / str(number), binary)
    for failure in failures:
        print('FAIL', failure)
    print(f'DIRECT3D 8 {"FAIL" if failures else "PASS"}: textures, buffers and mip filters with {" and ".join(trees)}')
    return 1 if failures else 0


if __name__ == '__main__':
    raise SystemExit(main())
