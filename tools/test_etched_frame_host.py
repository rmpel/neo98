#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An SS_ETCHEDFRAME leaves the controls inside it alone.

tools/etched_frame_fixture.c shows the progress box of CorelDRAW 10's setup:
labels, a progress bar and an animation under an etched frame of the size of
the box. Neo98 filled the frame with the colour of the dialog whenever it
painted it, so each step of the bar wiped the rest of the box.

    build/analysis-venv/bin/python tools/test_etched_frame_host.py [--no-build]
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

STEPS = ('shown', 'first text', 'second text', 'bar', 'frame', 'box', 'playing')
EXPECTED = [f'{step}: text1=1 text2=1 bar=1 edge=1' for step in STEPS]
EXPECTED.insert(-1, 'animation: seen')
EXPECTED.append('DONE')


def main():
    out = neo98.output_directory('etched-frame')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/etched_frame_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4', '-lkernel32',
                    '-luser32', '-lgdi32', '-lcomctl32', '-o', str(drive / 'ETCHED.EXE')], check=True)
    got, log = plain_fixture.run(out, binary, drive, 'C:\\ETCHED.EXE', 'C:\\ETCHED.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    failed = 0
    for index, line in enumerate(EXPECTED):
        mine = got[index] if index < len(got) else None
        failed += mine != line
        print(f'ok   {line}' if mine == line else f'FAIL {line}\n     Neo98: {mine}')
    if failed or len(got) != len(EXPECTED):
        print(f'etched frame host: {failed} checks fail; log: {out / "log.txt"}')
        return 1
    print(f'etched frame host: all {len(EXPECTED)} lines')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
