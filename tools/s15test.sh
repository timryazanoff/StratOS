#!/bin/sh
set -e
mkdir -p build

S15CFLAGS="-m32 -std=c99 -ffreestanding -fno-builtin -fno-pic -fno-pie \
-fno-stack-protector -fno-asynchronous-unwind-tables -nostdlib -nodefaultlibs \
-mno-sse -mno-sse2 -mno-mmx -mno-80387 -mpreferred-stack-boundary=2 -Os -Wall"

nasm boot/test/harness.asm    -f bin -o build/s15_harness.bin
nasm boot/test/testkernel.asm -f bin -o build/testkernel.bin

nasm boot/cdrom/stage15.asm -f elf32 -o build/s15_asm.o
gcc $S15CFLAGS -c boot/cdrom/s15_main.c -o build/s15_main.o
ld -m elf_i386 -T boot/cdrom/stage15.ld -nostdlib \
   -o build/stage15.elf build/s15_asm.o build/s15_main.o
objcopy -O binary build/stage15.elf build/stage15.bin

dd if=/dev/zero of=build/s15test.img bs=512 count=2048 status=none
dd if=build/s15_harness.bin of=build/s15test.img bs=512 seek=0 conv=notrunc status=none
dd if=build/stage15.bin     of=build/s15test.img bs=512 seek=1 conv=notrunc status=none

rm -rf build/iso_root
mkdir -p build/iso_root
cp build/testkernel.bin build/iso_root/KERNEL.BIN
genisoimage -o build/test.iso -quiet -V STRATTEST build/iso_root/

echo "stage15.bin:    $(wc -c < build/stage15.bin) bytes"
echo "KERNEL.BIN:     $(wc -c < build/iso_root/KERNEL.BIN) bytes"
qemu-system-i386 -m 64 \
  -drive if=none,id=hd0,file=build/s15test.img,format=raw \
  -device ide-hd,drive=hd0,bus=ide.0,unit=0 \
  -drive if=none,id=cd0,file=build/test.iso,format=raw,media=cdrom \
  -device ide-cd,drive=cd0,bus=ide.1,unit=0 \
  -boot c