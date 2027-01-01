#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An OpenGL game on the whole screen shows its picture in every mode.

On a screen of 16 bits the picture of the GPU goes to the monitor in place of
the bytes of the screen (Gpu::Backend::ShowAs), as it does on one of 32 bits.
Whoever wants the bytes still gets the picture: the screenshot here, the mouse
pointer, a window on top, what GDI draws, GetPixel, and the screen of Windows
when OpenGL ends. The fixture goes through these parts
(tools/opengl_screen_fixture.c).

On Linux the test also looks at the window of the host itself, and asks that
the GPU showed the pictures without a copy through the processor, where the
display server lets the driver do that.

    build/analysis-venv/bin/python tools/test_opengl_screen_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import ctypes as C
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402

# What each part shows, and what is in the middle of the screen.
GREY, WHITE = (192, 192, 192), (255, 255, 255)
PARTS = (('alone', None), ('with the pointer', None), ('alone again', None), ('behind a message, waiting', GREY),
         ('behind a message, drawing', GREY), ('the message is gone', None), ('a box of GDI', WHITE), ('the next pictures', None),
         ('OpenGL has ended', None))
QUARTERS = {(200, 150): (255, 0, 0), (600, 150): (0, 255, 0), (200, 450): (0, 0, 255), (600, 450): (128, 128, 128)}


def software_driver(env):
    """Xvfb has no DRI3, so a hardware driver cannot show its pictures there;
    Mesa's software driver takes the same way through the host."""
    from linux_x11_test import X11
    x = X11()
    x.x.XQueryExtension.argtypes = [C.c_void_p, C.c_char_p, *([C.POINTER(C.c_int)] * 3)]
    dri3 = x.x.XQueryExtension(x.display, b'DRI3', *[C.byref(C.c_int()) for _ in range(3)])
    if not dri3 and not env.get('VK_DRIVER_FILES') and not env.get('VK_ICD_FILENAMES'):
        found = sorted(Path('/usr/share/vulkan/icd.d').glob('*lvp*.json'))
        if found:
            env['VK_DRIVER_FILES'] = env['VK_ICD_FILENAMES'] = str(found[0])
            return x, True
    return x, False


def wrong(picture, middle):
    """What is not right in a picture of the screen, at any size."""
    from PIL import Image
    if not picture.exists():
        return [f'no {picture.name}']
    image = Image.open(picture).convert('RGB')
    want = dict(QUARTERS)
    want[310, 210] = middle or QUARTERS[200, 150]
    want[490, 210] = middle or QUARTERS[600, 150]
    want[310, 390] = middle or QUARTERS[200, 450]
    want[490, 390] = middle or QUARTERS[600, 450]
    bad = []
    for (x, y), colour in want.items():
        got = image.getpixel((x * image.width // 800, y * image.height // 600))
        if any(abs(a - b) > 12 for a, b in zip(got, colour)):
            bad.append(f'{picture.name}: {x},{y} is {got}, not {colour}')
    return bad


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    linux = sys.platform != 'darwin'
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build else build_host())
    failed = False
    usual = list(plain_fixture.FLAGS)
    for depth in (16, 32):
        out = neo98.output_directory(f'opengl-screen-{depth}')
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        drive = plain_fixture.drive_for(out)
        plain_fixture.FLAGS = [*usual, f'-DDEPTH={depth}']
        plain_fixture.build('opengl_screen_fixture.c', drive / 'GLSCREEN.EXE', ('kernel32', 'user32', 'gdi32', 'opengl32'))
        env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='90', NEO98_PRESENT_STATS='1',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
        for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_GPU'):
            env.pop(key, None)
        x, direct = None, False
        if linux:
            env.update(SDL_VIDEODRIVER='x11', GDK_BACKEND='x11')
            x, direct = software_driver(env)
        else:
            env['SDL_VIDEODRIVER'] = 'dummy'
        env['NEO98_HOST_INPUT'] = '0:cursor=0;' + ''.join(
            f'{i}:waitfile={out / f"shot.{i}"};{i}.01:shot={out / f"shot{i}.png"};' for i in range(1, len(PARTS) + 1))
        problems = []
        with (out / 'log.txt').open('wb') as log:
            host = subprocess.Popen([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', r'C:\GLSCREEN.EXE', '--quiet',
                                     '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                                     '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                                    cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)

            def wait(path, seconds=30):
                until = time.monotonic() + seconds
                while not path.exists() and host.poll() is None and time.monotonic() < until:
                    time.sleep(.02)
                return path.exists()

            try:
                for i, (name, middle) in enumerate(PARTS, 1):
                    if not wait(drive / f'GLSCREEN.{i}'):
                        problems.append(f'{name}: the program did not get there')
                        break
                    time.sleep(.3)
                    bad = []
                    # The window comes first: the screenshot reads the
                    # picture back.
                    canvas = next((w for w in x.windows(host.pid) if (w['width'], w['height']) == (800, 600)), None) if x else None
                    if canvas:
                        x.capture(canvas['id'], out / f'window{i}.png')
                        bad += wrong(out / f'window{i}.png', middle)
                    elif x:
                        bad.append('no window of 800x600')
                    (out / f'shot.{i}').touch()
                    wait(out / f'shot{i}.png')
                    time.sleep(.1)
                    bad += wrong(out / f'shot{i}.png', middle)
                    problems += [f'{name}: {text}' for text in bad]
                    (drive / f'GLGO.{i}').touch()
                host.wait(timeout=60)
            except subprocess.TimeoutExpired:
                problems.append('the host did not end')
            finally:
                if host.poll() is None:
                    host.terminate()
                    host.wait(timeout=20)
        log = (out / 'log.txt').read_text(errors='replace')
        lines = (drive / 'GLSCREEN.TXT').read_text().split('\n') if (drive / 'GLSCREEN.TXT').exists() else []
        for line, name in zip([*lines, '', ''], ('game', 'end')):
            # GetPixel: blue, green, red, with the steps of 16 bits.
            words = line.split()
            read = [tuple(int(w[i:i + 2], 16) for i in (4, 2, 0)) for w in words[1:]]
            if words[:1] != [name] or len(read) != 4 or any(
                    abs(a - b) > 12 for got, want in zip(read, QUARTERS.values()) for a, b in zip(got, want)):
                problems.append(f'the program read {line.strip()!r} from the screen')
        stats = re.search(r'NEO98 PRESENT uploads=(\d+) presentations=(\d+) seconds=[0-9.]+ gpu=(\d+)', log)
        by_gpu = int(stats[3]) if stats else 0
        if direct and by_gpu < 20:
            problems.append(f'the GPU showed {by_gpu} pictures itself')
        failed |= bool(problems)
        print(f'{"FAIL" if problems else "PASS"} {depth} bits: '
              + ('; '.join(problems) if problems else f'{len(PARTS)} parts, {by_gpu} pictures shown by the GPU itself'), flush=True)
    print(f'OPENGL SCREEN {"FAIL" if failed else "PASS"}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
