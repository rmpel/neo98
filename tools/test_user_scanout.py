#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check deferred GPU scanout and GDI access with ASan and UBSan."""
import subprocess
from native_app import ROOT
import runner_windows

def main():
    out = ROOT / 'build/native-linux/user-scanout'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test-user-scanout'
    # Use the installed drive's runtime tables, like the host. The public
    # source tree does not contain the private generated USER/GDI headers.
    env, _ = runner_windows.build(out, [ROOT / 'tools/test_user_scanout.cpp'], binary)
    subprocess.run([str(binary)], env=env, check=True)

if __name__ == '__main__':
    main()
