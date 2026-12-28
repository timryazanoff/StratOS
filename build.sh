#!/bin/sh
set -e

if [ "$1" = "clean" ]; then
    rm -rf build
    rm -f riga-floppy.img riga-disk.img
    echo "Clean complete."
    exit 0
fi

if [ ! -d boot ] || [ ! -d kernel ]; then
    echo "Error: run ./build.sh from the riga project root."
    exit 1
fi

NASM=nasm
CC=gcc
LD=ld
OBJCOPY=objcopy
BUILD=build
IMG=riga-floppy.img
HDD=riga-disk.img

CFLAGS="-m32 -std=c99 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -nostdlib -nodefaultlibs -Ikernel/include"

# ============================================================
# HDD GEOMETRY - DATA DRIVE ONLY
# ============================================================
HDD_PART_BASE=2048
HDD_RESERVED=4096
HDD_KERNEL_MAX_SEC=8192
HDD_KERNEL_MAX_BYTES=$((HDD_KERNEL_MAX_SEC * 512))
HDD_SIZE_MB=68
HDD_TOTAL_SEC=$((HDD_SIZE_MB * 2048))

# Subtract 8192 sectors (4MB) from the FAT32 partition to reserve it for Raw Swap
HDD_PART_SEC=$((HDD_TOTAL_SEC - HDD_PART_BASE - 8192))
HDD_PART_OFFSET=$((HDD_PART_BASE * 512))

mkdir -p "$BUILD/boot" "$BUILD/boot/cdrom" "$BUILD/kernel"

echo "[1/6] Assembling boot loaders..."
"$NASM" boot/cdrom/stage1.asm  -f bin -o "$BUILD/boot/cdrom/stage1.bin"
"$NASM" boot/cdrom/stage2.asm  -f bin -o "$BUILD/boot/cdrom/stage2.bin"

# Compile Stage 1.5 (C-Based Bootloader)
"$NASM" boot/cdrom/stage15.asm -f elf32 -o "$BUILD/boot/cdrom/stage15_asm.o"
$CC $CFLAGS -c boot/cdrom/s15_main.c -o "$BUILD/boot/cdrom/s15_main.o"
"$LD" -m elf_i386 -T boot/cdrom/stage15.ld -nostdlib \
    -o "$BUILD/boot/cdrom/stage15.elf" \
    "$BUILD/boot/cdrom/stage15_asm.o" "$BUILD/boot/cdrom/s15_main.o"
"$OBJCOPY" -O binary "$BUILD/boot/cdrom/stage15.elf" "$BUILD/boot/cdrom/stage15.bin"

"$NASM" boot/mbr.asm -f bin -o "$BUILD/boot/mbr.bin"
"$NASM" boot/vbr.asm -f bin -o "$BUILD/boot/vbr.bin"

# Generate C array for Stage 2 so Setup Wizard can inject it to HDD
xxd -i "$BUILD/boot/cdrom/stage2.bin" > kernel/apps/stage2_data.h

echo "[2/6] Assembling kernel assembly objects..."
"$NASM" kernel/arch/x86/entry.asm -f elf32 -o "$BUILD/kernel/entry.o"
"$NASM" kernel/arch/x86/gdt_flush.asm -f elf32 -o "$BUILD/kernel/gdt_flush.o"
"$NASM" kernel/arch/x86/context_switch.asm -f elf32 -o "$BUILD/kernel/context_switch.o"
"$NASM" kernel/arch/x86/tss_load.asm -f elf32 -o "$BUILD/kernel/tss_load.o"
"$NASM" kernel/arch/x86/isr_stubs.asm -f elf32 -o "$BUILD/kernel/isr_stubs.o"
"$NASM" kernel/arch/x86/irq_stubs.asm -f elf32 -o "$BUILD/kernel/irq_stubs.o"
"$NASM" kernel/arch/x86/syscall_entry.asm -f elf32 -o "$BUILD/kernel/syscall_entry.o"
"$NASM" kernel/arch/x86/usermode.asm -f elf32 -o "$BUILD/kernel/usermode.o"
"$NASM" kernel/arch/x86/kbd_entry.asm -f elf32 -o "$BUILD/kernel/kbd_entry.o"
"$NASM" kernel/arch/x86/mouse_entry.asm -f elf32 -o "$BUILD/kernel/mouse_entry.o"

