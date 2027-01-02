#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The volume over SMB (tools/host_smb.cpp) against a Samba server of its own.

The server runs as the user of the test on a free port of 127.0.0.1 with all
its files in a temporary folder. NEO98_TEST_SMBD names an smbd that is not
installed; pdbedit is expected beside it or in ../bin.
"""
import getpass
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98
from native_app import smb_objects

PASSWORD = 'neotest'


def tools():
    smbd = os.environ.get('NEO98_TEST_SMBD') or shutil.which('smbd', path=os.environ.get('PATH', '') + ':/usr/sbin:/usr/local/sbin:/opt/homebrew/sbin')
    if not smbd or not Path(smbd).exists():
        return None
    for place in (Path(smbd).parent, Path(smbd).parent.parent / 'bin'):
        if (place / 'pdbedit').exists():
            return smbd, str(place / 'pdbedit')
    return None


def configuration(home, port, user):
    return f"""[global]
  workgroup = NEOTEST
  netbios name = NEOTEST
  server role = standalone server
  private dir = {home}/private
  lock directory = {home}/lock
  state directory = {home}/state
  cache directory = {home}/cache
  pid directory = {home}/pid
  ncalrpc dir = {home}/ncalrpc
  log file = {home}/log
  smb ports = {port}
  bind interfaces only = yes
  interfaces = lo
  map to guest = Bad User
  guest account = {user}
  passdb backend = tdbsam:{home}/private/passdb.tdb
  load printers = no
  disable spoolss = yes
  multicast dns register = no
  server min protocol = SMB2
[files]
  path = {home}/share
  read only = no
  valid users = {user}
[open]
  path = {home}/open
  guest ok = yes
  read only = no
[hidden$]
  path = {home}/share
"""


def answers(port, seconds=60):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        try:
            socket.create_connection(('127.0.0.1', port), 1).close()
            return True
        except OSError:
            time.sleep(0.1)
    return False


def children(pid):
    listed = subprocess.run(['ps', '-axo', 'pid=,ppid=,command='], capture_output=True, text=True).stdout
    table = [line.split(None, 2) for line in listed.splitlines()]
    found, known = [], {pid}
    for _ in range(4):
        for row in table:
            if len(row) == 3 and int(row[1]) in known and int(row[0]) not in known:
                known.add(int(row[0]))
                found.append((int(row[0]), row[2]))
    return found


def main():
    found = tools()
    if not found:
        print('SKIP: no Samba server (smbd) on this computer')
        return 0
    smbd, pdbedit = found
    out = ROOT / 'build/host-smb'
    out.mkdir(parents=True, exist_ok=True)
    binary = out / 'test-host-smb'
    flags = ['-std=c++17', '-O1', '-g', '-pthread']
    objects = smb_objects(flags, out / 'cache')
    subprocess.run(['clang++', *flags, '-fsanitize=address,undefined', '-DNEO98_RUNTIME_CONTENT', '-DNEO98_NO_REGISTRY_IMAGE',
                    '-I' + str(ROOT / 'third_party/libsmb2/include'), str(ROOT / 'tools/test_host_smb.cpp'),
                    *[str(ROOT / name) for name in ('tools/host_smb.cpp', 'src/files.cpp', 'src/volume.cpp', 'src/system_tree.cpp')],
                    *map(str, objects), '-o', str(binary)], check=True, env=neo98.tool_environment(), cwd=ROOT)
    user = getpass.getuser()
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    # Short: the server puts sockets into it.
    home = Path(tempfile.mkdtemp(prefix='nsmb', dir='/tmp'))
    server = None
    try:
        for name in ('private', 'lock', 'state', 'cache', 'pid', 'ncalrpc', 'share', 'open'):
            (home / name).mkdir()
        settings = home / 'smb.conf'
        settings.write_text(configuration(home, port, user))
        subprocess.run([pdbedit, '-s', str(settings), '-a', '-u', user, '-t'], input=f'{PASSWORD}\n{PASSWORD}\n', text=True,
                       check=True, stdout=subprocess.DEVNULL)
        with open(out / 'smbd.log', 'wb') as log:
            server = subprocess.Popen([smbd, '-F', '--no-process-group', '-s', str(settings)], stdin=subprocess.DEVNULL, stdout=log,
                                      stderr=log, start_new_session=True)
        if not answers(port):
            print(f'FAIL: the server does not answer, see {out / "smbd.log"}')
            return 1
        before = {pid for pid, _ in children(server.pid)}
        test = subprocess.Popen([str(binary), f'127.0.0.1:{port}', user, PASSWORD, str(home / 'share')], stdin=subprocess.PIPE,
                                stdout=subprocess.PIPE, text=True)
        lines = []
        for line in test.stdout:
            lines.append(line)
            if line.startswith('END THE CONNECTION'):
                # The process the server has for the one connection.
                for pid, command in children(server.pid):
                    if pid not in before and 'smbd' in command:
                        os.kill(pid, signal.SIGTERM)
                test.stdin.write('\n')
                test.stdin.flush()
            elif line.startswith('END THE SERVER'):
                os.killpg(server.pid, signal.SIGTERM)
                server.wait(10)
                server = None
                test.stdin.write('\n')
                test.stdin.flush()
            elif not line.startswith('ok'):
                print(line, end='')
        code = test.wait(60)
        (out / 'native.log').write_text(''.join(lines))
        return code
    finally:
        if server:
            os.killpg(server.pid, signal.SIGTERM)
            try:
                server.wait(10)
            except subprocess.TimeoutExpired:
                os.killpg(server.pid, signal.SIGKILL)
        shutil.rmtree(home, ignore_errors=True)


if __name__ == '__main__':
    sys.exit(main())
