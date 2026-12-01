#!/usr/bin/env python3
"""
mkfont.py - TTF/OTF -> PSF bitmap font converter for StratOS.

Host-side asset tool. Produces a validated PC Screen Font file that the
kernel's existing font_load_psf() path can read. No kernel code involved.

Requires: pillow  (pip install pillow)

Usage:
    python3 tools/mkfont.py assets/DejaVuSans.ttf assets/UI12.PSF
    python3 tools/mkfont.py assets/DejaVuSans.ttf assets/UI16.PSF --height 16
    python3 tools/mkfont.py assets/Vera.ttf assets/WIDE.PSF --psf2 --width 10 --height 14
    python3 tools/mkfont.py assets/DejaVuSans.ttf out.PSF --preview
"""

import argparse
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    sys.stderr.write(
        "error: pillow is required.\n"
        "       install it with:  pip install pillow\n"
    )
    sys.exit(2)

FIRST_PRINTABLE = 32
LAST_PRINTABLE = 126
GLYPH_COUNT = 256

PSF1_MAGIC = 0x0436
PSF2_MAGIC = 0x864AB572


def pick_font(path, cell_h):
    """Largest pixel size whose ascent+descent fits inside cell_h."""
    for size in range(cell_h, 3, -1):
        try:
            f = ImageFont.truetype(path, size)
        except OSError as e:
            sys.stderr.write("error: cannot open '%s': %s\n" % (path, e))
            sys.exit(2)
        asc, desc = f.getmetrics()
        if asc + desc <= cell_h:
            return f, size, asc, desc
    sys.stderr.write(
        "error: no pixel size fits a %dpx cell; try --height 16 or larger\n" % cell_h
    )
    sys.exit(3)


def render_cell(font, ch, cell_w, cell_h):
    """Render one glyph into a cell. Returns (rows, clipped).

    rows is a list of cell_h integers, MSB = leftmost pixel.
    Drawn with the ascender at row 0, which is the PSF convention.
    """
    pad_w = cell_w * 4
    pad_h = cell_h * 2
    img = Image.new("1", (pad_w, pad_h), 0)
    draw = ImageDraw.Draw(img)
    draw.text((0, 0), ch, font=font, fill=1)
    px = img.load()

    max_x = -1
    for y in range(pad_h):
        for x in range(pad_w):
            if px[x, y]:
                if x > max_x:
                    max_x = x

    rows = [0] * cell_h
    for y in range(cell_h):
        bits = 0
        for x in range(cell_w):
            if px[x, y]:
                bits |= 0x80 >> x
        rows[y] = bits

    return rows, (max_x >= cell_w)


def build_glyphs(font, cell_w, cell_h):
    glyphs = []
    clipped = []
    empty = []

    for code in range(GLYPH_COUNT):
        if code < FIRST_PRINTABLE or code > LAST_PRINTABLE:
            glyphs.append([0] * cell_h)
            continue
        ch = chr(code)
        rows, was_clipped = render_cell(font, ch, cell_w, cell_h)
        glyphs.append(rows)
        if was_clipped:
            clipped.append(ch)
        if code != FIRST_PRINTABLE and not any(rows):
            empty.append(ch)

    return glyphs, clipped, empty


def pack_psf1(glyphs, cell_h):
    if cell_h > 255:
        sys.stderr.write("error: PSF1 charsize must be <= 255 (height %d)\n" % cell_h)
        sys.exit(3)
    out = bytearray()
    out.append(PSF1_MAGIC & 0xFF)
    out.append((PSF1_MAGIC >> 8) & 0xFF)
    out.append(0)          # mode 0: 256 glyphs, no unicode table
    out.append(cell_h)     # charsize: width 8 -> 1 byte per row
    for rows in glyphs:
        out.extend(bytes(rows))
    return bytes(out)


