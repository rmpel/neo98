#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The keyboard after NEO98 lost the focus and got it back while a message
box or a dialog is open.

Another application of the host in front of NEO98 takes the foreground from
the guest's window, and the return gives it back at the next message read
(Application::HostActivation, ServeHostRequests). Only a call of GetMessage
or PeekMessage did that: a message box reads its messages inside USER, so
its window stayed without the foreground and the focus, and no key reached
it until a click. The same was the matter after a saved state was loaded
when the new window of the host got the focus a moment late.

tools/modal_return_fixture.c has no timer and no other thread. The focus
goes and comes back in front of its own window, a message box and a dialog;
the window in front before is in front again without any other input, and
Enter answers it.

    build/analysis-venv/bin/python tools/test_modal_return_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = ['key=1', 'box=1', 'dialog=1', 'done=1']


def away(key: str) -> list[str]:
    """The focus goes and comes back; who is in front before, meanwhile and
    after it; then a key."""
    return ['0:idle=500', '0:tops=1', '0:activation=0', '0:idle=500', '0:tops=1', '0:activation=1', '0:idle=500',
            '0:tops=1', f'0:key={key}', '0:idle=500']


def main():
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('modal-return')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('modal_return_fixture.c', drive / 'MODRET.EXE')
    steps = ['1:wait=ModalReturn', *away('4b'), '0:key=4d', '0:wait=#32770', *away('0d'),
             '0:key=44', '0:wait=#32770', *away('0d'), '0:key=51']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_HOST_INPUT=';'.join(steps), NEO98_HOST_INPUT_ONCE='1')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    (out / 'settings').mkdir()
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MODRET.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=120)
    written = win98_c.path('C:\\MODRET\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    text = (out / 'log.txt').read_text(errors='replace')
    tops = [(int(a, 16), int(b, 16)) for a, b in re.findall(r'HOST tops foreground=([0-9a-f]+) focus=([0-9a-f]+)', text)]
    checks = {f'each window got its key: {",".join(got)}': got == EXPECTED,
              f'nine looks at the window in front ({len(tops)})': len(tops) == 9}
    for i, name in enumerate(('window', 'message box', 'dialog')):
        before, meanwhile, after = (tops[i * 3:i * 3 + 3] + [(0, 0)] * 3)[:3]
        checks[f'{name}: in front and with the focus before'] = bool(before[0] and before[1])
        # The macOS host tells the guest of the other application only in the
        # seamless view; in its window it gives the foreground back at once.
        if sys.platform != 'darwin':
            checks[f'{name}: not while the other application is in front'] = meanwhile == (0, 0)
        checks[f'{name}: in front again with the same focus ({after[0]:x},{after[1]:x})'] = after == before != (0, 0)
    for check, passed in checks.items():
        print('ok  ' if passed else 'FAIL', check, flush=True)
    passed = all(checks.values())
    if not passed:
        print('    log:', out / 'log.txt')
    print(f'modal return host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if passed else 1


if __name__ == '__main__':
    raise SystemExit(main())
