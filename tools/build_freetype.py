#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Builds the parts of third_party/freetype that src/truetype_freetype.cpp uses.

    python3 tools/build_freetype.py

The answer is build/freetype/libfreetype.a, made again when a file or an option
changes. tools/sdk_dependencies.py imports the unchanged files of the release;
src/freetype picks the TrueType driver and the black and white rasterizer.
"""
import hashlib
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'third_party/freetype'
OPTIONS = ROOT / 'src/freetype'
OUT = ROOT / 'build/freetype'
FILES = ('base/ftsystem.c', 'base/ftinit.c', 'base/ftdebug.c', 'base/ftbase.c', 'base/ftbitmap.c',
         'sfnt/sfnt.c', 'truetype/truetype.c', 'raster/raster.c')
FLAGS = ['-O2', '-fPIC', '-DFT2_BUILD_LIBRARY', '-DFT_CONFIG_OPTIONS_H="neo98-options.h"',
         '-DFT_CONFIG_MODULES_H="neo98-modules.h"', '-I' + str(OPTIONS), '-I' + str(SOURCE / 'include')]


def build(environment=None):
    sys.path.insert(0, str(ROOT / 'tools'))
    from sdk_dependencies import ensure
    ensure('freetype')
    library, stamp = OUT / 'libfreetype.a', OUT / 'stamp'
    environment = dict(environment or os.environ)
    flags = list(FLAGS)
    if sys.platform == 'darwin':
        flags.append('-mmacosx-version-min=' + environment.get('MACOSX_DEPLOYMENT_TARGET', '13.0'))
    key = hashlib.sha256(repr((flags, FILES)).encode())
    for path in sorted([*SOURCE.rglob('*.[ch]'), *OPTIONS.glob('*.h')]):
        key.update(str(path.relative_to(ROOT)).encode() + path.read_bytes())
    key = key.hexdigest()
    if library.exists() and stamp.exists() and stamp.read_text() == key:
        return library
    OUT.mkdir(parents=True, exist_ok=True)
    objects = []
    for name in FILES:
        objects.append(OUT / (Path(name).stem + '.o'))
        subprocess.run(['clang', *flags, '-c', str(SOURCE / 'src' / name), '-o', str(objects[-1])],
                       check=True, env=environment)
    library.unlink(missing_ok=True)
    subprocess.run(['ar', 'rcs', str(library), *map(str, objects)], check=True, env=environment)
    stamp.write_text(key)
    return library


if __name__ == '__main__':
    print(build())