def pack_psf2(glyphs, cell_w, cell_h):
    stride = (cell_w + 7) // 8
    charsize = stride * cell_h
    out = bytearray()
    for shift in (0, 8, 16, 24):
        out.append((PSF2_MAGIC >> shift) & 0xFF)
    def u32(v):
        for shift in (0, 8, 16, 24):
            out.append((v >> shift) & 0xFF)
    u32(0)              # version
    u32(32)             # headersize
    u32(0)              # flags: no unicode table
    u32(GLYPH_COUNT)    # length
    u32(charsize)
    u32(cell_h)
    u32(cell_w)
    for rows in glyphs:
        for bits in rows:
            for b in range(stride):
                out.append((bits >> (8 * (stride - 1 - b))) & 0xFF)
    return bytes(out)


def preview(glyphs, text, cell_w, cell_h):
    print("")
    print("preview: %r" % text)
    print("-" * (len(text) * (cell_w + 1)))
    for y in range(cell_h):
        line = []
        for ch in text:
            code = ord(ch)
            rows = glyphs[code] if 0 <= code < GLYPH_COUNT else [0] * cell_h
            line.append("".join(
                "#" if (rows[y] >> (cell_w - 1 - x)) & 1 else "."
                for x in range(cell_w)
            ))
        print(" ".join(line))
    print("-" * (len(text) * (cell_w + 1)))


def main():
    ap = argparse.ArgumentParser(
        description="Convert a TTF/OTF font into a StratOS-loadable PSF bitmap font."
    )
    ap.add_argument("input", help="source .ttf or .otf")
    ap.add_argument("output", help="destination .PSF")
    ap.add_argument("--height", type=int, default=12,
                    help="cell height in pixels (default 12)")
    ap.add_argument("--width", type=int, default=8,
                    help="cell width in pixels (default 8; PSF1 forces 8)")
    ap.add_argument("--psf2", action="store_true",
                    help="emit PSF2 instead of PSF1 (allows width != 8)")
    ap.add_argument("--preview", action="store_true",
                    help="print an ASCII-art preview before writing")
    ap.add_argument("--force", action="store_true",
                    help="write even if glyphs are clipped or missing")
    args = ap.parse_args()

    if args.height < 4 or args.height > 64:
        sys.stderr.write("error: --height must be between 4 and 64\n")
        return 2
    if args.width < 4 or args.width > 32:
        sys.stderr.write("error: --width must be between 4 and 32\n")
        return 2
    if not args.psf2 and args.width != 8:
        sys.stderr.write("note: PSF1 requires width 8; forcing 8 (use --psf2 for %d)\n"
                         % args.width)
        args.width = 8

    if not os.path.isfile(args.input):
        sys.stderr.write("error: no such file: %s\n" % args.input)
        return 2

    font, px_size, asc, desc = pick_font(args.input, args.height)
    glyphs, clipped, empty = build_glyphs(font, args.width, args.height)

    print("source      : %s" % args.input)
    print("pixel size  : %d  (ascent %d, descent %d)" % (px_size, asc, desc))
    print("cell        : %dx%d" % (args.width, args.height))
    print("format      : %s" % ("PSF2" if args.psf2 else "PSF1"))
    print("glyphs      : %d  (printable ASCII %d-%d)"
          % (GLYPH_COUNT, FIRST_PRINTABLE, LAST_PRINTABLE))

    if clipped:
        print("CLIPPED     : %d glyph(s) exceed %dpx: %s"
              % (len(clipped), args.width, "".join(clipped)))
    if empty:
        print("MISSING     : %d glyph(s) rendered blank: %s"
              % (len(empty), "".join(empty)))
    if not clipped and not empty:
        print("coverage    : OK, no clipping, no blanks")

    if args.preview:
        preview(glyphs, "AaBbGg 0123", args.width, args.height)

    if (clipped or empty) and not args.force:
        sys.stderr.write(
            "\nrefusing to write: fix the cell size (try --psf2 --width 10 "
            "or a larger --height), or pass --force to accept the loss.\n"
        )
        return 4

    blob = pack_psf2(glyphs, args.width, args.height) if args.psf2 \
        else pack_psf1(glyphs, args.height)

    outdir = os.path.dirname(os.path.abspath(args.output))
    if outdir and not os.path.isdir(outdir):
        os.makedirs(outdir, exist_ok=True)

    with open(args.output, "wb") as fh:
        fh.write(blob)

    print("wrote       : %s  (%d bytes)" % (args.output, len(blob)))
    return 0


if __name__ == "__main__":
    sys.exit(main())