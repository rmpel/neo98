#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Child windows moved and sized with the mouse and the keyboard, against Windows 98.

tools/child_drag_fixture.c drags an MDI child, windows in it and a window of
its own: by the caption and the corners, past the edge of the parent, given
up with Escape, from the keyboard, sent SC_MOVE | HTCAPTION by the program,
and as the form designer of Visual Basic does it. It notes the messages the
window gets, where the window and the pointer's limits are during the drag,
and the end. tools/child_drag_windows98.txt is what the same program wrote in
Windows 98 SE under QEMU (640x480); every scene must give the same lines.
A line that repeats the one before counts once: each key of the keyboard
makes two steps in Windows and one here.

Before, child windows could not be moved or sized at all (issue 203), a
program that sent SC_MOVE | HTCAPTION with 0 for the point saw its window
jump, and a click on a caption already drew the outline.

    build/analysis-venv/bin/python tools/test_child_drag_host.py [--no-build]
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

REFERENCE = Path(__file__).resolve().parent / 'child_drag_windows98.txt'
# What Neo98 does otherwise, and why it may stay: scene -> (Windows, Neo98).
GAPS = {
    # The parent reaches past the screen; Windows keeps its rectangle.
    'designer': ('clip 68 96 712 561', 'clip 68 96 640 480'),
}


def scenes(lines):
    """Scene -> its lines, without repeats; the lines outside a scene under ''."""
    found, name = {'': []}, ''
    for line in lines:
        if line.startswith('scene '):
            name = line[6:]
            found[name] = []
            continue
        if line in ('done', 'MEASURE_DONE'):
            continue
        if line.startswith(('restored ', 'minimized again ', 'client ')):
            found[''].append(line)
        elif not found[name] or found[name][-1] != line:
            found[name].append(line)
    return found


def main():
    want = scenes(REFERENCE.read_text().splitlines())
    lines, out = fixture_lines.run('child-drag', 'child_drag_fixture.c', 'CHILDDRG.EXE', 'C:\\CHILDDRG.TXT',
                                   desktop='640x480', deadline=110, no_build='--no-build' in sys.argv)
    have = scenes(lines)
    checks = {'the program ran to its end': bool(lines) and 'done' in lines}
    for name, expected in want.items():
        got = have.get(name, [])
        if name in GAPS:
            expected = [line.replace(*GAPS[name]) for line in expected]
        wrong = [(a, b) for a, b in zip(expected + ['nothing'] * len(got), got + ['nothing'] * len(expected))
                 if a != b]
        for a, b in wrong[:3]:
            print(f'  {name or "the windows"}: {a} (Neo98: {b})', flush=True)
        checks[f'{name or "the windows"}: {len(expected)} lines as in Windows 98 SE'] = not wrong
    return fixture_lines.report('child drag host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
