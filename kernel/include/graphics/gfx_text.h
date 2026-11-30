#ifndef RIGA_GFX_TEXT_H
#define RIGA_GFX_TEXT_H

#include <graphics/framebuffer.h>
#include <graphics/font.h>  /* Provides font_t and default font dimensions */

/* Legacy font dimensions derived from the default font */
/* These must be compile-time constants for TEXT_COLS/TEXT_ROWS macros */
#define FONT_WIDTH       5
#define FONT_HEIGHT      7
#define FONT_FIRST_CHAR  32
#define FONT_LAST_CHAR   126
#define FONT_GLYPH_COUNT 95

#define TEXT_COLS (FB_WIDTH / FONT_WIDTH)    /* 128 */
#define TEXT_ROWS (FB_HEIGHT / FONT_HEIGHT)  /* 68 */

void gfx_init(void);
void gfx_putchar(char c);
void gfx_write_string(const char *s);
void gfx_set_color(uint8_t fg, uint8_t bg);
void gfx_clear(void);
void gfx_scroll_up(int lines, uint8_t bg_color);

#endif /* RIGA_GFX_TEXT_H */