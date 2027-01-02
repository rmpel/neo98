#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pictures of the GPU in an X11 window, pixel by pixel (tools/test_vulkan_present.cpp)."""
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() not in ('x86_64', 'aarch64'):
        print('SKIP: the Vulkan host requires Linux x64 or ARM64')
        return 77
    if not shutil.which('xvfb-run'):
        print('SKIP: xvfb is missing')
        return 77
    import neo98
    from native_app import vulkan_objects
    out = ROOT / 'build/vulkan-test'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'present'
    subprocess.run(['clang++', '-std=c++17', '-O2', str(ROOT / 'tools/test_vulkan_present.cpp'), *map(str, vulkan_objects()),
                    '-lvulkan', '-lX11', '-ldl', '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    command = ['xvfb-run', '-a', '-s', '-screen 0 800x600x24', str(binary)]
    code = subprocess.run(command).returncode
    # The driver of a real GPU cannot show anything in Xvfb; Mesa's renderer
    # on the processor can.
    software = sorted(Path('/usr/share/vulkan/icd.d').glob('lvp_icd*.json'))
    if code == 77 and software:
        code = subprocess.run(command, env=dict(os.environ, VK_DRIVER_FILES=str(software[0]))).returncode
    if code == 77:
        print('SKIP: no Vulkan driver shows pictures in Xvfb')
    return code


if __name__ == '__main__':
    sys.exit(main())
