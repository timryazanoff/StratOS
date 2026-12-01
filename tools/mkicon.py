#!/usr/bin/env python3
import struct, os

def make_icon(name, draw_func):
    w, h = 32, 32
    pixels = bytearray(w * h)
    mask = bytearray((w * h + 7) // 8)
    draw_func(pixels, mask, w, h)
    with open(f"assets/{name}.ICN", "wb") as f:
        f.write(b"STRATOS_ICN\x00")
        f.write(struct.pack("<HH", w, h))
        f.write(pixels)
        f.write(mask)

def set_px(pixels, mask, w, x, y, color):
    if 0 <= x < w and 0 <= y < 32:
        idx = y * w + x
        pixels[idx] = color
        mask[idx // 8] |= (1 << (7 - (idx % 8)))

# VESA 6x6x6 Palette Approximations
YELLOW, BLUE, BLACK, WHITE, GREEN, RED, GREY = 226, 21, 0, 255, 28, 196, 168

def draw_fileman(p, m, w, h):
    for y in range(8, 28):
        for x in range(4, 28): set_px(p, m, w, x, y, YELLOW)
    for y in range(4, 10):
        for x in range(4, 16): set_px(p, m, w, x, y, YELLOW)
    for x in range(4, 28): set_px(p, m, w, x, 8, BLACK); set_px(p, m, w, x, 27, BLACK)
    for y in range(8, 28): set_px(p, m, w, 4, y, BLACK); set_px(p, m, w, 27, y, BLACK)

def draw_paint(p, m, w, h):
    for y in range(4, 28):
        for x in range(4, 28): set_px(p, m, w, x, y, WHITE)
    for x in range(4, 28): set_px(p, m, w, x, 4, BLACK); set_px(p, m, w, x, 27, BLACK)
    for y in range(4, 28): set_px(p, m, w, 4, y, BLACK); set_px(p, m, w, 27, y, BLACK)
    for y in range(10, 16):
        for x in range(8, 14): set_px(p, m, w, x, y, RED)
    for y in range(16, 22):
        for x in range(14, 20): set_px(p, m, w, x, y, BLUE)
    for y in range(12, 18):
        for x in range(20, 26): set_px(p, m, w, x, y, GREEN)

def draw_term(p, m, w, h):
    for y in range(4, 28):
        for x in range(2, 30): set_px(p, m, w, x, y, BLACK)
    for x in range(2, 30): set_px(p, m, w, x, 4, GREY); set_px(p, m, w, x, 27, GREY)
    for y in range(4, 28): set_px(p, m, w, 2, y, GREY); set_px(p, m, w, 29, y, GREY)
    for x in range(6, 10): set_px(p, m, w, x, 10, GREEN)
    for x in range(12, 24): set_px(p, m, w, x, 10, WHITE)

def draw_viewer(p, m, w, h):
    for y in range(4, 28):
        for x in range(4, 28): set_px(p, m, w, x, y, WHITE)
    for x in range(4, 28): set_px(p, m, w, x, 4, BLACK); set_px(p, m, w, x, 27, BLACK)
    for y in range(4, 28): set_px(p, m, w, 4, y, BLACK); set_px(p, m, w, 27, y, BLACK)
    for y in range(18, 26):
        for x in range(6, 26): set_px(p, m, w, x, y, GREEN)
    for y in range(8, 14):
        for x in range(18, 24): set_px(p, m, w, x, y, YELLOW)

os.makedirs("assets", exist_ok=True)
make_icon("FILEMAN", draw_fileman)
make_icon("PAINT", draw_paint)
make_icon("TERM", draw_term)
make_icon("VIEWER", draw_viewer)
print("Successfully generated 4 .ICN files in assets/")