#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
r"""Shared folders of the network in Windows, without a server.

NEO98_TEST_SHARES makes a folder of the host the computer BETA of the network
(tools/host_network/service.cpp); its folders are the shares. A program of
Windows (tools/network_shares_fixture.c) opens them by their names and as
drives, with the file calls of KERNEL32 and with WNet of MPR.DLL, which asks
the network provider NEO98NP.DLL. It starts itself and a DOS program from
there. The volume over a real server is tools/test_host_smb.py.

    build/analysis-venv/bin/python tools/test_network_shares_host.py [--no-build] [--keep] [--kms KMS]
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import win98_c  # noqa: E402
from test_support import CLONE  # noqa: E402

BINARY = ROOT / 'build/native-app/neo98-kms'
WORK = ROOT / 'build/network-shares'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--keep', action='store_true', help='keep the copy of the drive')
    parser.add_argument('--kms', type=Path, default=BINARY)
    args = parser.parse_args()
    if not args.no_build:
        native_app.build_kms_host(vulkan=False)
    shutil.rmtree(WORK, ignore_errors=True)
    drive, beta, settings = WORK / 'c', WORK / 'beta', WORK / 'settings'
    below = beta / 'games/Long Folder Name'
    below.mkdir(parents=True)
    (beta / 'locked').mkdir()
    settings.mkdir()
    (beta / 'locked.login').write_text('bob secret\n')
    (beta / 'locked/a.txt').write_text('in')
    (beta / 'games/readme.txt').write_text('hello')
    (below / 'near.txt').write_text('near')
    # INT 21h: create MADE.TXT, exit with the carry flag as the status.
    (below / 'MAKE.COM').write_bytes(bytes.fromhex('ba110131c9b43ccd2119c0f7d8b44ccd21') + b'MADE.TXT\0')
    pristine = win98_c.use_pristine()
    subprocess.run([*CLONE, str(pristine), str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    program = drive / 'SHARES.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', '-fno-builtin', str(ROOT / 'tools/network_shares_fixture.c'), '-nostartfiles', '-nostdlib',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-lmpr', '-luser32', '-lkernel32', '-o', str(program)], check=True)
    shutil.copy2(program, below / 'SHARES.EXE')
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_KEYMAP='US', NEO98_KMS_OUTPUT='image:640x480',
               NEO98_SETTINGS_DIR=str(settings), NEO98_TEST_SHARES=f'BETA={beta}')
    for variable in ('DISPLAY', 'WAYLAND_DISPLAY', 'NEO98_KMS_CARD', 'NEO98_HOST_INPUT'):
        env.pop(variable, None)
    try:
        result = subprocess.run([str(args.kms), '--drive-c', str(drive), '--desktop', '640x480', '--exe', 'C:\\SHARES.EXE',
                                 '--time-limit', '150'], cwd=ROOT, env=env, capture_output=True, text=True, errors='replace', timeout=200)
        (WORK / 'log.txt').write_text(result.stdout + result.stderr)
        written = win98_c.path('C:\\SHARES.TXT', drive)
        text = written.read_text('cp1252') if written else ''
        (WORK / 'answers.txt').write_text(text)
    finally:
        if not args.keep:
            shutil.rmtree(drive, ignore_errors=True)
            win98_c.journal(drive).unlink(missing_ok=True)
            Path(str(drive) + '.clock').unlink(missing_ok=True)
    print(text or f'The program wrote nothing, see {WORK / "log.txt"}')
    # What Windows wrote lies in the folder of the host.
    checks = {
        'moved': (below / 'Moved.txt').exists() and (below / 'Moved.txt').read_text() == 'written',
        'copied back': (beta / 'games/Back.txt').exists(),
        'made by DOS': any(p.name.upper() == 'MADE.TXT' for p in below.iterdir()),
        'deleted': not (beta / 'games/Third.txt').exists() and not (beta / 'games/sub').exists(),
    }
    missing = [name for name, right in checks.items() if not right]
    if missing:
        print('FAIL on the host:', ', '.join(missing))
    sys.exit(0 if 'NETWORK SHARES PASS' in text and not missing else 1)


if __name__ == '__main__':
    main()
