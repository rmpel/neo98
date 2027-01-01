#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The .KBD files of Windows 98 and the keyboard of the host's session.

tools/test_keyboard_file.cpp reads files made from the seven layouts of the
runtime (src/win98_keyboard_layouts.h) and gets the same characters from them,
and gets through broken files under AddressSanitizer. With an installation and
a tool that opens its cabinets (cabextract or 7z) it reads the 56 files of
MULTILNG.INF: the seven give what the runtime's own tables give, and the keys
of each Linux keyboard lead to the layout of Windows for it.
docs/KEYBOARD-MAP.md.

    python3 tools/test_keyboard_file.py
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def layout_files(out):
    """The KBD files of the installation's cabinets, with names in small letters; None without them."""
    cabinets = Path(os.environ.get('NEO98_WIN98_ROOT') or ROOT / 'build/win98-c') / 'WINDOWS/OPTIONS/CABS'
    tool = shutil.which('cabextract') or shutil.which('7z') or shutil.which('7zz')
    first = cabinets / 'WIN98_21.CAB'
    if not tool or not first.is_file():
        return None
    folder = out / 'layouts'
    folder.mkdir()
    # One set of volumes: any of them leads to all the others.
    command = ([tool, '-q', '-F', '*.kbd', '-d', str(folder), str(first)] if 'cabextract' in Path(tool).name
               else [tool, 'e', '-y', '-r', f'-o{folder}', str(first), '*.kbd'])
    subprocess.run(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
    for path in list(folder.rglob('*')):
        if path.is_file() and path.name != path.name.lower():
            path.rename(path.with_name(path.name.lower()))
    return folder if (folder / 'kbdsw.kbd').is_file() else None


def main():
    out = neo98.output_directory('keyboard-file')
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    binary = out / 'test-keyboard-file'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-Wall', '-Werror', '-fsanitize=address,undefined',
                    '-I', str(ROOT / 'tools'), str(ROOT / 'tools/test_keyboard_file.cpp'), '-o', str(binary)],
                   env=neo98.tool_environment(), check=True)
    folder = layout_files(out)
    print(f'layout files: {folder or "no installation or no tool for its cabinets, the made files only"}')
    result = subprocess.run([str(binary)] + ([str(folder)] if folder else []), capture_output=True, text=True, timeout=300)
    print(result.stdout + result.stderr, end='')
    return 0 if result.returncode == 0 and 'KEYBOARD FILE PASS' in result.stdout else 1


if __name__ == '__main__':
    sys.exit(main())