echo "[3/6] Compiling kernel C sources..."
$CC $CFLAGS -c kernel/graphics/vga.c -o "$BUILD/kernel/vga.o"
$CC $CFLAGS -c kernel/graphics/framebuffer.c -o "$BUILD/kernel/framebuffer.o"
$CC $CFLAGS -c kernel/graphics/palette.c -o "$BUILD/kernel/palette.o"
$CC $CFLAGS -c kernel/graphics/font.c -o "$BUILD/kernel/font.o"
$CC $CFLAGS -c kernel/graphics/gfx_text.c -o "$BUILD/kernel/gfx_text.o"
$CC $CFLAGS -c kernel/graphics/font5x7.c -o "$BUILD/kernel/font5x7.o"
$CC $CFLAGS -c kernel/lib/ssfn.c -o "$BUILD/kernel/ssfn.o"
$CC $CFLAGS -c kernel/graphics/wm.c -o "$BUILD/kernel/wm.o"
$CC $CFLAGS -c kernel/graphics/canvas.c -o "$BUILD/kernel/canvas.o"
$CC $CFLAGS -c kernel/graphics/wallpaper.c -o "$BUILD/kernel/wallpaper.o"
$CC $CFLAGS -c kernel/graphics/icon.c -o "$BUILD/kernel/icon.o"
$CC $CFLAGS -c kernel/graphics/screensaver.c -o "$BUILD/kernel/screensaver.o"
$CC $CFLAGS -c kernel/graphics/theme.c -o "$BUILD/kernel/theme.o"
$CC $CFLAGS -c kernel/apps/taskmanager.c -o "$BUILD/kernel/taskmanager.o"
$CC $CFLAGS -c kernel/graphics/ttf.c -o "$BUILD/kernel/ttf.o"
$CC $CFLAGS -c kernel/core/panic.c -o "$BUILD/kernel/panic.o"
$CC $CFLAGS -c kernel/core/task.c -o "$BUILD/kernel/task.o"
$CC $CFLAGS -c kernel/core/kitty.c -o "$BUILD/kernel/kitty.o"
$CC $CFLAGS -c kernel/lib/string.c -o "$BUILD/kernel/string.o"
$CC $CFLAGS -c kernel/fs/fat32.c -o "$BUILD/kernel/fat32.o"
$CC $CFLAGS -c kernel/fs/iso9660.c -o "$BUILD/kernel/iso9660.o"
$CC $CFLAGS -c kernel/fs/vfs.c -o "$BUILD/kernel/vfs.o"
$CC $CFLAGS -c kernel/fs/pen.c -o "$BUILD/kernel/pen.o"
$CC $CFLAGS -c kernel/mm/pmm.c -o "$BUILD/kernel/pmm.o"
$CC $CFLAGS -c kernel/mm/vmm.c -o "$BUILD/kernel/vmm.o"
$CC $CFLAGS -c kernel/mm/paging.c -o "$BUILD/kernel/paging.o"
$CC $CFLAGS -c kernel/mm/swap.c -o "$BUILD/kernel/swap.o"
$CC $CFLAGS -c kernel/mm/heap.c -o "$BUILD/kernel/heap.o"
$CC $CFLAGS -c kernel/mm/memory.c -o "$BUILD/kernel/memory.o"
$CC $CFLAGS -c kernel/core/isr.c -o "$BUILD/kernel/isr.o"
$CC $CFLAGS -c kernel/core/irq.c -o "$BUILD/kernel/irq.o"
$CC $CFLAGS -c kernel/core/sched.c -o "$BUILD/kernel/sched.o"
$CC $CFLAGS -c kernel/core/timer.c -o "$BUILD/kernel/timer.o"
$CC $CFLAGS -c kernel/core/syscall.c -o "$BUILD/kernel/syscall.o"
$CC $CFLAGS -c kernel/core/shell.c -o "$BUILD/kernel/shell.o"
$CC $CFLAGS -c kernel/core/term.c -o "$BUILD/kernel/term.o"
$CC $CFLAGS -c kernel/core/dr_no.c -o "$BUILD/kernel/dr_no.o"
$CC $CFLAGS -c kernel/core/exec.c -o "$BUILD/kernel/exec.o"
$CC $CFLAGS -c kernel/core/event_bus.c -o "$BUILD/kernel/event_bus.o"
$CC $CFLAGS -c kernel/core/run_mru.c -o "$BUILD/kernel/run_mru.o"
$CC $CFLAGS -c kernel/apps/setup.c -o "$BUILD/kernel/setup.o"
$CC $CFLAGS -c kernel/apps/notepad.c -o "$BUILD/kernel/notepad.o"
$CC $CFLAGS -c kernel/apps/writepad.c -o "$BUILD/kernel/writepad.o"
$CC $CFLAGS -c kernel/apps/wyrm.c -o "$BUILD/kernel/wyrm.o"
$CC $CFLAGS -c kernel/apps/sysmon.c -o "$BUILD/kernel/sysmon.o"
$CC $CFLAGS -c kernel/apps/paint.c -o "$BUILD/kernel/paint.o"
$CC $CFLAGS -c kernel/apps/viewer.c -o "$BUILD/kernel/viewer.o"
$CC $CFLAGS -c kernel/apps/fontview.c -o "$BUILD/kernel/fontview.o"
$CC $CFLAGS -c kernel/apps/cpl_colour.c -o "$BUILD/kernel/cpl_colour.o"
$CC $CFLAGS -c kernel/apps/cpl_sounds.c -o "$BUILD/kernel/cpl_sounds.o"
$CC $CFLAGS -c kernel/apps/cpl_display.c -o "$BUILD/kernel/cpl_display.o"
$CC $CFLAGS -c kernel/apps/about.c -o "$BUILD/kernel/about.o"
$CC $CFLAGS -c kernel/apps/volmixer.c -o "$BUILD/kernel/volmixer.o"
$CC $CFLAGS -c kernel/apps/strat3d.c -o "$BUILD/kernel/strat3d.o"
$CC $CFLAGS -c kernel/apps/mediaplayer.c -o "$BUILD/kernel/mediaplayer.o"
$CC $CFLAGS -c kernel/apps/iconstudio.c -o "$BUILD/kernel/iconstudio.o"
$CC $CFLAGS -c kernel/apps/welcome.c -o "$BUILD/kernel/welcome.o"
$CC $CFLAGS -c kernel/apps/minesweeper.c -o "$BUILD/kernel/minesweeper.o"
$CC $CFLAGS -c kernel/apps/hax.c -o "$BUILD/kernel/hax.o"
$CC $CFLAGS -c kernel/apps/encyclopedia.c -o "$BUILD/kernel/encyclopedia.o"
$CC $CFLAGS -c kernel/apps/bezdemo.c -o "$BUILD/kernel/bezdemo.o"
$CC $CFLAGS -c kernel/apps/calendar.c -o "$BUILD/kernel/calendar.o"
$CC $CFLAGS -c kernel/apps/sysprops.c -o "$BUILD/kernel/sysprops.o"
$CC $CFLAGS -c kernel/apps/control.c -o "$BUILD/kernel/control.o"
$CC $CFLAGS -c kernel/apps/clock.c -o "$BUILD/kernel/clock.o"
$CC $CFLAGS -c kernel/apps/find.c -o "$BUILD/kernel/find.o"
$CC $CFLAGS -c kernel/arch/x86/gdt.c -o "$BUILD/kernel/gdt.o"
$CC $CFLAGS -c kernel/arch/x86/idt.c -o "$BUILD/kernel/idt.o"
$CC $CFLAGS -c kernel/arch/x86/tss.c -o "$BUILD/kernel/tss.o"
$CC $CFLAGS -c kernel/arch/x86/pic.c -o "$BUILD/kernel/pic.o"
$CC $CFLAGS -c kernel/arch/x86/pit.c -o "$BUILD/kernel/pit.o"
$CC $CFLAGS -c kernel/drivers/ata.c -o "$BUILD/kernel/ata.o"
$CC $CFLAGS -c kernel/drivers/atapi.c -o "$BUILD/kernel/atapi.o"
$CC $CFLAGS -c kernel/drivers/pci.c -o "$BUILD/kernel/pci.o"
$CC $CFLAGS -c kernel/drivers/keyboard.c -o "$BUILD/kernel/keyboard.o"
$CC $CFLAGS -c kernel/drivers/mouse.c -o "$BUILD/kernel/mouse.o"
$CC $CFLAGS -c kernel/drivers/serial.c -o "$BUILD/kernel/serial.o"
$CC $CFLAGS -c kernel/drivers/sb16.c -o "$BUILD/kernel/sb16.o"
$CC $CFLAGS -c kernel/drivers/ac97.c -o "$BUILD/kernel/ac97.o"
$CC $CFLAGS -c kernel/drivers/opl3.c -o "$BUILD/kernel/opl3.o"
$CC $CFLAGS -c kernel/drivers/opl3_seq.c -o "$BUILD/kernel/opl3_seq.o"
$CC $CFLAGS -c kernel/hal/audio.c -o "$BUILD/kernel/audio.o"
$CC $CFLAGS -c kernel/hal/storage.c -o "$BUILD/kernel/storage.o"
$CC $CFLAGS -c kernel/hal/input.c -o "$BUILD/kernel/input.o"
$CC $CFLAGS -c kernel/lib/libstrat.c -o "$BUILD/kernel/libstrat.o"
$CC $CFLAGS -c kernel/lib/png.c -o "$BUILD/kernel/png.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_gui.c -o "$BUILD/kernel/tapioca_gui.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_icon.c -o "$BUILD/kernel/tapioca_icon.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_time.c -o "$BUILD/kernel/tapioca_time.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_audio.c -o "$BUILD/kernel/tapioca_audio.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_fs.c -o "$BUILD/kernel/tapioca_fs.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_config.c -o "$BUILD/kernel/tapioca_config.o"
$CC $CFLAGS -c kernel/api/tapioca/tapioca_clipboard.c -o "$BUILD/kernel/tapioca_clipboard.o"
$CC $CFLAGS -c kernel/core/main.c -o "$BUILD/kernel/main.o"

