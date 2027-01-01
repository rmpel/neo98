#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Keyboard layouts out of the files of Windows (#172).

  applet    Keyboard > Language > Add in the Control Panel: Swedish. SETUPX
            takes KBDSW.KBD out of the cabinets of the installation, USER
            loads it, and Preload\\2 has it. Before, the applet said "Windows
            could not copy the Swedish file".
  restart   the machine starts with both layouts, US first; left ALT and SHIFT
            change to Swedish and back, and the keys give a ring, a umlaut
            and the dead accent.
  api       LoadKeyboardLayout with a layout that has a file, with a second
            one of a language and with one that has none,
            UnloadKeyboardLayout and the last layout.
  person    a layout set in Windows stays over the next starts; NEO98_KEYMAP
            still decides over it.
docs/KEYBOARD-MAP.md.

    python3 tools/test_keyboard_layouts_host.py
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402
import plain_fixture  # noqa: E402
import win98_c  # noqa: E402
from test_keyboard_file import layout_files  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'build/native-app/neo98-host'


def run(out, drive, name, program, command, steps='', keymap='US', seconds=60):
    """One start of the machine; the lines of C:\\LAYOUTS.TXT and the host's log."""
    for old in ('LAYOUTS.TXT', 'READY.TXT'):
        (drive / old).unlink(missing_ok=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE=str(seconds),
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'), NEO98_HOST_INPUT=steps)
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_KEYMAP'):
        env.pop(key, None)
    if keymap:
        env['NEO98_KEYMAP'] = keymap
    (out / 'settings').mkdir(exist_ok=True)
    log = out / f'{name}.log'
    with log.open('wb') as stream:
        subprocess.run([str(HOST), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', program, '--command', command, '--quiet',
                        '--desktop', '640x480', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=stream, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=seconds + 120)
    written = win98_c.path('C:\\LAYOUTS.TXT', drive)
    lines = written.read_text('latin-1').splitlines() if written else []
    print(f'--- {name}', *lines, sep='\n', flush=True)
    return lines, log.read_text(errors='replace')


def main():
    out = neo98.output_directory('keyboard-layouts')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('keyboard_layouts_fixture.c', drive / 'KBLAYOUT.EXE', ('kernel32', 'user32', 'advapi32'))
    system = win98_c.path('C:\\WINDOWS\\SYSTEM', drive)
    checks = {}

    # The list of the applet has Turkish behind Swedish; T and Up choose it.
    # Then Return for the dialog, Apply and OK.
    steps = ('0:wait=#32770|Keyboard Properties;1:click=86,213;0:wait=#32770|Add Language;1.5:click=205,145;2:key=54;2.4:key=26;'
             f'2.8:key=0d;3.2:shot={out}/language.ppm;3.4:key=0d;4.2:click=358,426;7:shot={out}/applied.ppm;7.2:click=195,426')
    run(out, drive, 'applet', 'C:\\WINDOWS\\RUNDLL32.EXE', 'RUNDLL32.EXE shell32.dll,Control_RunDLL main.cpl,@1,1', steps, seconds=90)
    files = sorted(path.name.upper() for path in system.iterdir() if path.name.upper().startswith('KBD') and path.suffix.upper() == '.KBD')
    checks[f'applet: the file of the Swedish layout is on the drive: {files}'] = 'KBDSW.KBD' in files

    # ALT goes down first, so it is ALT and SHIFT in every order of release.
    change = '{0}:keydown=a4;{0}:keydown=a0;{0}.1:keyup=a0;{0}.1:keyup=a4;'
    steps = ('0:waitfile=' + str(drive / 'READY.TXT') + ';1:type=y;' + change.format(2) + '3:type=\u00e5\u00e4\u00f6;3.4:key=db;3.6:key=45;'
             + change.format(4) + '5:type=z;6:key=0d')
    lines, log = run(out, drive, 'restart', 'C:\\KBLAYOUT.EXE', 'KBLAYOUT.EXE type', steps)
    checks['restart: both layouts, US first'] = lines[:1] == ['start list 04090409 041d041d current 04090409 name 00000409']
    checks['restart: left ALT and SHIFT change the layout, the keys follow'] = lines[1:] == [
        'char 79', 'change 041d041d charset 0', 'char e5', 'char e4', 'char f6', 'char e9', 'change 04090409 charset 0', 'char 7a',
        'end list 04090409 041d041d current 04090409 name 00000409']
    checks['restart: the host names both'] = 'NEO98 HOST keyboard layouts US,0000041D' in log

    # A drive of its own: only the US layout is there, with two more files.
    other = out / 'api'
    other.mkdir()
    second = plain_fixture.drive_for(other)
    shutil.copy2(drive / 'KBLAYOUT.EXE', second / 'KBLAYOUT.EXE')
    shutil.copy2(next(path for path in system.iterdir() if path.name.upper() == 'KBDSW.KBD'), win98_c.path('C:\\WINDOWS\\SYSTEM', second) / 'KBDSW.KBD')
    lines, _ = run(other, second, 'api', 'C:\\KBLAYOUT.EXE', 'KBLAYOUT.EXE api')
    expected = ['start list 04090409 current 04090409 name 00000409', 'load 0000041d 0: 041d041d',
                'loaded list 04090409 041d041d current 04090409 name 00000409', 'scan 00dd 0632 ffff', 'map dd 1a',
                'key db: -1 b4 then 1 e9', 'change 041d041d charset 0', 'activate 04090409',
                'active list 04090409 041d041d current 041d041d name 0000041d', 'scan 00dd', 'map dd char 800000b4',
                'load 00020409 2: 00000000 error 50', 'change 04090409 charset 0', 'dvorak list 04090409 041d041d current 04090409 name 00000409',
                'e is on 12', 'load 00000409 0: 04090409',
                'back list 04090409 041d041d current 04090409 name 00000409', 'load 00000abc 0: 00000000 error 50',
                'load 0001041d 0: 00000000 error 50', 'unload 1', 'unloaded list 04090409 current 04090409 name 00000409', 'unload 0']
    checks['api: loading, changing and unloading'] = lines == expected
    if lines != expected:
        for index, line in enumerate(expected):
            if index >= len(lines) or lines[index] != line:
                print(f'line {index}: {lines[index] if index < len(lines) else "(none)"}, expected {line}')
    if folder := layout_files(out):
        shutil.copy2(folder / 'kbddv.kbd', win98_c.path('C:\\WINDOWS\\SYSTEM', second) / 'KBDDV.KBD')
        lines, _ = run(other, second, 'variant', 'C:\\KBLAYOUT.EXE', 'KBLAYOUT.EXE api')
        checks['variant: Dvorak takes the place of US'] = {'load 00020409 2: f0020409', 'dvorak list f0020409 041d041d current f0020409 name 00020409',
                                                          'e is on 20'} <= set(lines)

    lines, log = run(other, second, 'host', 'C:\\KBLAYOUT.EXE', 'KBLAYOUT.EXE preload', keymap=None)
    checks['person: the host decides first'] = 'NEO98 HOST keyboard map ' in log and 'chosen there' not in log and lines == ['set 0']
    for name in ('person', 'again'):
        lines, log = run(other, second, name, 'C:\\KBLAYOUT.EXE', 'KBLAYOUT.EXE api', keymap=None)
        checks[f'{name}: the layout set in Windows stays'] = lines[:1] == ['start list 040c040c current 040c040c name 0000040c'] and \
            'NEO98 HOST keyboard map FR from Windows: Preload 0000040C, chosen there' in log
    lines, log = run(other, second, 'named', 'C:\\KBLAYOUT.EXE', 'KBLAYOUT.EXE api', keymap='DE')
    checks['named: NEO98_KEYMAP decides'] = lines[:1] == ['start list 04070407 current 04070407 name 00000407']

    for text, okay in checks.items():
        print('ok  ' if okay else 'FAIL', text)
    print('KEYBOARD LAYOUTS', 'PASS' if all(checks.values()) else 'FAIL')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
