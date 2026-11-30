#include <graphics/font.h>
#include <graphics/framebuffer.h>

void font5x7_draw_char(int x, int y, char c, int scale, uint8_t color) {
    const font_t *f = font_get_default();
    uint8_t uc = (uint8_t)c;
    uint32_t bytes_per_row, glyph_size;
    const uint8_t *glyph;
    int row, col, sy, sx;

    if (uc >= f->num_glyphs) uc = '?';
    bytes_per_row = (f->width + 7) / 8;
    glyph_size = bytes_per_row * f->height;
    glyph = f->data + uc * glyph_size;
    if (scale < 1) scale = 1;

    for (row = 0; row < (int)f->height; row++) {
        for (col = 0; col < (int)f->width; col++) {
            uint8_t byte = glyph[row * bytes_per_row + col / 8];
            if (byte & (0x80 >> (col % 8))) {
                if (scale == 1) {
                    fb_put_pixel(x + col, y + row, color);
                } else {
                    for (sy = 0; sy < scale; sy++)
                        for (sx = 0; sx < scale; sx++)
                            fb_put_pixel(x + col * scale + sx, y + row * scale + sy, color);
                }
            }
        }
    }
}

void font5x7_draw_string(int x, int y, const char *s, int scale, uint8_t color) {
    const font_t *f = font_get_default();
    if (scale < 1) scale = 1;
    while (*s) {
        font5x7_draw_char(x, y, *s, scale, color);
        x += ((int)f->width + 1) * scale;
        s++;
    }
}

int font5x7_string_width(const char *s, int scale) {
    const font_t *f = font_get_default();
    int len = 0;
    if (scale < 1) scale = 1;
    while (s[len]) len++;
    return len * ((int)f->width + 1) * scale;
}

int font5x7_pixel(char c, int cx, int cy) {
    const font_t *f = font_get_default();
    uint8_t uc = (uint8_t)c;
    uint32_t bytes_per_row, glyph_size;
    const uint8_t *glyph;

    if (uc >= f->num_glyphs) uc = '?';
    if (cx < 0 || cy < 0 || cx >= (int)f->width || cy >= (int)f->height) return 0;

    bytes_per_row = (f->width + 7) / 8;
    glyph_size = bytes_per_row * f->height;
    glyph = f->data + uc * glyph_size;

    return (glyph[cy * bytes_per_row + cx / 8] & (0x80 >> (cx % 8))) ? 1 : 0;
}