echo "[4/6] Linking kernel..."
"$LD" -m elf_i386 -T kernel/linker.ld -o "$BUILD/kernel/kernel.elf" \
    "$BUILD/kernel/entry.o" \
    "$BUILD/kernel/string.o" \
    "$BUILD/kernel/libstrat.o" \
    "$BUILD/kernel/png.o" \
    "$BUILD/kernel/main.o" \
    "$BUILD/kernel/tapioca_gui.o" \
    "$BUILD/kernel/tapioca_audio.o" \
    "$BUILD/kernel/tapioca_time.o" \
    "$BUILD/kernel/tapioca_fs.o" \
    "$BUILD/kernel/tapioca_icon.o" \
    "$BUILD/kernel/tapioca_config.o" \
    "$BUILD/kernel/tapioca_clipboard.o" \
    "$BUILD/kernel/kitty.o" \
    "$BUILD/kernel/syscall_entry.o" \
    "$BUILD/kernel/usermode.o" \
    "$BUILD/kernel/syscall.o" \
    "$BUILD/kernel/vga.o" \
    "$BUILD/kernel/framebuffer.o" \
    "$BUILD/kernel/palette.o" \
    "$BUILD/kernel/font.o" \
    "$BUILD/kernel/gfx_text.o" \
    "$BUILD/kernel/font5x7.o" \
    "$BUILD/kernel/ssfn.o" \
    "$BUILD/kernel/wm.o" \
    "$BUILD/kernel/canvas.o" \
    "$BUILD/kernel/wallpaper.o" \
    "$BUILD/kernel/icon.o" \
    "$BUILD/kernel/screensaver.o" \
    "$BUILD/kernel/theme.o" \
    "$BUILD/kernel/taskmanager.o" \
    "$BUILD/kernel/ttf.o" \
    "$BUILD/kernel/panic.o" \
    "$BUILD/kernel/task.o" \
    "$BUILD/kernel/context_switch.o" \
    "$BUILD/kernel/tss.o" \
    "$BUILD/kernel/tss_load.o" \
    "$BUILD/kernel/kbd_entry.o" \
    "$BUILD/kernel/mouse_entry.o" \
    "$BUILD/kernel/fat32.o" \
    "$BUILD/kernel/iso9660.o" \
    "$BUILD/kernel/atapi.o" \
    "$BUILD/kernel/vfs.o" \
    "$BUILD/kernel/pen.o" \
    "$BUILD/kernel/pmm.o" \
    "$BUILD/kernel/paging.o" \
    "$BUILD/kernel/swap.o" \
    "$BUILD/kernel/vmm.o" \
    "$BUILD/kernel/heap.o" \
    "$BUILD/kernel/memory.o" \
    "$BUILD/kernel/isr.o" \
    "$BUILD/kernel/irq.o" \
    "$BUILD/kernel/sched.o" \
    "$BUILD/kernel/timer.o" \
    "$BUILD/kernel/shell.o" \
    "$BUILD/kernel/term.o" \
    "$BUILD/kernel/dr_no.o" \
    "$BUILD/kernel/exec.o" \
    "$BUILD/kernel/event_bus.o" \
    "$BUILD/kernel/run_mru.o" \
    "$BUILD/kernel/setup.o" \
    "$BUILD/kernel/notepad.o" \
    "$BUILD/kernel/writepad.o" \
    "$BUILD/kernel/wyrm.o" \
    "$BUILD/kernel/sysmon.o" \
    "$BUILD/kernel/paint.o" \
    "$BUILD/kernel/viewer.o" \
    "$BUILD/kernel/fontview.o" \
    "$BUILD/kernel/cpl_colour.o" \
    "$BUILD/kernel/cpl_display.o" \
    "$BUILD/kernel/about.o" \
    "$BUILD/kernel/volmixer.o" \
    "$BUILD/kernel/strat3d.o" \
    "$BUILD/kernel/cpl_sounds.o" \
    "$BUILD/kernel/mediaplayer.o" \
    "$BUILD/kernel/iconstudio.o" \
    "$BUILD/kernel/welcome.o" \
    "$BUILD/kernel/minesweeper.o" \
    "$BUILD/kernel/hax.o" \
    "$BUILD/kernel/encyclopedia.o" \
    "$BUILD/kernel/bezdemo.o" \
    "$BUILD/kernel/calendar.o" \
    "$BUILD/kernel/sysprops.o" \
    "$BUILD/kernel/control.o" \
    "$BUILD/kernel/clock.o" \
    "$BUILD/kernel/find.o" \
    "$BUILD/kernel/gdt.o" \
    "$BUILD/kernel/idt.o" \
    "$BUILD/kernel/pic.o" \
    "$BUILD/kernel/pit.o" \
    "$BUILD/kernel/ata.o" \
    "$BUILD/kernel/pci.o" \
    "$BUILD/kernel/keyboard.o" \
    "$BUILD/kernel/mouse.o" \
    "$BUILD/kernel/serial.o" \
    "$BUILD/kernel/sb16.o" \
    "$BUILD/kernel/ac97.o" \
    "$BUILD/kernel/opl3.o" \
    "$BUILD/kernel/opl3_seq.o" \
    "$BUILD/kernel/audio.o" \
    "$BUILD/kernel/storage.o" \
    "$BUILD/kernel/input.o" \
    "$BUILD/kernel/gdt_flush.o" \
    "$BUILD/kernel/isr_stubs.o" \
    "$BUILD/kernel/irq_stubs.o"

