#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build build/neoME.app and build/neoME.dmg (docs/BUILDING.md).

    python3 neo98.py app # the bundle
    python3 neo98.py dmg # the bundle in a disk image with a link to /Applications
                         # (build/Neo98-Intel.dmg on an Intel Mac)

The bundle carries everything the host reads at run time, so it starts on a
Mac without this checkout, without Homebrew and without Python:

    Contents/MacOS/neoME build/native-app/neo98-host, symbols stripped
    Contents/Resources/neoME.layout the fields of a saved state of this very program (tools/state_layout.py)
    Contents/MacOS/neo98-dock-helper the Dock icon of a guest program (tools/host_dock.h)
    Contents/Frameworks/ every library `otool -L` names outside the
                                       system (SDL2, the SDL3 it opens, Unicorn)
                                       and the DOS machine, install names set to
                                       @rpath, the program's only rpath
                                       @executable_path/../Frameworks
    (no file of Win98: registry and system font come from the machine folder
     at start, tools/host_registry.h)
    Contents/Resources/setup/tools/ the Python files of the setup assistant
                                       (tools/setup_winme.py and what it imports;
                                       standard library only, run by the toolkit's Python)
    Contents/Resources/toolkit/ QEMU, mtools, cabextract, tesseract and Python for setup
                                       (tools/setup_toolkit.py)
    Contents/Resources/soundfonts/ the free SoundFont of Machine > MIDI instruments (tools/included_soundfont.py)
    Contents/Resources/neoME.icns the icon, drawn by this file
    Contents/Resources/release.json only in the packages of the release workflow: this app updates itself
                                       (write_release, docs/UPDATES.md)
    Contents/Info.plist names the app as opener of.exe,.com,.bat,.pif,.lnk,.scr and viewer of.iso,.nrg and.cue,
                                       and the service "Open as game machine" for.exe and.com in the Finder

The signature is ad hoc; nothing is notarised.
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))

import build_host_devices  # noqa: E402
from included_soundfont import install as install_soundfont  # noqa: E402
from update_app import PACKAGES  # noqa: E402

BUILD = ROOT / 'build'
APP = BUILD / 'neoME.app'
# The processor this app is for, by the names of tools/update_app.py.
PLATFORM = 'macos-x64' if platform.machine() == 'x86_64' else 'macos-arm64'
DMG = BUILD / PACKAGES[PLATFORM]
IDENTIFIER = 'local.neome'
# The Python files of the assistant, relative to tools/. setup_winme.py with
# --user and win98_import.py import nothing else.
SETUP_FILES = ('setup_winme.py', 'win98_import.py', 'win98_c.py', 'win98_folder.py', 'win98_short_names.py', 'win98_names.py',
               'win98_time_zone.py', 'win98_glide_driver.py', 'win98_first_boot.py', 'win98_cabs.py', 'win98_iso.py', 'win98_source.py', 'win98_boot.py',
               'import_registry.py', 'provenance.py', 'win98_isos.json', 'update_app.py')
SYSTEM_PREFIXES = ('/usr/lib/', '/System/')


# --- The icon -------------------------------------------------------------
# A window in the colours of Windows Me with "Me" in block letters, on a glow of
# four colours like its welcome screen. Drawn here with rectangles; no artwork
# of anyone else. Rendered once at 2048 pixels, most sizes of the iconset come
# from sips. A window does not fit in 16 or 32 pixels: those are drawn on their
# own pixels, with only the letters on a white middle.

