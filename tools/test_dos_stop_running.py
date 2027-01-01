#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The host ends a DOS machine whose program still runs.

The core leaves its nested native calls with a C++ exception then
(Neo98DosShutdown, tools/build_dosbox_pure.py). On Intel Macs the system's
unwinder lost its way through frames without a frame pointer, and closing the
window of a running DOS game ended all of Neo98 with SIGSEGV.

One program that computes, one that waits inside a BIOS call and one that
waits for a key, each without end; the probe stops them after two seconds.

    build/analysis-venv/bin/python tools/test_dos_stop_running.py
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('clang++'):
        print('SKIP: needs clang++')
        _sys.exit(77)

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
from test_dosbox_pure_core import build_probe  # noqa: E402

PROGRAMS = {
    'SPIN': 'ebfe',                      # more: jmp more
    'WAIT': 'b486b9010031d2cd15ebf5',    # more: mov ah,86h / mov cx,1 / xor dx,dx / int 15h / jmp more
    'KEY': 'b400cd16ebfa',               # more: mov ah,0 / int 16h / jmp more
}
STILL_RUNNING = 4   # what tools/probe_dosbox_pure.cpp returns when it had to stop the program


def main():
    out = ROOT / 'build/dos-stop-running'
    (ROOT / 'build/native-app').mkdir(parents=True, exist_ok=True)
    binary, _ = build_probe(ROOT / 'build/native-app')
    runs = {}
    for name, code in PROGRAMS.items():
        drive = out / name
        drive.mkdir(parents=True, exist_ok=True)
        (drive / f'{name}.COM').write_bytes(bytes.fromhex(code))
        runs[name] = subprocess.Popen([str(binary), '--drive', f'C={drive}', '--command', f'{name}.COM',
                                       '--seconds', '2'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=ROOT)
    failed = 0
    for name, process in runs.items():
        text = process.communicate(timeout=120)[0].decode(errors='replace')
        (out / f'{name}.log').write_text(text)
        good = process.returncode == STILL_RUNNING and 'DOSVM stopped' in text and 'finished=0' in text
        failed += not good
        print(f"{'ok  ' if good else 'FAIL'} {name}: exit {process.returncode}", flush=True)
        if not good:
            print(text[-3000:])
    if failed:
        sys.exit(f'DOS STOP RUNNING FAIL: {failed} of {len(runs)}')
    print('dos stop running: every machine ended')


if __name__ == '__main__':
    main()
