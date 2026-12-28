#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The first boot of an installation, from the floppy made of the files of the CD."""
from pathlib import Path
import contextlib
import io
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import struct
import time
import unittest
from unittest.mock import patch

import setup_winme as setup


class BootSequence(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.work = Path(temporary.name)
        self.disk = self.work / 'disk.raw'
        self.disk.touch()
        self.floppy = self.work / 'boot.img'
        self.floppy.touch()

    def sequence(self, events):
        calls = []

        def command(iso, disk, floppy, serial, monitor):
            index = len(calls)
            calls.append(floppy)
            body = '\n'.join(events[index]) + '\n'
            return [sys.executable, '-c', 'import pathlib,sys; pathlib.Path(sys.argv[1]).write_text(sys.argv[2])',
                    str(serial), body]

        with patch.object(setup, 'qemu_args', command), patch.object(setup.SetupPreview, 'frame'):
            setup.run_setup(None, self.disk, self.floppy, self.work, 10)
        return calls

    def test_only_the_first_boot_has_the_floppy(self):
        calls = self.sequence([
            ['NEO98_DOS_BOOT', 'NEO98_CD_OK', 'NEO98_SETUP_START'],
            [],
            ['NEO98_SETUP_COMPLETE'],
        ])
        self.assertEqual(calls, [self.floppy, None, None])

    def test_a_reboot_before_setup_is_an_error(self):
        with self.assertRaisesRegex(RuntimeError, 'before Setup completed'):
            self.sequence([['NEO98_DOS_BOOT', 'NEO98_CD_OK']])

    def test_guest_failure_stops_instead_of_rebooting(self):
        for name in ('NEO98_CD_FAIL', 'NEO98_MBR_FAIL'):
            with self.subTest(name=name), self.assertRaisesRegex(RuntimeError, name):
                self.sequence([['NEO98_DOS_BOOT', name]])

    def hang(self, body, limit):
        def command(iso, disk, floppy, serial, monitor):
            return [sys.executable, '-c', body, str(serial), str(disk)]
        start = 'import pathlib,sys,time; pathlib.Path(sys.argv[1]).write_text("NEO98_DOS_BOOT\\nNEO98_SETUP_START\\n");'
        body = start + body
        with patch.object(setup, 'qemu_args', command), patch.object(setup.SetupPreview, 'frame'), \
                patch.object(setup, 'QUIET_LIMIT', limit):
            setup.run_setup(None, self.disk, self.floppy, self.work, 8)

    def test_a_guest_that_writes_nothing_any_more_hangs(self):
        started = time.monotonic()
        with self.assertRaisesRegex(RuntimeError, 'Windows Setup hangs'):
            self.hang('time.sleep(30)', 2)
        self.assertLess(time.monotonic() - started, 7)

    def test_a_guest_that_writes_is_left_alone(self):
        self.hang('[(time.sleep(.2), open(sys.argv[2], "ab").write(b"x")) for _ in range(20)];'
                  'open(sys.argv[1], "a").write("NEO98_SETUP_COMPLETE\\n")', 2)


class Disk(unittest.TestCase):
    @unittest.skipUnless(shutil.which('mformat'), 'mtools needed')
    def test_boot_sector_knows_where_the_partition_starts(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stdout(io.StringIO()):
            path = Path(directory) / 'disk.raw'
            setup.prepare_disk(path)
            with path.open('rb') as disk:
                for sector in (0, 6):
                    disk.seek(setup.PARTITION_OFFSET + sector * setup.SECTOR)
                    boot = disk.read(setup.SECTOR)
                    self.assertEqual(boot[510:], b'\x55\xaa')
                    self.assertEqual(struct.unpack_from('<I', boot, 28)[0], setup.PARTITION_START)


class SystemRestore(unittest.TestCase):
    def test_new_installation_has_it_switched_off(self):
        from win98_folder import JOURNAL_SIGNATURE, journal_record, journal_walk
        before = JOURNAL_SIGNATURE + journal_record(4, 'HKEY_LOCAL_MACHINE\\Kept', 'value')
        with tempfile.TemporaryDirectory() as directory:
            journal = Path(directory) / 'C.registry'
            journal.write_bytes(before)
            setup.system_restore_off(journal)
            once = journal.read_bytes()
            setup.system_restore_off(journal)
            self.assertEqual(journal.read_bytes(), once)
        self.assertTrue(once.startswith(before))
        self.assertEqual([(kind, name) for kind, _, name in journal_walk(once[len(JOURNAL_SIGNATURE):])],
                         [(4, 'value'), (4, 'RegPCH_02_RSTRUI'), (4, '*StateMgr'), (3, 'SystemRestore')])
        self.assertTrue(once.endswith(b'SystemRestore' + struct.pack('<II', 1, 2) + b'N\0'))


class BootSelection(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.iso = self.root / 'source.iso'
        self.iso.write_bytes(b'fixture')
        self.record = {'sha256': 'a' * 64, 'profile': 'english-me'}

    def test_every_cd_gets_the_floppy_made_of_its_own_files(self):
        key = 'QQQQQ-' 'WWWWW-' 'EEEEE-' 'RRRRR-' 'TTTTT'
        with patch.object(setup.win98_c, 'ready', return_value=False), \
                patch.object(setup, 'check_iso', return_value=self.record), \
                patch.object(setup, 'require_commands'), \
                patch.object(setup, 'prepare_disk'), patch.object(setup, 'stage_finish'), \
                patch.object(setup.win98_boot, 'prepare_floppy') as floppy, \
                patch.object(setup, 'run_setup') as run, patch.object(setup, 'validate_disk'), \
                patch.object(setup, 'import_folder'), contextlib.redirect_stdout(io.StringIO()) as output:
            result = setup.setup(self.iso, folder=self.root / 'C', work_root=self.root / 'work',
                                 product_key=key, user=True)
        self.assertEqual(result, 0)
        floppy.assert_called_once()
        self.assertEqual(floppy.call_args.args[0], self.iso.resolve())
        self.assertIn(b'[BatchSetup]', floppy.call_args.args[2])
        self.assertEqual(floppy.call_args.kwargs['program'], 'SETUP.EXE')
        run.assert_called_once()
        self.assertNotIn(key, output.getvalue())

    def test_main_removes_unfinished_disk_after_a_timeout(self):
        win98_boot = setup.win98_boot
        target = self.root / 'C'
        work = self.root / 'install'
        partial = work / ('a' * 16)

        def stalled(*args, **kwargs):
            partial.mkdir(parents=True)
            (partial / 'disk.raw').write_bytes(b'PRIVATE ANSWER FIXTURE')
            win98_boot._run('mcopy', 'private staging file')

        previous = signal.getsignal(signal.SIGTERM)
        try:
            with patch.dict(os.environ), patch.object(setup, 'setup', side_effect=stalled), \
                    patch.object(win98_boot.subprocess, 'run', side_effect=subprocess.TimeoutExpired('mcopy', 60,
                                                                                               output=b'PRIVATE ANSWER FIXTURE')), \
                    contextlib.redirect_stdout(io.StringIO()) as output:
                result = setup.main(['--user', '--iso', str(self.iso), '--target', str(target), '--work', str(work)])
        finally:
            signal.signal(signal.SIGTERM, previous)
        self.assertEqual(result, 1)
        self.assertFalse(partial.exists())
        self.assertNotIn('PRIVATE ANSWER FIXTURE', output.getvalue())


if __name__ == '__main__':
    unittest.main()
