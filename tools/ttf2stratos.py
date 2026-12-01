#!/usr/bin/env python3
"""
ttf2stratos.py - Convert TTF/OTF fonts to StratOS .FNT format
Usage: python3 ttf2stratos.py input.ttf output.fnt [--size 12] [--chars 256]
"""
import argparse
import struct
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print("ERROR: Pillow package is required. Install with: pip install Pillow")
    sys.exit(1)

def convert(ttf_path, fnt_path, px_size, num_chars):
    # 1. Validate file existence
    if not os.path.isfile(ttf_path):
        print(f"ERROR: Font file not found: {ttf_path}")
        print(f"Current working directory: {os.getcwd()}")
        sys.exit(1)

    # 2. Load the font safely
    try:
        font = ImageFont.truetype(ttf_path, px_size)
    except OSError as e:
        print(f"ERROR: Cannot open font file: {e}")
        print(f"  Path tried: {os.path.abspath(ttf_path)}")
        print(f"  Make sure the file is a valid .ttf or .otf font (not .woff/.woff2)")
        sys.exit(1)

    # 3. Measure a comprehensive string to get the true max ink bounds
    # This prevents clipping of tall ascenders or deep descenders.
    test_string = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()_+[]{}|;':\",./<>?`~"
    
    # getbbox returns (left, top, right, bottom) relative to the origin (0,0)
    # Note: 'left' and 'top' can be negative if the font draws outside its nominal box.
    left, top, right, bottom = font.getbbox(test_string)
    
    ink_w = right - left
    ink_h = bottom - top
    
    # Add 2px padding to width and height to guarantee breathing room
    glyph_w = ink_w + 2
    glyph_h = ink_h + 2
    
    # Clamp to our C engine's maximum supported dimensions
    glyph_w = max(1, min(glyph_w, 16))
    glyph_h = max(1, min(glyph_h, 32))
    
    bytes_per_row = (glyph_w + 7) // 8
    
    print(f"Rendering {num_chars} glyphs at {glyph_w}x{glyph_h} cell (from {px_size}pt font)")
    
    bitmap_data = bytearray()
    
    # Calculate the drawing offset: shift the text so the ink's 'left' and 'top' 
    # align safely inside our padded cell.
    offset_x = -left + 1
    offset_y = -top + 1
    
    for codepoint in range(num_chars):
        img = Image.new('1', (glyph_w, glyph_h), 0)
        draw = ImageDraw.Draw(img)
        try:
            ch = chr(codepoint) if codepoint >= 32 else ' '
            # Draw with the calculated offset to prevent clipping
            draw.text((offset_x, offset_y), ch, font=font, fill=1)
        except Exception:
            pass  # Leave blank for unrenderable/control chars
            
        # Pack into 1bpp row-major format (MSB first)
        for y in range(glyph_h):
            for bx in range(bytes_per_row):
                byte = 0
                for bit in range(8):
                    col = bx * 8 + bit
                    if col < glyph_w and img.getpixel((col, y)):
                        byte |= (0x80 >> bit)
                bitmap_data.append(byte)
                
    # Write FNT: [u8 w][u8 h][u16 num_glyphs][bitmap data]
    with open(fnt_path, 'wb') as f:
        f.write(struct.pack('<BBH', glyph_w, glyph_h, num_chars))
        f.write(bitmap_data)
        
    file_size = 4 + len(bitmap_data)
    print(f"Successfully wrote {fnt_path} ({file_size} bytes)")

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Convert TTF/OTF to StratOS FNT')
    parser.add_argument('input', help='Input TTF/OTF file')
    parser.add_argument('output', help='Output FNT file')
    parser.add_argument('--size', type=int, default=12, help='Pixel size (default: 12)')
    parser.add_argument('--chars', type=int, default=256, help='Number of glyphs (default: 256)')
    args = parser.parse_args()
    
    convert(args.input, args.output, args.size, args.chars)