echo "[5/6] Creating flat kernel binary & verifying size..."
"$OBJCOPY" -O binary "$BUILD/kernel/kernel.elf" "$BUILD/kernel/kernel.bin"
kernel_size=$(wc -c < "$BUILD/kernel/kernel.bin" | tr -d '[:space:]')
echo "    kernel.bin is $kernel_size bytes (cap $HDD_KERNEL_MAX_BYTES)"

if [ "$kernel_size" -gt "$HDD_KERNEL_MAX_BYTES" ]; then
    echo "Error: kernel.bin exceeds the 512 KB staging limit."
    exit 1
fi

echo "[6/6] Preparing HDD Data Drive and exporting images..."
if [ ! -f "$HDD" ] || [ "$1" = "reformat" ]; then
    echo "    Creating and formatting $HDD..."
    rm -f "$HDD"
    dd if=/dev/zero of="$HDD" bs=1M count="$HDD_SIZE_MB" status=none
    echo "$HDD_PART_BASE,+,0b,*" | sfdisk "$HDD" > /dev/null
    mformat -i "$HDD@@$HDD_PART_OFFSET" -F -v "STRATOS_HD" \
        -T "$HDD_PART_SEC" -h 255 -s 63 -c 8 \
        -R "$HDD_RESERVED" -H "$HDD_PART_BASE" ::
