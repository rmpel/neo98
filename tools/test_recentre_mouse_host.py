#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A program that puts the pointer back after every frame gets the whole way of
the hand, and never a step back.

The program (tools/host_mouse_poll_fixture.c) turns its view as the shooters of
1998 do. The hand is a mouse of the X server with 1000 movements a second, one
point each, so that some are always on their way while the host puts the
pointer back: 1000 to the right, or 300 down.
"""
import ctypes
import os
from pathlib import Path
import re
import subprocess
import sys
import time
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'tools'),str(ROOT)]
import neo98
import test_support
import win98_c
from native_app import build_host

if sys.platform!='linux':
    test_support.skip('the X server is the one of the Linux host')
win98_c.use_pristine()

def fixture(out):
    env=neo98.tool_environment()
    imports={'KERNEL32':{
        'GetModuleHandleA':4,'ExitProcess':4,'Sleep':4,'CreateFileA':28,'WriteFile':20,'CloseHandle':4},'USER32':{
        'RegisterClassA':4,'CreateWindowExA':48,'DefWindowProcA':16,'PeekMessageA':20,'ShowCursor':4,
        'DispatchMessageA':4,'SetCursorPos':8,'GetCursorPos':4}}
    libs=[]
    for dll,names in imports.items():
        definition=out/(dll+'.def');lib=out/(dll+'.lib')
        definition.write_text('LIBRARY '+dll+'.DLL\nEXPORTS\n'+''.join(f'{n}@{s}\n' for n,s in names.items()))
        subprocess.run(['llvm-dlltool','-m','i386','-k','-d',str(definition),'-l',str(lib)],env=env,check=True)
        libs.append(str(lib))
    obj=out/'fixture.obj';exe=out/'POLL.EXE'
    subprocess.run(['clang','--target=i686-pc-windows-msvc','-O1','-ffreestanding','-fno-builtin','-fno-stack-protector',
                    '-c',str(ROOT/'tools/host_mouse_poll_fixture.c'),'-o',str(obj)],env=env,check=True)
    subprocess.run(['lld-link','/entry:mainCRTStartup','/subsystem:windows','/nodefaultlib','/machine:x86',
                    '/out:'+str(exe),str(obj),*libs],env=env,check=True)
    return exe,env

class Hand:
    """The mouse and the keys of the X server."""
    def __init__(self):
        P,I,U=ctypes.c_void_p,ctypes.c_int,ctypes.c_ulong
        self.x=ctypes.CDLL('libX11.so.6');self.xt=ctypes.CDLL('libXtst.so.6')
        self.x.XOpenDisplay.restype=P
        self.xt.XTestFakeRelativeMotionEvent.argtypes=[P,I,I,U]
        self.xt.XTestFakeKeyEvent.argtypes=[P,ctypes.c_uint,I,U]
        self.x.XKeysymToKeycode.argtypes=[P,U];self.x.XKeysymToKeycode.restype=ctypes.c_ubyte
        self.x.XFlush.argtypes=[P]
        self.display=self.x.XOpenDisplay(None)
        if not self.display: test_support.skip('no X server')
    def key(self,letter):
        code=self.x.XKeysymToKeycode(self.display,ord(letter))
        for down in (1,0):
            self.xt.XTestFakeKeyEvent(self.display,code,down,0);self.x.XFlush(self.display);time.sleep(0.05)
    def move(self,dx,dy,times):
        """`times` movements, a thousand of them a second."""
        began=time.monotonic()
        for n in range(times):
            self.xt.XTestFakeRelativeMotionEvent(self.display,dx,dy,0)
            self.x.XFlush(self.display)
            rest=began+(n+1)/1000-time.monotonic()
            if rest>0: time.sleep(rest)

def main():
    out=ROOT/'build/recentre-mouse';out.mkdir(parents=True,exist_ok=True)
    hand=Hand()
    exe,env=fixture(out)
    host=ROOT/'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    if '--host' in sys.argv: host=Path(sys.argv[sys.argv.index('--host')+1])
    drive=out/'drive-c'
    if not drive.exists(): subprocess.run(['cp','--reflink=auto','-R',str(win98_c.FOLDER.resolve()),str(drive)],check=True)
    said=drive/'LOOK.TXT';said.unlink(missing_ok=True)
    for name in ('NEO98_HOST_MENU','NEO98_HOST_INPUT'): env.pop(name,None)
    env.update(SDL_VIDEODRIVER='x11',SDL_AUDIODRIVER='dummy',NEO98_HOST_DEADLINE='60',NEO98_SETTINGS_DIR=str(out/'settings'))
    log=out/'host.log'
    with log.open('w') as f:
        run=subprocess.Popen([str(host),'-',str(ROOT/'build/generated/notepad-fixedsys.fnt'),'--system-tree','--exe',str(exe),
                              '--drive-c',str(drive),'--no-registry-file','--quiet'],env=env,stdout=f,stderr=subprocess.STDOUT)
    def wait(word):
        """The numbers behind the word, as soon as the program says it."""
        until=time.monotonic()+20
        while time.monotonic()<until:
            fields=said.read_text().split() if said.exists() else []
            if len(fields)==5 and fields[0]==word: return [int(n) for n in fields[1:]]
            assert run.poll() is None,log.read_text()[-3000:]
            time.sleep(0.02)
        raise AssertionError(f'the program never said {word}: '+log.read_text()[-3000:])
    failed=[]
    try:
        wait('start');time.sleep(1)
        for dx,dy,times in ((1,0,1000),(-1,0,1000),(0,1,300)):
            hand.key('z');wait('ready')
            hand.move(dx,dy,times);time.sleep(0.3)
            hand.key('p');x,y,forth,back=wait('result')
            right,wrong=(forth,back) if dx+dy>0 else (back,forth)
            print(f'the hand {dx*times},{dy*times}: the program {x},{y}, {right} frames that way, {wrong} the other way')
            if (x,y)!=(dx*times,dy*times) or wrong: failed.append((dx,dy))
        hand.key('q')
        run.wait(15)
    finally:
        if run.poll() is None: run.terminate();run.wait(15)
    assert not failed,'movements are missing or went back'
    print('RECENTRE MOUSE PASS')

if __name__=='__main__': main()
