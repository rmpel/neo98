#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2027 Andreas Horvath
"""A copy of the Win98 folder with DirectX 8.1, for the tests of its Direct3D 8.

The D3D8.DLL of DirectX 8.1 speaks to the display driver in its own way: it
never tells its version, as the one of DirectX 9 does (tools/dx9_tree.py). The
copy gets the files of Microsoft's English redistributable for Windows 98 and
Me (DX81eng.exe) in WINDOWS\\SYSTEM, without its setup. The package is not part
of this repository: NEO98_DX81_REDIST names it, and without it the tests skip
with a note.

    build/analysis-venv/bin/python tools/dx8_tree.py # build or reuse the copy
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import win98_c    # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = Path(os.environ.get("NEO98_DX81_REDIST") or ROOT / "build/external/set-NEO98_DX81_REDIST")
PACKAGE_SHA256 = "d1762981f497a623b2f3e725c0916b96e716bd4a8845c5a4cc7f764b1a5cc5f7"
OUT = ROOT / "build/dx8-tree"
TREE = OUT / "win98-c"
MARKER = ".neo98-dx8.json"
# What a Direct3D 8 program loads. The sound and film files of the package stay
# out: they want the registrations of the setup.
FILES = ("ddraw.dll", "ddrawex.dll", "ddhelp.exe", "ddraw16.dll", "d3d8.dll", "d3dim.dll", "d3dim700.dll", "d3dramp.dll",
         "d3drm.dll", "d3dxof.dll", "d3dpmesh.dll")


def skip_reason():
    """Why the DirectX 8.1 copy cannot exist, or None."""
    if not win98_c.ready():
        return win98_c.NOT_READY.format(folder=win98_c.FOLDER)
    if not PACKAGE.is_file():
        return f"DirectX 8.1 redistributable missing ({PACKAGE}); set NEO98_DX81_REDIST"
    if not shutil.which("cabextract"):
        return "cabextract missing"
    return None


def tree():
    """The DirectX 8.1 copy of the Win98 folder, built on first use, or None with a note."""
    reason = skip_reason()
    if reason:
        print(f"DirectX 8 tree skipped: {reason}", flush=True)
        return None
    marker = TREE / MARKER
    expected = {"package_sha256": PACKAGE_SHA256, "folder_created": win98_c.record()["created"]}
    if marker.is_file() and json.loads(marker.read_text()).get("key") == expected:
        return TREE
    if hashlib.sha256(PACKAGE.read_bytes()).hexdigest() != PACKAGE_SHA256:
        raise SystemExit(f"{PACKAGE} is not the pinned English DirectX 8.1 redistributable for Windows 98 and Me")
    if TREE.is_symlink():
        raise SystemExit(f"{TREE} is a link")
    if TREE.exists():
        shutil.rmtree(TREE)
    OUT.mkdir(parents=True, exist_ok=True)
    clone = ["-c"] if sys.platform == "darwin" else ["--reflink=auto"]
    subprocess.run(["cp", *clone, "-R", str(win98_c.FOLDER.resolve()), str(TREE)], check=True)
    if TREE.is_symlink() or not TREE.is_dir():
        raise SystemExit(f"{TREE} is no copy of the Win98 folder; refusing to write DirectX files into it")
    system = win98_c.path("WINDOWS/SYSTEM", TREE)
    installed = []
    with tempfile.TemporaryDirectory(dir=OUT) as scratch:
        subprocess.run(["cabextract", "-q", "-L", "-d", scratch, str(PACKAGE)], check=True, stderr=subprocess.DEVNULL)
        for name in FILES:
            source = Path(scratch) / name
            target = win98_c.path(f"WINDOWS/SYSTEM/{name}", TREE) or system / name.upper()
            if target.exists():
                target.chmod(0o644)
                target.unlink()
            shutil.copyfile(source, target)
            installed.append(target.name)
    marker.write_text(json.dumps({"key": expected, "package": str(PACKAGE), "files": installed}, indent=2) + "\n")
    print(f"DirectX 8 tree {TREE}: {len(installed)} files in WINDOWS\\SYSTEM", flush=True)
    return TREE


def require_tree():
    """The copy, or a skip with the reason."""
    result = tree()
    if result is None:
        from test_support import skip
        skip(skip_reason())
    return result


if __name__ == "__main__":
    sys.exit(0 if tree() else 1)
