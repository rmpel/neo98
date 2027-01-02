#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""wsprintfA and wvsprintfA with a pointer that leads nowhere.

KERNEL32 formats inside an exception frame: a string, a format or an output it
cannot reach leaves an empty text and answers 0. JONES3D.EXE, the starter of
Indiana Jones and the Infernal Machine, hands "%s" a null pointer, and Neo98
ended it with "Guest read violates page protection at 00000000" (#180).

    build/analysis-venv/bin/python tools/test_printf_fault_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

EXPECTED = [
    'null string: 0 ""',
    'null string after text: 0 ""',
    'stray string: 0 ""',
    'null arguments: 0 ""',
    'null format: 0 ""',
    'null output: 0 ""',
    'output ends: 0 ""',
    'wsprintf: 0 ""',
    'good: 11 "one and two"',
    'MEASURE_DONE',
]


def main():
    out = ROOT / 'build/printf-fault'
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('printf_fault_fixture.c', drive / 'PRINTF.EXE')
    lines, log = plain_fixture.run(out, binary, drive, 'C:\\PRINTF.EXE', 'C:\\PRINTF.TXT', 60)
    shutil.rmtree(drive, ignore_errors=True)
    failed = 0
    for i, wanted in enumerate(EXPECTED):
        got = lines[i] if i < len(lines) else '(nothing)'
        failed += got != wanted
        print(f"{'ok  ' if got == wanted else 'FAIL'} {wanted}" + ('' if got == wanted else f'   got: {got}'))
    if failed:
        print(log[-2000:])
        sys.exit(f'PRINTF FAULT FAIL: {failed} of {len(EXPECTED)}')
    print('PRINTF FAULT PASS')


if __name__ == '__main__':
    main()
