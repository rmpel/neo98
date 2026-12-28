#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The setup uses the file chooser of the desktop portal only where there is one.

    python3 tools/test_linux_setup_portal.py
"""
import shutil
import subprocess
import sys

from native_app import ROOT, linux_gtk_flags


def main():
    if not sys.platform.startswith('linux') or not shutil.which('dbus-run-session'):
        print('SKIP: needs Linux and dbus-run-session')
        return 77
    out = ROOT / 'build/linux-setup-portal'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test-linux-setup-portal'
    gtk_flags, gtk_libs = linux_gtk_flags()
    sdl_flags, sdl_libs = (subprocess.check_output(['sdl2-config', kind], text=True).split() for kind in ('--cflags', '--libs'))
    subprocess.run(['clang++', '-std=c++17', '-O1', *gtk_flags, *sdl_flags, str(ROOT / 'tools/test_linux_setup_portal.cpp'),
                    '-o', str(binary), *gtk_libs, *sdl_libs, '-pthread'], check=True)
    # A bus that starts no services: on a desktop the real portal would answer.
    config = out / 'session.conf'
    config.write_text('<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><policy context="default">'
                      '<allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>\n')
    return subprocess.run(['dbus-run-session', f'--config-file={config}', '--', str(binary)], timeout=60).returncode


if __name__ == '__main__':
    sys.exit(main())