else
    echo "    Preserving existing $HDD (use './build.sh reformat' to wipe)."
fi

echo "Syncing assets..."
mcopy -i "$HDD@@$HDD_PART_OFFSET" -s -o assets/* :: 2>/dev/null || true
mcopy -i "$HDD@@$HDD_PART_OFFSET" -o "$BUILD/boot/mbr.bin" ::MBR.BIN
mcopy -i "$HDD@@$HDD_PART_OFFSET" -o "$BUILD/boot/vbr.bin" ::VBR.BIN

echo "Injecting raw bootloaders and kernel to HDD (Preserving Geometry)..."

# 1. Inject MBR to LBA 0 (Preserve Partition Table at offset 446, length 64)
dd if="$HDD" of="$BUILD/pt.bin" bs=1 skip=446 count=64 status=none
dd if="$BUILD/boot/mbr.bin" of="$HDD" bs=512 seek=0 count=1 conv=notrunc status=none
dd if="$BUILD/pt.bin" of="$HDD" bs=1 seek=446 count=64 conv=notrunc status=none

# 2. Inject VBR to LBA 2048 (Preserve BPB at offset 3, length 87)
# Math: 2048 sectors * 512 bytes = 1048576. + 3 bytes (JMP instruction) = 1048579.
dd if="$HDD" of="$BUILD/bpb.bin" bs=1 skip=1048579 count=87 status=none
dd if="$BUILD/boot/vbr.bin" of="$HDD" bs=512 seek=2048 count=1 conv=notrunc status=none
dd if="$BUILD/bpb.bin" of="$HDD" bs=1 seek=1048579 count=87 conv=notrunc status=none

# 3. Inject Stage 1.5 (C-Based Bootloader) to LBA 2049
dd if="$BUILD/boot/cdrom/stage15.bin" of="$HDD" bs=512 seek=2049 conv=notrunc status=none

# 4. Inject Kernel Payload directly to LBA 4096
# Safely inside the 4096-sector reserved area. No sentinel needed.
dd if="$BUILD/kernel/kernel.bin" of="$HDD" bs=512 seek=4096 conv=notrunc status=none

echo "Exporting hypervisor images..."
if command -v qemu-img >/dev/null 2>&1; then
    qemu-img convert -f raw -O vpc "$HDD" stratOS.vhd
    qemu-img convert -f raw -O vmdk "$HDD" stratOS.vmdk
    echo "    Exported stratOS.vhd and stratOS.vmdk"
else
    echo "    Note: qemu-img not found in PATH. Skipping hypervisor export."
fi

if [ -f tools/mkiso.sh ]; then
    sh tools/mkiso.sh "$BUILD" || echo "note: ISO step skipped"
fi

echo ""
echo "========================================="
echo "  StratOS 0.1.0 - The CD Trojan Horse"
echo "========================================="
echo "Boot from CD, use HDD for data."
echo ""
echo "CD     : qemu-system-i386 -m 64 -cdrom build/stratos.iso -hda ./$HDD -boot d -audiodev sdl,id=snd0 -device sb16,audiodev=snd0"
echo "VHD    : Import stratOS.vhd into VirtualBox (Attach stratos.iso to CD-ROM)"
echo "VMDK   : Import stratOS.vmdk into VMware (Attach stratos.iso to CD-ROM)"
echo ""