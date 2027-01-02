#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The instructions of the system in a Win32 program.

tools/system_instruction_fixture.c runs them one after the other inside an
exception frame. Windows 98 SE under QEMU passes over most of them (reading or
writing CR0 to CR4, HLT, CLI, STI, CLTS, INVD, WBINVD) and hands the program
an access violation without an address for the others. Neo98 ended the
program at the first: Tomb Raider III reads CR4 while it finds out about the
processor.

    build/analysis-venv/bin/python tools/test_system_instruction_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

GENERAL = 'exception c0000005 2 00000000 ffffffff'
# Windows 98 SE under QEMU, line for line. None: the value is one of the
# machine (the status word, a port), only that the program goes on counts.
WINDOWS = [
    ('cli', '11111111'), ('sti', '11111111'), ('smsw', None),
    ('read cr4', '11111111'), ('read cr0', '11111111'), ('read cr2', '11111111'), ('read cr3', '11111111'),
    ('read dr0', '00000000'), ('read dr6', '11111111'), ('read dr7', '11111111'),
    ('in al,61h', None), ('in al,dx', None), ('out 80h,al', '11111111'),
    ('rdpmc', GENERAL), ('rdmsr', GENERAL), ('clts', '11111111'), ('invlpg', GENERAL), ('wbinvd', '11111111'),
    ('hlt', '11111111'), ('ud2', 'exception c000001d 0 00000000 00000000'),
    ('read cr4 to ecx', '00000000'), ('invd', '11111111'),
    ('in ax,dx', None), ('in eax,dx', None), ('in al,378h', None),
    ('wrmsr', GENERAL), ('lldt', GENERAL), ('ltr', GENERAL), ('lgdt', GENERAL), ('lidt', GENERAL), ('lmsw', GENERAL),
    ('write dr0', '11111111'), ('write dr7', '00000000'),
    ('write cr2', '11111111'), ('write cr0', '11111111'), ('write cr4', '11111111'), ('write cr3', '11111111'),
]


def main():
    lines, out = fixture_lines.run('system-instruction', 'system_instruction_fixture.c', 'SYSINS.EXE',
                                   'C:\\SYSINS.TXT', libraries=(), no_build='--no-build' in sys.argv, deadline=60)
    got = dict(line.split('=', 1) for line in lines if '=' in line)
    checks = {}
    for name, value in WINDOWS:
        have = got.get(name)
        # FEX (the macOS host) stops at LGDT as at code it cannot read: an
        # access violation as well, with the address of the instruction.
        if name == 'lgdt' and sys.platform == 'darwin':
            value = have if (have or '').startswith('exception c0000005') else value
        checks[f'{name}: {have}' + ('' if value in (None, have) else f', Windows {value}')] = \
            have is not None and (have == value if value else not have.startswith('exception'))
    checks['the program came to its end'] = 'MEASURE_DONE' in lines
    return fixture_lines.report('system instruction host', checks, out)


if __name__ == '__main__':
    raise SystemExit(main())
