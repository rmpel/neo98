# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The floppy that starts Setup of Windows Me, made of files of the user's CD.

The retail CD of Windows Me cannot boot, and one that can only carries the same
startup disk, so the floppy is always made here. What differs from Windows 98:

- IO.SYS of a floppy is WINBOOT.EBD; WINBOOT.SYS starts from a hard disk only.
- The boot sector is the FAT12 one inside SYS.COM. DOS of Windows Me does not
  start from the FreeDOS sector Neo98 uses for Windows 98.
- IO.SYS has its own XMS manager; HIMEM.SYS stays away.
- DOS of Windows Me has no COM1 device, "ECHO text>COM1" writes nothing.
  SAY.COM writes its arguments to the port itself.
- SYS.COM refuses a C: without Windows ("Use Windows SETUP to make drive C:
  bootable"). Setup does that, so nothing transfers the system before it.

No Microsoft files are downloaded. The caller must authenticate the ISO first.
"""
from pathlib import Path
import os
import subprocess
import tempfile

import win98_iso

# The file on the CD and its name on the floppy.
BOOT_FILES = {'WINBOOT.EBD': 'IO.SYS', 'COMMAND.COM': 'COMMAND.COM', 'OAKCDROM.SYS': 'OAKCDROM.SYS',
              'MSCDEX.EXE': 'MSCDEX.EXE', 'FDISK.EXE': 'FDISK.EXE'}
SECTOR = 512
# The BIOS parameter block, which describes the disk and stays mformat's.
BPB = slice(11, 62)


def say_program():
    """SAY.COM: its arguments and a line end to the first serial port.

        mov si,82h / mov cl,[80h] / xor ch,ch / dec cx / jcxz end
        next: lodsb / call put / loop next
        end: mov al,13 / call put / mov al,10 / call put / int 20h
        put: mov ah,al / mov dx,3FDh / wait: in al,dx / test al,20h / jz wait
             mov dx,3F8h / mov al,ah / out dx,al / ret
    """
    head = bytes.fromhex('be82008a0e800030ed49e306')
    loop = bytes.fromhex('ace80000e2fa')
    end = bytes.fromhex('b00de80000b00ae80000cd20')
    put = bytes.fromhex('88c4bafd03eca82074fbbaf80388e0eec3')
    code = bytearray(head + loop + end)
    for call in (len(head) + 1, len(head) + len(loop) + 2, len(head) + len(loop) + 7):
        code[call + 1:call + 3] = (len(code) - (call + 3)).to_bytes(2, 'little')
    return bytes(code) + put


def _run(*args):
    # Never print arguments or file contents: staged answers contain a private key.
    try:
        result = subprocess.run(tuple(map(str, args)), stdout=subprocess.PIPE,
                                stderr=subprocess.PIPE, stdin=subprocess.DEVNULL, timeout=60)
    except subprocess.TimeoutExpired:
        raise RuntimeError(f'Boot floppy command timed out: {args[0]}') from None
    if result.returncode:
        raise RuntimeError(f'Boot floppy command failed: {args[0]}')
    return result.stdout


def _private_write(path, data):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, 'wb') as output:
        output.write(data)
    os.chmod(path, 0o600)


def _copy(volume, data, destination, scratch):
    fd, name = tempfile.mkstemp(prefix='boot-', dir=scratch)
    try:
        with os.fdopen(fd, 'wb') as output:
            output.write(data)
        _run('mcopy', '-o', '-i', volume, name, destination)
    finally:
        Path(name).unlink(missing_ok=True)


def _dos(text):
    return text.strip().replace('\n', '\r\n').encode('ascii') + b'\r\n'


def extract_boot_files(iso):
    """The boot files out of the cabinets of the CD, by their names there."""
    files = win98_iso.setup_files(Path(iso))
    result = win98_iso._content_files(iso, files, [*BOOT_FILES, 'EBD.CAB'])
    # The SYS.COM of the startup disk, for the boot sector in it.
    ebd = result.pop('EBD.CAB')
    info = win98_iso._cabinet(ebd, len(ebd), 'EBD.CAB')
    matches = [(size, folder) for name, size, folder in info['files'] if name == 'SYS.COM']
    if len(matches) != 1 or matches[0][1] >= 0xfffd:
        raise RuntimeError('Missing or ambiguous startup disk file SYS.COM')
    with tempfile.TemporaryDirectory(prefix='neo98-boot-cab-') as directory:
        cabinet = Path(directory) / 'EBD.CAB'
        _private_write(cabinet, ebd)
        result['SYS.COM'] = win98_iso._extract(cabinet, 'SYS.COM', matches[0][0])
    return result


def boot_sector(system):
    """The FAT12 boot sector SYS.COM writes to a floppy."""
    at = -1
    while (at := system.find(b'\xeb<\x90MSWIN4.1', at + 1)) >= 0:
        sector = system[at:at + SECTOR]
        if len(sector) == SECTOR and sector[54:59] == b'FAT12' and sector[510:] == b'\x55\xaa':
            return sector
    raise RuntimeError('SYS.COM of the CD holds no FAT12 boot sector')


def make_bootable(floppy, sector):
    """Put the code of `sector` in front of the floppy, around its own BPB."""
    with Path(floppy).open('r+b') as image:
        first = bytearray(image.read(SECTOR))
        if len(first) != SECTOR:
            raise RuntimeError('Boot floppy image is too small')
        described = bytes(first[BPB])
        first[:] = sector
        first[BPB] = described
        first[0x24] = 0     # BIOS drive A:
        image.seek(0)
        image.write(first)


def prepare_floppy(iso, floppy, answer, scratch, *, program='SETUP.EXE'):
    """Make the floppy that writes the MBR of the prepared disk and starts Setup
    with `answer`. The caller has authenticated the ISO and made C:."""
    scratch, floppy = Path(scratch), Path(floppy)
    originals = extract_boot_files(iso)
    # Private from the start: the answer file has the product key.
    _private_write(floppy, bytes(1440 * 1024))
    _run('mformat', '-f', '1440', '-i', floppy, '::')
    make_bootable(floppy, boot_sector(originals['SYS.COM']))
    # IO.SYS first: its boot sector loads it from the first entry of the root.
    for name, destination in BOOT_FILES.items():
        _copy(floppy, originals[name], '::' + destination, scratch)
    _copy(floppy, say_program(), '::SAY.COM', scratch)
    _copy(floppy, _dos('[Options]\nBootGUI=0\nLogo=0\nBootDelay=0'), '::MSDOS.SYS', scratch)
    _copy(floppy, _dos(r'''
DEVICE=A:\OAKCDROM.SYS /D:OEMCD001
FILES=40
BUFFERS=20
LASTDRIVE=Z
SHELL=A:\COMMAND.COM A:\ /E:2048 /P
'''), '::CONFIG.SYS', scratch)
    _copy(floppy, _dos(r'''
@ECHO OFF
PATH=A:\;D:\<FOLDER>
A:\SAY.COM NEO98_DOS_BOOT
A:\MSCDEX.EXE /D:OEMCD001 /L:D
IF NOT EXIST D:\<FOLDER>\<SETUP> GOTO CDFAIL
A:\SAY.COM NEO98_CD_OK
A:\FDISK.EXE /MBR
IF ERRORLEVEL 1 GOTO MBRFAIL
D:\<FOLDER>\SMARTDRV.EXE 8192
A:\SAY.COM NEO98_SETUP_START
D:\<FOLDER>\<SETUP> A:\MSBATCH.INF /IS /IE /IM /NM
A:\SAY.COM NEO98_SETUP_RETURNED
GOTO END
:CDFAIL
A:\SAY.COM NEO98_CD_FAIL
GOTO END
:MBRFAIL
A:\SAY.COM NEO98_MBR_FAIL
:END
'''.replace('<SETUP>', program).replace('<FOLDER>', win98_iso.SETUP_FOLDER)), '::AUTOEXEC.BAT', scratch)
    _copy(floppy, answer, '::MSBATCH.INF', scratch)
