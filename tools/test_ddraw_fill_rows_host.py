#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check DirectDraw fill bounds with an installed guest and a built host."""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import native_app
from ui_clipboard_test_support import ROOT, host, machine


def main():
    compiler = shutil.which("i686-w64-mingw32-gcc")
    if not compiler:
        print("SKIP: needs i686-w64-mingw32-gcc")
        raise SystemExit(77)
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="ddraw-fill-") as temp:
        base = Path(temp)
        media = base / "media"
        media.mkdir()
        subprocess.run([compiler, ROOT / "tools/ddraw_fill_rows_fixture.c",
                        "-O1", "-ffreestanding", "-fno-builtin", "-nostdlib", "-Wl,-e,_mainCRTStartup",
                        "-mwindows", "-lddraw", "-luser32", "-lkernel32", "-o", media / "FILLROWS.EXE"],
                       check=True)
        for cpu in native_app.test_engines():
            os.environ["NEO98_CPU"] = cpu
            with machine(base / cpu) as drive:
                log = host(base / cpu, drive, r"E:\FILLROWS.EXE", seconds=12,
                           extra=("--drive-readonly", "E=" + str(media), "--offline", "--no-microphone"))
                assert "NEO98 HOST exited code=0 " in log, log[-1500:]
            print(cpu, "PASS: DirectDraw 16/32 bpp, four fills each, bounds and row padding")


if __name__ == "__main__":
    main()
