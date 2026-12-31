#!/bin/bash
# Builds NEONT4.DLL into the folder named in the command line.
set -e
here=$(cd "$(dirname "$0")" && pwd); out=$1; mkdir -p "$out"; X=i686-w64-mingw32
python3 "$here/generate.py" "$here/table.txt" "$out/simple.inc"
$X-gcc -Os -std=gnu11 -Wall -Wno-attributes -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -I"$out" -c "$here/neont4.c" -o "$out/neont4.o"
{ echo EXPORTS; $X-nm "$out/neont4.o" | sed -nE 's/.* T _(N_([A-Za-z0-9_]+[A-Za-z0-9])(@[0-9]+)?)$/  \2=\1/p' | sort; } > "$out/neont4.def"
$X-gcc -nostdlib -shared -Wl,-e,_Entry@12 -Wl,--image-base,0x74000000 -Wl,--subsystem,windows:4.0 -Wl,--enable-stdcall-fixup -o "$out/NEONT4.DLL" "$out/neont4.o" "$out/neont4.def" -luser32 -lgdi32 -ladvapi32 -lwinmm -lkernel32 -lntdll
$X-gcc -Os -Wall -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -nostdlib -Wl,-e,_Start@0 -Wl,--subsystem,windows:4.0 -o "$out/LINKS.EXE" "$here/links.c" -lshell32 -lole32 -luser32 -lgdi32 -lkernel32
