; SPDX-License-Identifier: GPL-2.0-or-later
; A 16-bit program that loads itself, made as a whole file (nasm -f bin) for
; tools/test_win16_self_load_host.py. Segment one is its loader, as Windows'
; own documentation of self-loading programs describes it: BootApp makes the
; other segments, LoadAppSeg reads segment two, turns its bytes back (every
; byte of the file is xor'ed with 5Ah, so that only this loader can load it)
; and puts the imports in, which it asks KERNEL's EntryAddrProc for. BootApp
; leaves segment two to KERNEL, which has to ask LoadAppSeg for it.
;
; The program then writes what it found to C:\SELFLOAD.TXT.
        bits 16
        org 0
%define PACK 0x5a
%define ALIGNMENT 4                     ; sectors of 16 bytes

        db 'MZ'
        times 0x3c - ($ - $$) db 0
        dd ne
ne:     db 'NE', 5, 0
        dw entries - ne, entries_end - entries
        dd 0
        dw 0x0b02                       ; several instances, loads itself, windows
        dw 3                            ; the automatic data segment
        dw HEAP, STACK
        dw start - code, 2              ; CS:IP
        dw 0, 3                         ; SS:SP
        dw 3, 2                         ; segments, modules
        dw 0                            ; no names outside the header
        dw segments - ne, resources - ne, names - ne, modules - ne, imported - ne
        dd 0
        dw 0, ALIGNMENT, 0
        db 2, 0                         ; Windows
        dw 0, 0, 0, 0x030a
HEAP equ 0x400
STACK equ 0x1000
segments:
        dw (loader - $$) >> ALIGNMENT, loader_end - loader, 0x0150, loader_end - loader
        dw (code - $$) >> ALIGNMENT, code_end - code, 0x1010, code_end - code
        dw (data - $$) >> ALIGNMENT, data_end - data, 0x0051, data_end - data
resources:
names:  db 8, 'SELFLOAD'
        dw 0
        db 0
modules:
        dw name_kernel - imported, name_user - imported
imported:
        db 0
name_kernel: db 6, 'KERNEL'
name_user: db 4, 'USER'
entries:
        db 1, 2, 1                      ; one entry, exported, in segment two
        dw exported - code
        db 0
entries_end:

        align 16, db 0
loader:
        db 'A0'
        dw 0
        dw boot_app - loader
r1:     dw 0xffff                       ; the selector of this segment
        dw load_app_seg - loader
r2:     dw r1 - loader
        dd 0
my_alloc: dd 0
entry_addr: dd 0
        dd 0
        times 4 dw 0
set_owner: dd 0

; BootApp(hModule, hFile)
boot_app:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        mov ds, [bp + 8]                ; the module database
        cmp word [0], 'NE'
        jne .no
        mov si, [0x22]
        ; Segment two: a handle without memory; LoadAppSeg gives it some.
        push word [si + 10 + 4]
        push word 0
        push word 0
        call far [cs:my_alloc - loader]
        or dx, dx
        jz .no
        mov [si + 10 + 8], dx
        or byte [si + 10 + 4], 2
        push dx
        push ds
        call far [cs:set_owner - loader]
        ; Segment three with the heap and the stack behind it.
        mov ax, [si + 20 + 6]
        add ax, [0x12]
        mov [0x18], ax                  ; SP
        add ax, [0x10]
        push word 2
        push word 0
        push ax
..@c1:     call 0:0xffff                   ; GlobalAlloc
        or ax, ax
        jz .no
        mov [si + 20 + 8], ax
        or byte [si + 20 + 4], 2
        push ax
        push ds
        call far [cs:set_owner - loader]
        push ds
        push word [bp + 6]
        push word 3
        push cs
        call load_app_seg
        jmp short .done
.no:    xor ax, ax
.done:  pop di
        pop si
        pop ds
        pop bp
        retf 4

; LoadAppSeg(hModule, hFile, number)
load_app_seg:
        push bp
        mov bp, sp
        push ds
        push si
        push di
        mov ds, [bp + 10]
        mov ax, [bp + 6]
        dec ax
        mov bx, 10
        mul bx
        mov si, [0x22]
        add si, ax
        test byte [si + 4], 1
        jnz .memory
        mov dx, [si + 8]
        push dx
        push word 0
        push word [si + 6]
        push word 0
..@c2:     call 0:0xffff                   ; GlobalReAlloc keeps the handle
        cmp ax, [si + 8]
        jne .no
.memory:
        push word [si + 8]
..@c3:     call 0:0xffff                   ; GlobalHandle: the handle in AX
        cmp ax, [si + 8]
        jne .no
        mov di, dx
        test byte [si + 4], 1
        jnz .read
        push dx
..@c4:     call 0:0xffff                   ; AllocCStoDSAlias
        or ax, ax
        jz .no
        mov di, ax
.read:  mov bx, [bp + 8]
        mov dx, [si]
        mov cx, dx
        shl dx, ALIGNMENT
        shr cx, 16 - ALIGNMENT
        mov ax, 0x4200
        int 0x21
        jc .no
        mov cx, [si + 2]
        push ds
        mov ds, di
        xor dx, dx
        mov ah, 0x3f
        int 0x21
        pop ds
        jc .no
        cmp ax, cx
        jne .no
        mov es, di
        xor bx, bx
.turn:  xor byte [es:bx], PACK
        inc bx
        loop .turn
        test byte [si + 4], 1
        jnz .loaded
        ; The imports of the program: module, ordinal and place, up to a zero.
        mov bx, imports - code
.import:
        mov di, [es:bx]
        or di, di
        jz .patched
        push bx
        push es
        dec di
        add di, di
        add di, [0x28]
        push word [di]                  ; the module's handle
        push word [es:bx + 2]
        call far [cs:entry_addr - loader]
        pop es
        pop bx
        jcxz .no
        mov di, [es:bx + 4]
        mov [es:di], ax
        mov [es:di + 2], dx
        add bx, 6
        jmp .import
.patched:
        mov ax, [si + 8]
        mov [es:own_handle - code], ax
        push ax
        push es
        push ax
..@c5:     call 0:0xffff                   ; PatchCodeHandle
        pop es
        pop dx
        cmp ax, dx
        jne .no
        push es
        push word 0
        pop es
..@c6:     call 0:0xffff                   ; FreeSelector
.loaded:
        or byte [si + 4], 4
        mov ax, [si + 8]
        jmp short .out
.no:    xor ax, ax
.out:   pop di
        pop si
        pop ds
        pop bp
        retf 6
loader_end:
        dw (relocated - $ - 2) / 8
%macro IMPORT 2
        db 3, 1
        dw %1 + 1 - loader, 1, %2
%endmacro
        db 2, 0                         ; a selector of segment one
        dw r2 - loader, 1, 0
        IMPORT ..@c1, 15
        IMPORT ..@c2, 16
        IMPORT ..@c3, 21
        IMPORT ..@c4, 170
        IMPORT ..@c5, 110
        IMPORT ..@c6, 176
relocated:

        align 16, db 0
; The program. Its bytes are packed by the test after the assembly.
code:
start:
..@a1:     call 0:0                        ; InitTask
        mov [registers - data], cx
        mov [registers + 2 - data], di
        push di
..@a2:     call 0:0                        ; InitApp
        push ds
        push word name_out - data
        push word 0
..@a3:     call 0:0                        ; _lcreat
        mov [file - data], ax
        ; The instance is the data segment, and the module names the file.
        mov ax, ds
        cmp ax, [registers + 2 - data]
        mov si, line_instance - data
        call yes
        ; The segment runs behind the handle the loader made.
        mov ax, cs
        dec ax
        cmp ax, [cs:own_handle - code]
        mov si, line_code - data
        call yes
        ; __AHINCR through EntryAddrProc: the value, and FFFFh above it.
        cmp word [cs:ahincr - code], 8
        jne .increment
        cmp word [cs:ahincr + 2 - code], 0xffff
.increment:
        mov si, line_increment - data
        call yes
        ; The local heap grows past the 400h bytes of the header.
        push word 0
        push word 0x6000
..@a5:     call 0:0                        ; LocalAlloc
        or ax, ax
        jz .grown
        cmp ax, ax
        jmp short .heap
.grown: cmp ax, 1
.heap:  mov si, line_heap - data
        call yes
        ; GlobalHandle of a moveable block: the handle low, the selector high.
        push word 2
        push word 0
        push word 0x100
..@a6:     call 0:0                        ; GlobalAlloc
        mov di, ax
        or ax, 1
        push ax
..@a7:     call 0:0                        ; GlobalHandle
        dec dx
        cmp ax, di
        jne .handle
        cmp dx, di
.handle:
        mov si, line_handle - data
        call yes
        push word [file - data]
..@a8:     call 0:0                        ; _lclose
        mov ax, 0x4c00
        int 0x21
exported:
        retf

; Writes the line at SI, with its digit 1 when the flags say equal.
yes:    mov al, '1'
        je .put
        dec al
.put:   mov bl, [si]
        xor bh, bh
        mov [si + bx - 2], al
        push word [file - data]
        push ds
        inc si
        push si
        push bx
..@a4:     call 0:0                        ; _lwrite
        ret
own_handle: dw 0
ahincr: dd 0
%macro WANT 3
        dw %1, %2, %3 - code
%endmacro
imports:
        WANT 1, 91, ..@a1 + 1
        WANT 2, 5, ..@a2 + 1
        WANT 1, 83, ..@a3 + 1
        WANT 1, 86, ..@a4 + 1
        WANT 1, 5, ..@a5 + 1
        WANT 1, 15, ..@a6 + 1
        WANT 1, 21, ..@a7 + 1
        WANT 1, 81, ..@a8 + 1
        WANT 1, 114, ahincr
        dw 0
code_end:

        align 16, db 0
data:
        times 16 db 0                   ; the instance data of KERNEL
registers: dw 0, 0
file:   dw 0
name_out: db 'C:\SELFLOAD.TXT', 0
%macro LINE 2
%1:     db %%end - %%text
%%text: db %2, '=', '?', 13, 10
%%end:
%endmacro
        LINE line_instance, 'instance'
        LINE line_code, 'code'
        LINE line_increment, 'increment'
        LINE line_heap, 'heap'
        LINE line_handle, 'handle'
data_end:
        align 16, db 0
