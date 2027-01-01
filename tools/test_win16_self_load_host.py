#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A 16-bit program that loads itself (flag 0800h of the NE header) starts.

Such a program brings a loader in its first segment, and KERNEL calls it for
the others (src/win16_self_load.cpp). The packed programs of the Blinker linker
are made this way, among them the "InstallShield Self-Extracting Stub" of many
downloads of 1996 to 2000, which Neo98 refused with error 11: the demo of
Indiana Jones and the Infernal Machine is one.

tools/self_load_win16_fixture.asm is a whole program of that kind with a loader
of its own. The test packs its second and third segment, so that only the
loader can make them, runs it on a copy of drive C: and reads the lines it
writes: that it runs with its own data segment, that its code lies behind the
handle its loader made, what EntryAddrProc answers for __AHINCR, that its local
heap grows, and that GlobalHandle has the handle in AX and the selector in DX.
A program whose loader's table lacks its mark must still be refused.

    build/analysis-venv/bin/python tools/test_win16_self_load_host.py [--no-build]
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = ['instance=1', 'code=1', 'increment=1', 'heap=1', 'handle=1']


def packed(image, mark=b'A0'):
    """The program with its segments two and three turned around."""
    image = bytearray(image)
    base = struct.unpack_from('<I', image, 0x3c)[0]
    table = base + struct.unpack_from('<H', image, base + 0x22)[0]
    shift = struct.unpack_from('<H', image, base + 0x32)[0]
    for number in (2, 3):
        sector, size = struct.unpack_from('<HH', image, table + 8 * (number - 1))
        start = sector << shift
        image[start:start + size] = bytes(byte ^ 0x5a for byte in image[start:start + size])
    first = struct.unpack_from('<H', image, table)[0] << shift
    assert image[first:first + 2] == b'A0'
    image[first:first + 2] = mark
    return bytes(image)


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('win16-self-load')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    plain = out / 'plain.exe'
    subprocess.run(['nasm', '-f', 'bin', '-o', str(plain), str(ROOT / 'tools/self_load_win16_fixture.asm')],
                   check=True, env=neo98.tool_environment())
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    (drive / 'SELFLOAD.EXE').write_bytes(packed(plain.read_bytes()))
    (drive / 'SELFBAD.EXE').write_bytes(packed(plain.read_bytes(), b'B0'))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='40',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)

    def run(program):
        with (out / f'{program}.log').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', f'C:\\{program}.EXE',
                            '--quiet', '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                            str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=120)
        return (out / f'{program}.log').read_text(errors='replace')

    failed = 0
    try:
        log = run('SELFLOAD')
        written = win98_c.path('C:\\SELFLOAD.TXT', drive)
        got = written.read_bytes().decode('latin1').replace('\r', '').splitlines() if written else []
        refused = run('SELFBAD')
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    for index, want in enumerate(EXPECTED):
        have = got[index] if index < len(got) else None
        failed += have != want
        print('ok  ' if have == want else 'FAIL', want, '' if have == want else f'got: {have}', flush=True)
    checks = [('the program ran to its end', len(got) == len(EXPECTED) and 'FAULT BOX' not in log),
              ('a program without the mark is refused with error 11',
               'refused by the NE loader, error 11' in refused)]
    for name, good in checks:
        failed += not good
        print('ok  ' if good else 'FAIL', name, flush=True)
    total = len(EXPECTED) + len(checks)
    print(f'win16 self-loading program: {total - failed} of {total}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
