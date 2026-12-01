#!/usr/bin/env python3
"""
imgconv.py - Raw IMG to fixed VHD / monolithic-flat VMDK converter

Usage:
    python3 tools/imgconv.py input.img output.vhd
    python3 tools/imgconv.py input.img output.vmdk
"""

import argparse
import os
import random
import struct
import sys
import time

VHD_EPOCH = 946684800  # Unix timestamp for 2000-01-01 00:00:00 UTC

def geom_chs(total_sectors):
    """
    Strict Microsoft VHD CHS calculation.
    VHD spec requires heads <= 16 and spt <= 255.
    Uses ceiling division to ensure CHS capacity >= total_sectors,
    preventing VirtualBox from rejecting the disk as corrupt.
    """
    if total_sectors > 65535 * 16 * 255:
        total_sectors = 65535 * 16 * 255
        
    if total_sectors >= 65535 * 16 * 63:
        spt = 255
        heads = 16
        # Ceiling division to prevent truncation
        cyl = (total_sectors + (spt * heads) - 1) // (spt * heads)
    else:
        spt = 17
        # Initial cylinder guess
        cyl = total_sectors // (spt * 4)
        if cyl == 0:
            cyl = 1
            
        # Find the minimum heads (4 to 16) that covers the disk
        heads = 16
        for h in range(4, 17):
            if cyl * spt * h >= total_sectors:
                heads = h
                break
                
        # Safety check: if even 16 heads isn't enough due to truncation, bump cyl
        if cyl * spt * heads < total_sectors:
            cyl = (total_sectors + (spt * heads) - 1) // (spt * heads)
            
    if cyl > 65535:
        cyl = 65535
        
    return cyl, heads, spt

def write_vhd(in_path, out_path, size):
    """Writes raw data followed by a 512-byte conectix footer."""
    cyl, heads, spt = geom_chs(size // 512)
    ts = int(time.time() - VHD_EPOCH)
    unique_id = bytes([random.randint(0, 255) for _ in range(16)])
    
    # 512-byte footer buffer
    footer = bytearray(512)
    
    footer[0:8] = b"conectix"                      # Cookie
    struct.pack_into(">I", footer, 8, 0x00000002)  # Features
    struct.pack_into(">I", footer, 12, 0x00010000) # Format Version
    struct.pack_into(">Q", footer, 16, 0xFFFFFFFFFFFFFFFF) # Data Offset (Fixed)
    struct.pack_into(">I", footer, 24, ts)         # Timestamp
    footer[28:32] = b"imgc"                        # Creator App
    struct.pack_into(">I", footer, 32, 0x00010000) # Creator Version
    footer[36:40] = b"Linu"                        # Creator Host OS
    struct.pack_into(">Q", footer, 40, size)       # Original Size
    struct.pack_into(">Q", footer, 48, size)       # Current Size
    struct.pack_into(">H", footer, 56, cyl)        # Cylinders
    footer[58] = heads                             # Heads (Strictly <= 16 for VHD)
    footer[59] = spt                               # Sectors per track
    struct.pack_into(">I", footer, 60, 2)          # Disk Type (Fixed)
    struct.pack_into(">I", footer, 64, 0)          # Checksum placeholder
    footer[68:84] = unique_id                      # Unique ID
    footer[84] = 0                                 # Saved State
    
    # Calculate Checksum (One's complement of the sum of all bytes)
    checksum = sum(footer) & 0xFFFFFFFF
    checksum = (~checksum) & 0xFFFFFFFF
    struct.pack_into(">I", footer, 64, checksum)
    
    with open(in_path, "rb") as fin, open(out_path, "wb") as fout:
        while True:
            chunk = fin.read(65536)
            if not chunk:
                break
            fout.write(chunk)
        fout.write(footer)

def write_vmdk(in_path, out_path, size):
    """Writes raw data to a flat extent and generates a text descriptor."""
    sectors = size // 512
    cyl, heads, spt = geom_chs(sectors)
    cid = random.randint(0, 0x7FFFFFFF)
    
    base = out_path
    if base.lower().endswith(".vmdk"):
        base = base[:-5]
        
    flat_path = f"{base}-flat.vmdk"
    
    with open(in_path, "rb") as fin, open(flat_path, "wb") as fout:
        while True:
            chunk = fin.read(65536)
            if not chunk:
                break
            fout.write(chunk)
            
    descriptor = f"""# Disk DescriptorFile
version=1
CID={cid:08x}
parentCID=ffffffff
createType="monolithicFlat"

# Extent description
RW {sectors} FLAT "{os.path.basename(flat_path)}" 0

# The Disk Data Base
#DDB
ddb.virtualHWVersion = "4"
ddb.adapterType = "ide"
ddb.geometry.cylinders = "{cyl}"
ddb.geometry.heads = "{heads}"
ddb.geometry.sectors = "{spt}"
"""
    with open(out_path, "w") as f:
        f.write(descriptor)

def main():
    parser = argparse.ArgumentParser(description="Convert raw IMG to fixed VHD or monolithic-flat VMDK.")
    parser.add_argument("input", help="Input raw .img file")
    parser.add_argument("output", help="Output .vhd or .vmdk file")
    args = parser.parse_args()
    
    if not os.path.isfile(args.input):
        print(f"Error: Input file '{args.input}' not found.", file=sys.stderr)
        sys.exit(1)
        
    size = os.path.getsize(args.input)
    if size % 512 != 0:
        print("Warning: size not a multiple of 512", file=sys.stderr)
        
    out_lower = args.output.lower()
    if out_lower.endswith(".vhd"):
        write_vhd(args.input, args.output, size)
        print(f"wrote {args.output} (fixed VHD, {size} bytes)")
    elif out_lower.endswith(".vmdk"):
        write_vmdk(args.input, args.output, size)
        print(f"wrote {args.output} and its flat extent")
    else:
        print("Error: output must end in .vhd or .vmdk", file=sys.stderr)
        sys.exit(1)

if __name__ == "__main__":
    main()