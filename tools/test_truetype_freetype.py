#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The TrueType driver of Windows NT 4.0 (src/truetype_freetype.cpp) against
the tables of the font files: tools/test_truetype_machine.py on FreeType.

    build/analysis-venv/bin/python tools/test_truetype_freetype.py FOLDER

FOLDER has the TrueType fonts, for example the WINNT/Fonts of a drive C:.
"""
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import win98_c  # noqa: E402

if len(sys.argv) != 2:
    sys.exit(__doc__)
with tempfile.TemporaryDirectory() as folder:
    fonts = Path(folder) / 'WINDOWS/FONTS'
    fonts.mkdir(parents=True)
    for font in Path(sys.argv[1]).iterdir():
        if font.suffix.lower() == '.ttf':
            (fonts / font.name.upper()).symlink_to(font.resolve())
    win98_c.use_pristine = lambda: None
    win98_c.FOLDER = Path(folder)
    win98_c.kernel_version = lambda: (4, 10)
    os.environ['NEO98_PROBE_NT'] = '1'
    import test_truetype_machine
    test_truetype_machine.main()
