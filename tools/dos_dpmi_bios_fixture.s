# SPDX-License-Identifier: GPL-2.0-or-later
# A DPMI client that reads the BIOS data through selector 0040h
# (tools/test_dos_dpmi_bios_native.py), as DOS/4GW does for INT 21h AH=2Ch.
# The exit code: 42 when the timer ticks at 0040h:006Ch went on ten times and
# ES was still 0040h after the interrupts; 1-3 when the switch to protected
# mode failed; 0x50 when the ticks stood still, 0x51 when ES was lost.
.intel_syntax noprefix
.code16
.org 0x100
start:
    cld
    mov bx, 0x1000              # a .COM owns all memory: keep 64 KB
    mov ah, 0x4a
    int 0x21
    mov ax, 0x1687
    int 0x2f
    test ax, ax
    mov al, 1
    jnz fail
    mov [entry], di
    mov [entry + 2], es
    test si, si
    jz no_data
    mov bx, si
    mov ah, 0x48
    int 0x21
    jnc have_data
    mov al, 2
    jmp fail
have_data:
    mov es, ax
no_data:
    xor ax, ax                  # a 16-bit client
    .byte 0xff, 0x1e            # call far [entry]
    .short entry
    mov al, 3
    jc fail
    push 0x40
    pop es
    mov dx, 10
next:
    mov bx, es:[0x6c]
    mov ecx, 400000000          # bounds the wait when the ticks stand still
wait_tick:
    mov ax, es
    cmp ax, 0x40
    mov al, 0x51
    jne fail
    cmp bx, es:[0x6c]
    jne ticked
    dec ecx
    jnz wait_tick
    mov al, 0x50
    jmp fail
ticked:
    dec dx
    jnz next
    mov al, 42
fail:
    mov ah, 0x4c
    int 0x21
entry:
    .long 0
