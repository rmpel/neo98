#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""OpenGL calls that wait in the queue draw the picture they draw one by one.

tools/opengl_queue_fixture.c uses every function of the queue
(src/opengl_batch.h). Its pictures, errors and state have to be the same with
the queue and without it. On a screen of 16 bits per pixel a gradient keeps its
slope while GL_DITHER is on, and falls into steps when it is off.

    build/analysis-venv/bin/python tools/test_opengl_queue_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

PICTURES = 18 + 22 + 3 + 2 + 6 + 5


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host() if sys.platform == 'darwin'
                             else build_host(name='neo98-host-vulkan', vulkan=True))
    failed = False
    usual = list(plain_fixture.FLAGS)
    for depth in (16, 32):
        got = {}
        for queue in ('1', '0'):
            out = neo98.output_directory(f'opengl-queue-{depth}-{queue}')
            shutil.rmtree(out, ignore_errors=True)
            out.mkdir(parents=True)
            drive = plain_fixture.drive_for(out)
            plain_fixture.FLAGS = [*usual, f'-DDEPTH={depth}']
            plain_fixture.build('opengl_queue_fixture.c', drive / 'GLQUEUE.EXE', ('kernel32', 'user32', 'gdi32', 'opengl32'))
            lines, log = plain_fixture.run(out, binary, drive, r'C:\GLQUEUE.EXE', r'C:\GLQUEUE.TXT', seconds=90,
                                           env_extra={'NEO98_OPENGL_BATCH': queue})
            got[queue] = [line.strip() for line in lines]
            if not lines or lines[-1].strip() != 'end':
                failed = True
                print(f'FAIL {depth} bits, queue {queue}: {len(lines)} lines\n{log[-600:]}')
        pictures = [line for line in got['1'] if ' sum ' in line]
        same = got['1'] == got['0']
        for one, other in zip(got['1'], got['0']):
            if one != other:
                print(f'  queue   {one}\n  without {other}')
        # Every picture shows something and only the wrong calls are errors.
        empty = [line for line in pictures if ' lit 0 ' in line and not line.startswith(('stacks', 'wrong'))]
        errors = [line for line in pictures if (' error 0 ' in line) == line.startswith(('stacks', 'wrong'))]
        good = same and len(pictures) == PICTURES and not empty and not errors
        print(f'{"PASS" if good else "FAIL"} {depth} bits: {len(pictures)} pictures, the same with the queue: {same}; '
              f'empty {empty}, errors {errors}')
        slopes = {line.split()[0]: [int(v) / 10 for v in line.split()[1:]] for line in got['1'] if line.startswith('gradient')}
        # The middle of each strip of 16 pixels on the way from 0 to 32.
        wanted = [(x + 8) / 128 * 0.125 * 255 for x in range(0, 128, 16)]
        far = {name: max((abs(a - b) for a, b in zip(values, wanted)), default=99) for name, values in slopes.items()}
        smooth = far.get('gradient-0', 99) < 1.0 and (far.get('gradient-1', 0) > 1.5 if depth == 16 else far.get('gradient-1', 99) < 1.0)
        print(f'{"PASS" if smooth else "FAIL"} {depth} bits: a gradient is off by {far}')
        failed |= not good or not smooth
    print(f'OPENGL QUEUE {"FAIL" if failed else "PASS"}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
