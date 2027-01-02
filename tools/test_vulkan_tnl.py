#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The GPU transforms and lights vertices as the processor does (linux_tnl.vert, Fixed::Convert)."""
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]


def main():
    if sys.platform != 'linux' or platform.machine() not in ('x86_64', 'aarch64'):
        print('SKIP: Vulkan host requires Linux x64 or ARM64')
        return 77
    import neo98
    from native_app import vulkan_objects
    out = ROOT / 'build/vulkan-tnl-test'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test'
    subprocess.run(['clang++', '-std=c++17', '-O2', str(ROOT / 'tools/test_vulkan_tnl.cpp'),
                    *map(str, vulkan_objects()), '-lvulkan', '-ldl', '-o', str(binary)],
                   env=neo98.tool_environment(), cwd=ROOT, check=True)
    pictures = [out / 'processor.raw', out / 'gpu.raw']
    for choice, picture in enumerate(pictures):
        result = subprocess.run([str(binary), str(picture)], env=dict(os.environ, NEO98_GPU_TNL=str(choice)),
                                stdout=subprocess.PIPE, text=True)
        print(result.stdout, end='', flush=True)
        if result.returncode == 77:
            print('SKIP: no Vulkan device')
        if result.returncode:
            return result.returncode
    compare = '--compare-software' if 'llvmpipe' in result.stdout else '--compare'
    return subprocess.run([str(binary), compare, *map(str, pictures)]).returncode


if __name__ == '__main__':
    sys.exit(main())
