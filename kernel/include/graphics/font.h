#ifndef RIGA_FONT_H
#define RIGA_FONT_H

#include <types.h>

/* Maximum glyph dimensions we support */
#define FONT_MAX_WIDTH  16
#define FONT_MAX_HEIGHT 32

typedef struct {
    uint8_t width;       /* Glyph width in pixels */
    uint8_t height;      /* Glyph height in pixels */
    uint16_t num_glyphs; /* Number of glyphs in the font */
    const uint8_t *data; /* Pointer to packed 1bpp glyph bitmap data */
} font_t;

/* Core font subsystem */
void font_init(void);
const font_t *font_get_default(void);

/* Loaders: return 0 on success, -1 on failure */
int font_load_psf(const uint8_t *buf, uint32_t size, font_t *out);
int font_load_fnt(const uint8_t *buf, uint32_t size, font_t *out);

void font_set_system_font(const font_t *f);

/* Drawing primitives */
void font_draw_char(int x, int y, char c, uint8_t color, const font_t *font);
void font_draw_string(int x, int y, const char *s, uint8_t color, const font_t *font);
int  font_string_width(const char *s, const font_t *font);
int font_char_width(char c, const font_t *font);

const font_t *font_get_builtin5x7(void);
void splash_draw_string(int x, int y, const char *s, int scale, uint8_t color);
int  splash_string_width(const char *s, int scale);

#endif /* RIGA_FONT_H */