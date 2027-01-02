#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Minimized child windows and the mouse in the host: a minimized MDI child
is a small caption at the bottom of its parent, with an icon and the buttons
Restore, Maximize and Close, and every click on it does what Windows 98 SE
does (tools/minimized_child_fixture.c, measured there under QEMU:
tools/minimized_child_windows98.txt)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

REFERENCE = Path(__file__).resolve().parent / 'minimized_child_windows98.txt'
# What Neo98 does otherwise, and why it may stay: step -> the lines it has more.
GAPS = {
    # The press that closes a menu is the menu's; its release comes through.
    'two slow clicks': ['one nclbuttonup 2'],
}


def steps(lines):
    """Step -> its lines."""
    found, name = {}, ''
    for line in lines:
        if line.startswith('step '):
            name = line[5:]
            found[name] = []
        elif name and line not in ('done', 'MEASURE_DONE'):
            found[name].append(line)
    return found


def main():
    want = steps(REFERENCE.read_text().splitlines())
    lines, out = fixture_lines.run('min-child', 'minimized_child_fixture.c', 'MINCHILD.EXE', 'C:\\MINCHILD.TXT',
                                   desktop='640x480', deadline=200, no_build='--no-build' in sys.argv)
    have = steps(lines)
    checks = {'the program ran to its end': bool(lines) and 'done' in lines}
    for name, expected in want.items():
        got = [line for line in have.get(name, []) if line not in GAPS.get(name, [])]
        wrong = [(a, b) for a, b in zip(expected + ['nothing'] * len(got), got + ['nothing'] * len(expected))
                 if a != b]
        for a, b in wrong[:3]:
            print(f'  {name}: {a} (Neo98: {b})', flush=True)
        checks[f'{name}: {len(expected)} lines as in Windows 98 SE'] = not wrong
    return fixture_lines.report('minimized child host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
