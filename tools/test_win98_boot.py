#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The boot floppy of Setup, without copyrighted payloads."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import win98_boot as boot

SECTOR = (b'\xeb<\x90MSWIN4.1' + b'\x11' * 43 + b'FAT12   ' + b'\x90' * 448 + b'\x55\xaa')


def run_say(program, arguments):
    """Interpret the few instructions of SAY.COM; the bytes it sends."""
    memory = bytearray(0x10000)
    memory[0x80] = len(arguments)
    memory[0x81:0x81 + len(arguments)] = arguments
    memory[0x100:0x100 + len(program)] = program
    ip, sp, si, cx, ax, dx, zero, sent, stack = 0x100, 0, 0, 0, 0, 0, False, bytearray(), []

    def signed(value):
        return value - 256 if value > 127 else value
    for _ in range(10000):
        op = memory[ip]
        if op == 0xbe: si, ip = memory[ip + 1] | memory[ip + 2] << 8, ip + 3
        elif op == 0xba: dx, ip = memory[ip + 1] | memory[ip + 2] << 8, ip + 3
        elif memory[ip:ip + 4] == b'\x8a\x0e\x80\x00': cx, ip = cx & 0xff00 | memory[0x80], ip + 4
        elif memory[ip:ip + 2] == b'\x30\xed': cx, ip = cx & 0xff, ip + 2
        elif op == 0x49: cx, ip = (cx - 1) & 0xffff, ip + 1
        elif op == 0xe3: ip = ip + 2 + (signed(memory[ip + 1]) if cx == 0 else 0)
        elif op == 0xe2:
            cx = (cx - 1) & 0xffff
            ip = ip + 2 + (signed(memory[ip + 1]) if cx else 0)
        elif op == 0xac: ax, si, ip = ax & 0xff00 | memory[si], si + 1, ip + 1
        elif op == 0xb0: ax, ip = ax & 0xff00 | memory[ip + 1], ip + 2
        elif op == 0xe8:
            stack.append(ip + 3)
            ip = (ip + 3 + (memory[ip + 1] | memory[ip + 2] << 8)) & 0xffff
        elif op == 0xc3: ip = stack.pop()
        elif memory[ip:ip + 2] == b'\x88\xc4': ax, ip = (ax & 0xff) * 0x101, ip + 2
        elif memory[ip:ip + 2] == b'\x88\xe0': ax, ip = ax >> 8 | ax & 0xff00, ip + 2
        elif op == 0xec: ax, ip = ax & 0xff00 | (0x20 if dx == 0x3fd else 0), ip + 1
        elif op == 0xa8: zero, ip = not ax & memory[ip + 1], ip + 2
        elif op == 0x74: ip = ip + 2 + (signed(memory[ip + 1]) if zero else 0)
        elif op == 0xee:
            assert dx == 0x3f8
            sent.append(ax & 0xff)
            ip += 1
        elif memory[ip:ip + 2] == b'\xcd\x20': return bytes(sent)
        else: raise AssertionError(f'instruction {op:02x} at {ip:04x}')
    raise AssertionError('SAY.COM does not end')


class BootTests(unittest.TestCase):
    def test_say_writes_its_arguments_to_the_serial_port(self):
        self.assertEqual(run_say(boot.say_program(), b' NEO98_CD_OK'), b'NEO98_CD_OK\r\n')
        self.assertEqual(run_say(boot.say_program(), b' X'), b'X\r\n')

    def test_boot_sector_is_the_fat12_one(self):
        fat32 = SECTOR.replace(b'FAT12   ', b'FAT32   ')
        self.assertEqual(boot.boot_sector(b'MZ' + fat32 + SECTOR + b'tail'), SECTOR)
        for wrong in (b'', fat32, SECTOR[:-2] + b'\0\0', SECTOR[:300]):
            with self.assertRaisesRegex(RuntimeError, 'no FAT12 boot sector'):
                boot.boot_sector(wrong)

    def test_the_disk_description_stays_that_of_the_floppy(self):
        with tempfile.TemporaryDirectory() as directory:
            floppy = Path(directory, 'a.img')
            before = bytes(range(256)) * 4
            floppy.write_bytes(before)
            boot.make_bootable(floppy, SECTOR)
            after = floppy.read_bytes()
        self.assertEqual(after[:11], SECTOR[:11])
        self.assertEqual(after[11:0x24], before[11:0x24])
        self.assertEqual(after[0x24], 0)
        self.assertEqual(after[0x25:62], before[0x25:62])
        self.assertEqual(after[62:512], SECTOR[62:])
        self.assertEqual(after[512:], before[512:])

    def test_command_timeout_is_sanitized_runtime_error(self):
        failure = subprocess.TimeoutExpired(['mcopy', 'PRIVATE ARGUMENT'], 60,
                                            output=b'PRIVATE OUTPUT', stderr=b'PRIVATE ERROR')
        with patch.object(boot.subprocess, 'run', side_effect=failure):
            with self.assertRaises(RuntimeError) as caught:
                boot._run('mcopy', 'PRIVATE ARGUMENT')
        self.assertEqual(str(caught.exception), 'Boot floppy command timed out: mcopy')
        self.assertTrue(caught.exception.__suppress_context__)

    @unittest.skipUnless(shutil.which('mformat'), 'mtools needed')
    def test_the_floppy(self):
        originals = {name: name.encode() for name in boot.BOOT_FILES}
        originals['SYS.COM'] = b'MZ' + SECTOR
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            floppy = root / 'floppy.img'
            with patch.object(boot, 'extract_boot_files', return_value=originals):
                boot.prepare_floppy(root / 'source.iso', floppy, b'PRIVATE ANSWER TEST', root)

            def read(name):
                return boot._run('mtype', '-i', floppy, '::' + name)
            self.assertEqual(read('IO.SYS'), b'WINBOOT.EBD')
            self.assertEqual(read('MSBATCH.INF'), b'PRIVATE ANSWER TEST')
            batch = read('AUTOEXEC.BAT')
            self.assertIn(b'D:\\WIN9X\\SETUP.EXE A:\\MSBATCH.INF /IS /IE /IM /NM\r\n', batch)
            for name in (b'NEO98_DOS_BOOT', b'NEO98_CD_OK', b'NEO98_SETUP_START', b'NEO98_CD_FAIL', b'NEO98_MBR_FAIL'):
                self.assertIn(b'A:\\SAY.COM ' + name + b'\r\n', batch)
            # DOS of Windows Me has no COM1, and SYS.COM refuses an empty C:.
            self.assertNotIn(b'COM1', batch)
            self.assertNotIn(b'SYS.COM', batch)
            self.assertNotIn(b'HIMEM', read('CONFIG.SYS'))
            self.assertEqual(floppy.read_bytes()[:11], SECTOR[:11])
            self.assertEqual(floppy.stat().st_mode & 0o777, 0o600)
            self.assertFalse(list(root.glob('boot-*')))


if __name__ == '__main__':
    unittest.main()
