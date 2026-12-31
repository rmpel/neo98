#!/bin/bash
# Builds NEONT35.DLL into the folder named in the command line.
set -e
here=$(cd "$(dirname "$0")" && pwd); out=$1; mkdir -p "$out"; X=i686-w64-mingw32
python3 "$here/generate.py" "$here/table.txt" "$out/simple.inc"
$X-gcc -Os -std=gnu11 -Wall -Wno-attributes -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -I"$out" -c "$here/neont35.c" -o "$out/neont35.o"
{ echo EXPORTS; $X-nm "$out/neont35.o" | sed -nE 's/.* T _(N_([A-Za-z0-9_]+[A-Za-z0-9])(@[0-9]+)?)$/  \2=\1/p' | sort; } > "$out/neont35.def"
$X-gcc -nostdlib -shared -Wl,-e,_Entry@12 -Wl,--image-base,0x74000000 -Wl,--subsystem,windows:3.51 -Wl,--enable-stdcall-fixup -o "$out/NEONT35.DLL" "$out/neont35.o" "$out/neont35.def" -luser32 -lgdi32 -ladvapi32 -lwinmm -lkernel32 -lntdll
$X-gcc -Os -Wall -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -nostdlib -Wl,-e,_Start@0 -Wl,--subsystem,windows:3.51 -o "$out/GROUPS.EXE" "$here/groups.c" -luser32 -lkernel32