class Canvas:
    def __init__(self, size):
        self.size = size
        self.rows = [bytearray(size * 4) for _ in range(size)]

    def span(self, y, x0, x1, colour):
        if 0 <= y < self.size:
            x0, x1 = max(0, int(x0)), min(self.size, int(x1))
            if x1 > x0:
                self.rows[y][x0 * 4:x1 * 4] = bytes(colour) * (x1 - x0)

    def rect(self, x0, y0, x1, y1, colour):
        for y in range(int(y0), int(y1)):
            self.span(y, x0, x1, colour)

    def rounded(self, x0, y0, x1, y1, radius, top, bottom):
        """A rounded rectangle with a vertical gradient from `top` to `bottom`."""
        height = y1 - y0
        for y in range(int(y0), int(y1)):
            t = (y - y0) / max(1, height - 1)
            colour = tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,)
            inset = 0
            if y < y0 + radius:
                d = y0 + radius - y - 0.5
                inset = radius - (radius * radius - d * d) ** 0.5
            elif y >= y1 - radius:
                d = y - (y1 - radius) + 0.5
                inset = radius - (radius * radius - d * d) ** 0.5
            self.span(y, x0 + inset, x1 - inset, colour)

    def glow(self, step, white):
        """Colours what is there with the glow, in blocks of `step` pixels."""
        unit = self.size / 1024
        for y in range(0, self.size, step):
            for x in range(0, self.size, step):
                colour = bytes(glow_colour((x + step / 2) / unit, (y + step / 2) / unit, white))
                for row in self.rows[y:y + step]:
                    for at in range(x * 4, (x + step) * 4, 4):
                        if row[at + 3]:
                            row[at:at + 3] = colour

    def gradient_x(self, x0, y0, x1, y1, left, right):
        row = bytearray()
        for x in range(int(x0), int(x1)):
            t = (x - x0) / max(1, x1 - x0 - 1)
            row += bytes(int(a + (b - a) * t) for a, b in zip(left, right)) + b'\xff'
        for y in range(int(y0), int(y1)):
            self.rows[y][int(x0) * 4:int(x1) * 4] = row

    def reduced(self, size):
        """The same picture at `size` pixels, each the mean of a whole block."""
        out, n = Canvas(size), self.size // size
        for y in range(size):
            for x in range(size):
                block = [row[at:at + 4] for row in self.rows[y * n:(y + 1) * n] for at in range(x * n * 4, (x + 1) * n * 4, 4)]
                alpha = sum(p[3] for p in block)
                if alpha:
                    out.rows[y][x * 4:x * 4 + 4] = bytes([*(round(sum(p[i] * p[3] for p in block) / alpha) for i in range(3)),
                                                          round(alpha / len(block))])
        return out

    def png(self, path):
        raw = b''.join(b'\0' + bytes(row) for row in self.rows)

        def chunk(kind, data):
            body = kind + data
            return struct.pack('>I', len(data)) + body + struct.pack('>I', zlib.crc32(body))
        Path(path).write_bytes(b'\x89PNG\r\n\x1a\n'
                               + chunk(b'IHDR', struct.pack('>IIBBBBB', self.size, self.size, 8, 6, 0, 0, 0))
                               + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


# Block letters on a 5x7 grid; the narrow "e" is for the smallest sizes.
LETTERS = {'M': ('#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'),
           'e': ('.....', '.....', '#####', '#...#', '#####', '#....', '#####')}
NARROW_E = ('....', '....', '####', '#..#', '####', '#...', '####')
# The dark blue of Windows Me's title bars. The green of the "Me" in Microsoft's
# logo is #66CC33, (0x66, 0xCC, 0x33, 255): closer to the original, but too pale
# to read at small sizes. src/neo98_oem_logo.h draws the same icon for System
# Properties and tools/linux_app.py has it as SVG: change all three.
LETTER_COLOUR = (0x0A, 0x24, 0x6A, 255)
YELLOW, GREEN, BLUE, RED = (245, 190, 40), (70, 165, 55), (35, 100, 205), (215, 60, 45)


def glow_colour(x, y, white):
    """The background at x, y of 1024: a colour in each corner, lighter to the
    middle; `white` widens the middle for letters that stand on it."""
    def mix(a, b, t):
        return [p + (q - p) * t for p, q in zip(a, b)]

    def limit(v):
        return min(1, max(0, v))
    across, down = limit((x - 250) / 524), limit((y - 250) / 524)
    across, down = across * across * (3 - 2 * across), down * down * (3 - 2 * down)
    corners = mix(mix(YELLOW, GREEN, across), mix(BLUE, RED, across), down)
    far = ((x - 512) ** 2 + (y - 512) ** 2) ** 0.5
    strength = limit(far / 470) ** 1.25 * (limit((far - 250) / 260) if white else 1)
    return [int(v) for v in mix((255, 255, 255), corners, strength)]


def draw_letters(c, left, top, cell, e):
    for x, letter in ((0, LETTERS['M']), (6, e)):
        for row, line in enumerate(letter):
            for column, mark in enumerate(line):
                if mark == '#':
                    gx, gy = round(left + (x + column) * cell), round(top + row * cell)
                    c.rect(gx, gy, round(left + (x + column + 1) * cell), round(top + (row + 1) * cell), LETTER_COLOUR)


def draw_window(c, u):
    """The window; returns its client area."""
    grey, white, dark, black = (212, 208, 200, 255), (255, 255, 255, 255), (128, 128, 128, 255), (0, 0, 0, 255)
    x0, y0, x1, y1, b = 212 * u, 262 * u, 812 * u, 762 * u, 10 * u
    # The 3D frame: light top and left, dark bottom and right.
    c.rect(x0, y0, x1, y1, black)
    c.rect(x0, y0, x1 - b, y1 - b, white)
    c.rect(x0 + b, y0 + b, x1 - b, y1 - b, dark)
    c.rect(x0 + b, y0 + b, x1 - 2 * b, y1 - 2 * b, grey)
    # Title bar with the gradient of Windows Me and three buttons.
    tx0, ty0, tx1, ty1 = x0 + 3 * b, y0 + 3 * b, x1 - 4 * b, y0 + 3 * b + 72 * u
    c.gradient_x(tx0, ty0, tx1, ty1, (10, 36, 106), (166, 202, 240))
    side = 52 * u
    for index in range(3):
        bx1 = tx1 - 10 * u - index * (side + 8 * u)
        bx0, by0 = bx1 - side, ty0 + 10 * u
        c.rect(bx0, by0, bx1, by0 + side, black)
        c.rect(bx0, by0, bx1 - 5 * u, by0 + side - 5 * u, white)
        c.rect(bx0 + 5 * u, by0 + 5 * u, bx1 - 5 * u, by0 + side - 5 * u, grey)
    # Client area, sunken, white.
    cx0, cy0, cx1, cy1 = tx0, ty1 + 2 * b, tx1, y1 - 4 * b
    c.rect(cx0, cy0, cx1, cy1, dark)
    c.rect(cx0 + b / 2, cy0 + b / 2, cx1, cy1, white)
    return cx0, cy0, cx1, cy1


def draw_icon(path, size=2048):
    """The icon with its window, or for 16 and 32 pixels only the letters."""
    small = size <= 32
    c = Canvas(size * 16 if small else size)
    u = c.size / 1024
    # The macOS icon shape: 824 of 1024 with a radius of 185.
    c.rounded(100 * u, 100 * u, 924 * u, 924 * u, 185 * u, (0, 0, 0), (0, 0, 0))
    c.glow(4, white=small)
    if small:
        c = c.reduced(size)
        cell = size // 16
        draw_letters(c, 3 * cell, (size - 7 * cell + 1) // 2, cell, NARROW_E)
    else:
        x0, y0, x1, y1 = draw_window(c, u)
        cell = 40 * u
        draw_letters(c, (x0 + x1 - 11 * cell) / 2, (y0 + y1 - 7 * cell) / 2, cell, LETTERS['e'])
    c.png(path)


def build_icon(target, work=None):
    # Two builds at once (two tests) each need their own work folder.
    work = Path(work) if work else BUILD / 'app-icon'
    shutil.rmtree(work, ignore_errors=True)
    iconset = work / 'neoME.iconset'
    iconset.mkdir(parents=True)
    master = work / 'icon-2048.png'
    draw_icon(master)
    for points in (16, 32, 128, 256, 512):
        for factor in (1, 2):
            pixels = points * factor
            name = f'icon_{points}x{points}' + ('@2x' if factor == 2 else '') + '.png'
            if pixels <= 32:
                draw_icon(iconset / name, pixels)
                continue
            subprocess.run(['/usr/bin/sips', '-z', str(pixels), str(pixels), str(master), '--out', str(iconset / name)],
                           check=True, capture_output=True)
    subprocess.run(['/usr/bin/iconutil', '-c', 'icns', str(iconset), '-o', str(target)], check=True)
    shutil.rmtree(work, ignore_errors=True)
    return target


# --- Libraries -------------------------------------------------------------

def tool(*command):
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout


def dependencies(binary):
    """The libraries `otool -L` names, without the binary's own id."""
    lines = tool('otool', '-L', str(binary)).splitlines()[1:]
    names = [line.strip().split(' (')[0] for line in lines if line.strip()]
    own = tool('otool', '-D', str(binary)).splitlines()[1:]
    return [name for name in names if name not in own]


def rpaths(binary):
    out, lines = [], tool('otool', '-l', str(binary)).splitlines()
    for index, line in enumerate(lines):
        if 'LC_RPATH' in line:
            out.append(lines[index + 2].strip().split(' ', 1)[1].rsplit(' (offset', 1)[0])
    return out


def resolve(name, binary, executable):
    """The file behind an install name of `binary`."""
    if name.startswith('@rpath/'):
        for base in rpaths(binary) + rpaths(executable):
            base = base.replace('@loader_path', str(Path(binary).parent)).replace('@executable_path',
                                                                                 str(Path(executable).parent))
            candidate = Path(base) / name[len('@rpath/'):]
            if candidate.exists():
                return candidate.resolve()
        raise RuntimeError(f'{binary}: cannot find {name} in its rpaths')
    if name.startswith('@loader_path/'):
        return (Path(binary).parent / name[len('@loader_path/'):]).resolve()
    if name.startswith('@executable_path/'):
        return (Path(executable).parent / name[len('@executable_path/'):]).resolve()
    return Path(name).resolve()


def sdl3_library(sdl2):
    """sdl2-compat opens SDL3 at run time, first as @loader_path/libSDL3.dylib."""
    if b'@loader_path/libSDL3.dylib' not in Path(sdl2).read_bytes():
        return None
    for base in [*(p.replace('@loader_path', str(Path(sdl2).parent)) for p in rpaths(sdl2)),
                 '/opt/homebrew/opt/sdl3/lib', '/usr/local/opt/sdl3/lib', '/opt/homebrew/lib', '/usr/local/lib']:
        candidate = Path(base) / 'libSDL3.dylib'
        if candidate.exists():
            return candidate.resolve()
    raise RuntimeError('sdl2-compat needs libSDL3.dylib and it was not found; brew install sdl3')


def collect_libraries(executable, frameworks, extra=()):
    """Copy every non-system library the program and its libraries name into
    `frameworks`. Returns {original install name or path: bundled file name}."""
    bundled = {}       # resolved source -> name in Frameworks
    renames = {}       # consumer (bundled path) -> [(old name, new name)]
    queue = [(Path(executable), Path(executable))]
    seen = set()

    def add(source, name=None):
        source = Path(source).resolve()
        if source not in bundled:
            bundled[source] = name or source.name
            target = frameworks / bundled[source]
            shutil.copyfile(source, target)
            target.chmod(0o755)
            queue.append((source, target))
        return bundled[source]

    for source, name in extra:
        add(source, name)
    while queue:
        source, target = queue.pop(0)
        if target in seen:
            continue
        seen.add(target)
        for name in dependencies(source):
            if name.startswith(SYSTEM_PREFIXES):
                continue
            library = resolve(name, source, executable)
            renames.setdefault(target, []).append((name, add(library)))
            if library.name.startswith('libSDL2'):
                sdl3 = sdl3_library(library)
                if sdl3:
                    add(sdl3, 'libSDL3.dylib')
    return bundled, renames


def fix_install_names(program, frameworks, renames):
    for library in sorted(frameworks.iterdir()):
        subprocess.run(['install_name_tool', '-id', f'@rpath/{library.name}', str(library)],
                       check=True, capture_output=True)
        for path in rpaths(library):
            subprocess.run(['install_name_tool', '-delete_rpath', path, str(library)], check=True, capture_output=True)
        subprocess.run(['install_name_tool', '-add_rpath', '@loader_path', str(library)], check=True, capture_output=True)
    for consumer, changes in renames.items():
        consumer = program if consumer.name == Path(program).name and consumer.parent != frameworks else consumer
        for old, new in changes:
            subprocess.run(['install_name_tool', '-change', old, f'@rpath/{new}', str(consumer)],
                           check=True, capture_output=True)
    for path in rpaths(program):
        subprocess.run(['install_name_tool', '-delete_rpath', path, str(program)], check=True, capture_output=True)
    subprocess.run(['install_name_tool', '-add_rpath', '@executable_path/../Frameworks', str(program)],
                   check=True, capture_output=True)


# --- Info.plist ------------------------------------------------------------

def document_type(name, extensions, role, types, rank='Alternate'):
    return {'CFBundleTypeName': name, 'CFBundleTypeExtensions': list(extensions), 'CFBundleTypeRole': role,
            'LSItemContentTypes': list(types), 'LSHandlerRank': rank, 'CFBundleTypeIconFile': 'neoME'}


def imported_type(identifier, description, extensions, conforms=('public.data',)):
    return {'UTTypeIdentifier': identifier, 'UTTypeDescription': description,
            'UTTypeConformsTo': list(conforms),
            'UTTypeTagSpecification': {'public.filename-extension': list(extensions)}}


# The entry "Open as game machine" in the context menu of the Finder
# (Rechtsklick > Dienste): a service of the app. macOS sends the chosen files
# to the provider of tools/host_game_menu.mm (openAsGameMachine:userData:error:)
# and starts the app for it when it does not run. The types are the program
# files a game machine can be made for. NSRequiredContext makes the service
# one that is on without a visit to the system settings, and keeps it to the
# Finder.
GAME_SERVICE_TYPES = ('com.microsoft.windows-executable', 'at.andreas-horvath.neo98.com')
GAME_SERVICE = {
    'NSMenuItem': {'default': 'Open as game machine'},
    'NSMessage': 'openAsGameMachine',
    'NSPortName': 'neoME',
    'NSSendFileTypes': list(GAME_SERVICE_TYPES),
    'NSRequiredContext': {'NSApplicationIdentifier': 'com.apple.finder'},
    # The app may have to start first; the provider only queues the files.
    'NSTimeout': '30000',
}


# --- The oldest macOS -------------------------------------------------------

def minimum_macos(path):
    """The oldest macOS a Mach-O file names, as (major, minor, patch): the
    minos of LC_BUILD_VERSION or the version of LC_VERSION_MIN_MACOSX, of a
    universal file the newest among its parts. None for any other file."""
    data = Path(path).read_bytes()
    if data[:4] == b'\xca\xfe\xba\xbe':
        count = struct.unpack_from('>I', data, 4)[0]
        starts = [struct.unpack_from('>I', data, 8 + 20 * index + 8)[0] for index in range(count)]
    else:
        starts = [0]
    found = []
    for start in starts:
        if data[start:start + 4] != b'\xcf\xfa\xed\xfe':
            continue
        commands, at = struct.unpack_from('<I', data, start + 16)[0], start + 32
        for _ in range(commands):
            command, size, first, second = struct.unpack_from('<4I', data, at)
            # LC_BUILD_VERSION names the platform first, 1 for macOS.
            value = second if command == 0x32 and first == 1 else first if command == 0x24 else None
            if value is not None:
                found.append((value >> 16, value >> 8 & 255, value & 255))
            at += size
    return max(found, default=None)


def app_minimum(folder):
    """The oldest macOS an app may name, such as '15.0': the major version of
    the newest its files name. The libraries are those of the machine that
    builds the app, so its macOS decides, and the app said 13 while they were
    made for 15. The version behind the point does not count: tesseract is
    stamped with that of the build machine (15.8.2). macOS starts such a file
    all the same; it compares only what the app names."""
    versions = [version for path in Path(folder).rglob('*') if path.is_file() and not path.is_symlink()
                and (version := minimum_macos(path))]
    if not versions:
        raise RuntimeError(f'{folder}: no program of macOS')
    return f'{max(versions)[0]}.0'


def documented_minimum():
    """The macOS the README asks for, such as '15.0'."""
    match = re.search(r'\bmacOS (\d+) or later\b', (ROOT / 'README.md').read_text())
    if not match:
        raise RuntimeError('README.md no longer says "macOS N or later"')
    return f'{match[1]}.0'


def published_version():
    """The version the release workflow builds, from NEO98_RELEASE_VERSION
    (v0.2.0 or 0.2.0); empty for every other build."""
    version = os.environ.get('NEO98_RELEASE_VERSION', '').strip().removeprefix('v')
    if version and not re.fullmatch(r'\d+(\.\d+){1,3}', version):
        raise RuntimeError(f'NEO98_RELEASE_VERSION is no version number: {version}')
    return version


def write_release(folder, platform):
    """release.json, by which a package knows its version and that it may
    replace itself with a newer one (tools/host_update.h). A build from a
    checkout has none: an update would exchange it for a release."""
    if published_version():
        (folder / 'release.json').write_text(json.dumps({'version': published_version(), 'platform': platform}) + '\n')


def release_version():
    """The version of the release workflow, else the newest release tag
    reachable from HEAD (v0.2.0 gives 0.2.0); 0.0 for a checkout without tags."""
    if published_version():
        return published_version()
    try:
        tag = subprocess.check_output(['git', 'describe', '--tags', '--abbrev=0', '--match', 'v[0-9]*'],
                                      cwd=ROOT, text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError):
        return '0.0'
    return tag[1:]


def info_plist(version, revision, minimum):
    return {
        'CFBundleName': 'neoME', 'CFBundleDisplayName': 'neoME', 'CFBundleIdentifier': IDENTIFIER,
        'CFBundleExecutable': 'neoME', 'CFBundlePackageType': 'APPL', 'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundleShortVersionString': version, 'CFBundleVersion': revision, 'CFBundleIconFile': 'neoME',
        'CFBundleDevelopmentRegion': 'en', 'LSMinimumSystemVersion': minimum,
        'LSApplicationCategoryType': 'public.app-category.utilities', 'NSHighResolutionCapable': True,
        'NSCameraUsageDescription': 'neoME shares the camera with Windows Me when requested.',
        'NSMicrophoneUsageDescription': 'neoME shares the microphone with Windows Me when a program records audio.',
        'NSLocalNetworkUsageDescription': 'neoME connects Windows Me to the computers and shared folders of your local network.',
        'NSLocationWhenInUseUsageDescription': 'neoME needs location permission to display Wi-Fi network names.',
        'NSLocationUsageDescription': 'neoME needs location permission to display Wi-Fi network names.',
        'NSPrincipalClass': 'NSApplication', 'NSSupportsAutomaticGraphicsSwitching': True,
        'NSHumanReadableCopyright': 'neoME, GPL-2.0-or-later. Windows Me is not included.',
        'NSServices': [GAME_SERVICE],
        'CFBundleDocumentTypes': [
            document_type('Windows program', ('exe', 'com', 'scr'), 'Shell',
                          ('com.microsoft.windows-executable', 'at.andreas-horvath.neo98.com',
                           'at.andreas-horvath.neo98.scr'), 'Default'),
            document_type('Windows batch file', ('bat',), 'Shell',
                          ('com.microsoft.batch-file', 'at.andreas-horvath.neo98.bat')),
            document_type('Windows shortcut', ('lnk', 'pif'), 'Shell',
                          ('at.andreas-horvath.neo98.lnk', 'at.andreas-horvath.neo98.pif'), 'Default'),
            document_type('CD image', ('iso', 'cue', 'nrg'), 'Viewer',
                          ('public.iso-image', 'at.andreas-horvath.neo98.cue', 'at.andreas-horvath.neo98.nrg')),
        ],
        'UTImportedTypeDeclarations': [
            imported_type('com.microsoft.windows-executable', 'Windows program', ('exe',),
                          ('public.data', 'public.executable')),
            imported_type('at.andreas-horvath.neo98.com', 'DOS program', ('com',)),
            imported_type('at.andreas-horvath.neo98.scr', 'Windows screensaver', ('scr',)),
            imported_type('at.andreas-horvath.neo98.bat', 'Windows batch file', ('bat',), ('public.text',)),
            imported_type('at.andreas-horvath.neo98.lnk', 'Windows shortcut', ('lnk',)),
            imported_type('at.andreas-horvath.neo98.pif', 'DOS program shortcut', ('pif',)),
            imported_type('at.andreas-horvath.neo98.nrg', 'Nero disc image', ('nrg',), ('public.data',)),
            imported_type('at.andreas-horvath.neo98.cue', 'CUE sheet', ('cue',), ('public.text',)),
        ],
    }


# --- The bundle ------------------------------------------------------------

def revision():
    try:
        return subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD'], cwd=ROOT, text=True).strip()
    except (OSError, subprocess.CalledProcessError):
        return 'unknown'


def signing_identity():
    """Use ad hoc signing unless the builder explicitly selects an identity.

    Do not include a developer's personal certificate merely because it is
    available in their login keychain.
    """
    return os.environ.get('NEO98_SIGN_IDENTITY') or '-'


def sign_qemu(path, identity='-'):
    """TCG needs its own JIT entitlement, including in ad-hoc builds."""
    options = ['--options', 'runtime', '--entitlements', str(ROOT / 'tools/qemu.entitlements')]
    if identity != '-':
        options.append('--timestamp')
    subprocess.run(['codesign', '--force', '--sign', identity, *options, str(path)],
                   check=True, capture_output=True)
    # --xml: since macOS 12 the default is a text form plistlib cannot read.
    result = subprocess.run(['codesign', '-d', '--entitlements', '-', '--xml', str(path)],
                            check=True, capture_output=True)
    if plistlib.loads(result.stdout).get('com.apple.security.cs.allow-jit') is not True:
        raise RuntimeError(f'{path}: missing allow-jit entitlement')


def seal(app):
    """Sign the bundle around programs and libraries that are signed already.

    The program carries the entitlement of Hypervisor.framework: ARM64
    programs run in a machine of that framework (docs/ARM64-APPS.md). With
    the hardened runtime of a release, the camera and the microphone also
    need theirs: without them macOS answers every capture with nothing,
    whatever the user allowed."""
    identity = signing_identity()
    signing_options = [] if identity == '-' else ['--options', 'runtime', '--timestamp']
    for command in (['--force', '--sign', identity, *signing_options, '--entitlements',
                     str(ROOT / 'tools/arm64_hypervisor.entitlements')], ['--verify', '--deep', '--strict']):
        result = subprocess.run(['codesign', *command, str(app)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(f'codesign {command[0]}: {result.stderr.strip()}')


def build_app(build=True, target=APP):
    from native_app import build_host, with_host_media
    from build_dosbox_pure import core_dylib
    binary = build_host() if build else BUILD / 'native-app/neo98-host'
    if not binary.is_file():
        raise RuntimeError(f'{binary} is missing; run python3 neo98.py build first')
    target = Path(target)
    staging = target.with_name(target.name + '.neu')
    shutil.rmtree(staging, ignore_errors=True)
    contents = staging / 'Contents'
    macos, frameworks, resources = contents / 'MacOS', contents / 'Frameworks', contents / 'Resources'
    for directory in (macos, frameworks, resources / 'setup/tools'):
        directory.mkdir(parents=True)
    program = macos / 'neoME'
    shutil.copyfile(binary, program)
    program.chmod(0o755)
    # The DOS machine is opened with dlopen, so otool does not name it.
    bundled, renames = collect_libraries(binary, frameworks, extra=[(core_dylib(), 'libdosbox-pure.dylib')])
    renames = {(program if consumer == Path(binary) else consumer): changes for consumer, changes in renames.items()}
    fix_install_names(program, frameworks, renames)
    subprocess.run(['strip', '-S', '-x', str(program)], check=True, capture_output=True)
    # The table of the fields of a saved state (tools/state_layout.py). It was made from the debug information of
    # this very link and names the program by its UUID, which strip and the
    # new install names leave alone; without it the app keeps no states of
    # Windows games and says so (tools/native_app.py, state_layout).
    layout = Path(str(binary) + '.layout')
    if layout.is_file():
        shutil.copyfile(layout, resources / 'neoME.layout')
    else:
        (resources / 'neoME.layout').unlink(missing_ok=True)
        print(f'warning: {layout} is missing; this app saves no states of Windows programs', file=sys.stderr)
    # The Dock icon of a guest program (tools/host_dock.h): the host copies it
    # into a bundle per program at run time.
    helper = macos / 'neo98-dock-helper'
    shutil.copyfile(Path(binary).with_name('neo98-dock-helper'), helper)
    helper.chmod(0o755)
    subprocess.run(['strip', '-S', '-x', str(helper)], check=True, capture_output=True)
    identity = signing_identity()
    signing_options = [] if identity == '-' else ['--options', 'runtime', '--timestamp']
    subprocess.run(['codesign', '--force', '--sign', identity, *signing_options, str(helper)], check=True, capture_output=True)
    for name in SETUP_FILES:
        shutil.copyfile(ROOT / 'tools' / name, resources / 'setup/tools' / name)
    # The setup toolkit (tools/setup_toolkit.py): what installing Windows from
    # the user's ISO needs, so the app needs no Homebrew and no Xcode tools.
    toolkit = ROOT / 'build/setup-toolkit'
    if (toolkit / 'manifest.json').is_file():
        shutil.copytree(toolkit, resources / 'toolkit', symlinks=True)
    else:
        print('warning: no setup toolkit (tools/setup_toolkit.py); ISO setup needs Homebrew tools', file=sys.stderr)
    shutil.copyfile(ROOT / 'COPYING', resources / 'COPYING')
    shutil.copyfile(ROOT / 'THIRD_PARTY.md', resources / 'THIRD_PARTY.md')
    shutil.copytree(ROOT / 'LICENSES', resources / 'LICENSES')
    install_soundfont(resources, bool(published_version()))
    build_icon(resources / 'neoME.icns', target.with_name(target.name + '.icon'))
    write_release(resources, PLATFORM)
    commit = revision()
    for name in build_host_devices.FILES:
        shutil.copy2(ROOT / 'build/host-devices' / name, resources / name)
    for name in (('MEDIACTR.EXE', 'MEDIACTR.LNK', 'service.neo98')
                 if with_host_media() else ()):
        (shutil.copytree if name == 'service.neo98' else shutil.copy2)(ROOT / 'build/host-media' / name, resources / name)
    # A build of one's own names the macOS it needs; a release needs the one
    # the README names.
    minimum = app_minimum(contents)
    if published_version() and minimum != documented_minimum():
        raise RuntimeError(f'The app needs macOS {minimum}, README.md says {documented_minimum()}')
    with (contents / 'Info.plist').open('wb') as output:
        plistlib.dump(info_plist(release_version(), commit, minimum), output)
    (contents / 'PkgInfo').write_bytes(b'APPL????')
    for library in sorted(frameworks.iterdir()):
        subprocess.run(['codesign', '--force', '--sign', identity, *signing_options, str(library)], check=True, capture_output=True)
    # Every Mach-O file of the toolkit needs the app's signature for notarization.
    for path in sorted((resources / 'toolkit').rglob('*')) if (resources / 'toolkit').is_dir() else ():
        if path.is_file() and not path.is_symlink() and path.read_bytes()[:4] in (
                b'\xcf\xfa\xed\xfe', b'\xca\xfe\xba\xbe', b'\xbe\xba\xfe\xca'):
            if path == resources / 'toolkit/bin/qemu-system-i386':
                sign_qemu(path, identity)
            else:
                subprocess.run(['codesign', '--force', '--sign', identity, *signing_options, str(path)],
                               check=True, capture_output=True)
    seal(staging)
    shutil.rmtree(target, ignore_errors=True)
    staging.rename(target)
    leftover = [name for name in dependencies(target / 'Contents/MacOS/neoME')
                if not name.startswith(SYSTEM_PREFIXES) and not name.startswith('@rpath/')]
    for library in (target / 'Contents/Frameworks').iterdir():
        leftover += [f'{library.name}: {name}' for name in dependencies(library)
                     if not name.startswith(SYSTEM_PREFIXES) and not name.startswith('@rpath/')]
    if leftover:
        raise RuntimeError('Libraries outside the bundle: ' + ', '.join(leftover))
    size = sum(f.stat().st_size for f in target.rglob('*') if f.is_file()) / (1024 * 1024)
    print(f'{target}: {size:.0f} MB, revision {commit}, libraries: '
          + ', '.join(sorted(p.name for p in (target / "Contents/Frameworks").iterdir())))
    return target


def build_dmg(build=True, app=None, target=DMG):
    import neo98
    app = Path(app) if app else build_app(build)
    target = Path(target)
    stage = target.with_name(target.name + '.stage')
    shutil.rmtree(stage, ignore_errors=True)
    stage.mkdir(parents=True)
    try:
        subprocess.run(['cp', *(['-c'] if __import__('sys').platform == 'darwin' else ['--reflink=auto']), '-R', str(app), str(stage / 'neoME.app')], check=True)
        # The window with background, arrow and icon places (tools/dmg_layout.py).
        subprocess.run([str(neo98.analysis_python()), str(ROOT / 'tools/dmg_layout.py'),
                        str(stage / 'neoME.app'), str(target)], check=True)
    finally:
        shutil.rmtree(stage, ignore_errors=True)
        shutil.rmtree(target.with_name(target.name + '.layout'), ignore_errors=True)
    print(f'{target}: {target.stat().st_size / (1024 * 1024):.0f} MB')
    return target


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=('app', 'dmg', 'icon'))
    parser.add_argument('--no-build', action='store_true', help='use the existing build/native-app/neo98-host')
    parser.add_argument('--output', type=Path, help='another place for the bundle than build/neoME.app')
    args = parser.parse_args(argv)
    if args.command == 'icon':
        print(build_icon(BUILD / 'neoME.icns'))
    elif args.command == 'app':
        build_app(not args.no_build, args.output or APP)
    else:
        build_dmg(not args.no_build)
    return 0


if __name__ == '__main__':
    sys.exit(main())
