#!/bin/sh
# Build a bootable StratOS El Torito ISO (no emulation).
# Usage: tools/mkiso.sh [build_dir]
set -e

BUILD="${1:-build}"
ISO_ROOT="$BUILD/iso_root"
OUT="$BUILD/stratos.iso"

STAGE1="$BUILD/boot/cdrom/stage1.bin"
STAGE2="$BUILD/boot/cdrom/stage15.bin"
KERNEL="$BUILD/kernel/kernel.bin"

for f in "$STAGE1" "$STAGE2" "$KERNEL"; do
    if [ ! -f "$f" ]; then
        echo "mkiso: missing $f" >&2
        exit 1
    fi
done

# Stage 1 must be exactly one 2048-byte CD sector.
SIZE=$(wc -c < "$STAGE1" | tr -d ' ')
if [ "$SIZE" != "2048" ]; then
    echo "mkiso: stage1.bin is $SIZE bytes, expected 2048" >&2
    exit 1
fi

rm -rf "$ISO_ROOT"
mkdir -p "$ISO_ROOT/boot"

cp "$STAGE1" "$ISO_ROOT/boot/stage1.bin"
cp "$STAGE2" "$ISO_ROOT/STAGE2.BIN"
cp "$KERNEL" "$ISO_ROOT/KERNEL.BIN"

# Optional payload directory (fonts, icons, wallpapers, samples).
if [ -d assets ]; then
    cp -R assets/. "$ISO_ROOT/"
fi

# NOTE: deliberately NO -boot-info-table. That option overwrites bytes
# 8..63 of the boot image with its own pointers, which would corrupt
# stage 1's code.
ISO_ARGS="-V STRATOS -iso-level 1 -b boot/stage1.bin -c boot/boot.cat -no-emul-boot -boot-load-size 4"

if command -v xorriso >/dev/null 2>&1; then
    xorriso -as mkisofs -quiet -o "$OUT" $ISO_ARGS "$ISO_ROOT"
elif command -v genisoimage >/dev/null 2>&1; then
    genisoimage -quiet -o "$OUT" $ISO_ARGS "$ISO_ROOT"
elif command -v mkisofs >/dev/null 2>&1; then
    mkisofs -quiet -o "$OUT" $ISO_ARGS "$ISO_ROOT"
else
    echo "mkiso: need xorriso, genisoimage, or mkisofs" >&2
    exit 1
fi

echo "mkiso: wrote $OUT ($(wc -c < "$OUT" | tr -d ' ') bytes)"