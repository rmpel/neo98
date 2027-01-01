#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The frame rate in the title of the host's window. No installation needed."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import neo98


def main():
    binary = neo98.output_directory('host-fps-title') / 'test'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    'tools/test_host_fps_title.cpp', '-o', binary], cwd=ROOT, env=neo98.tool_environment(), check=True)
    subprocess.run([binary], check=True)


if __name__ == '__main__':
    main()
