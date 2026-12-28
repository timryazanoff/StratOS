#ifndef RIGA_FRAMEBUFFER_H
#define RIGA_FRAMEBUFFER_H

#include <types.h>

#define FB_WIDTH  640
#define FB_HEIGHT 480

/* ==========================================
 * 16-BIT HIGH COLOR MACROS
 * ========================================== */
#define RGB565(r, g, b) (uint16_t)( \
    (((uint16_t)(r) & 0xF8) << 8) | \
    (((uint16_t)(g) & 0xFC) << 3) | \
    ((uint16_t)(b) >> 3) )

#define STRAT16_BLACK       RGB565(0,   0,   0)
#define STRAT16_WHITE       RGB565(255, 255, 255)
#define STRAT16_LIGHT_GREY  RGB565(192, 192, 192)
#define STRAT16_DARK_GREY   RGB565(128, 128, 128)
#define STRAT16_GREY        RGB565(160, 160, 160)
#define STRAT16_BLUE        RGB565(0,   0,   255)
#define STRAT16_LIGHT_BLUE  RGB565(0,   120, 215) 
#define STRAT16_RED         RGB565(255, 0,   0)
#define STRAT16_GREEN       RGB565(0,   255, 0)

/* Dynamic BPP Detection */
int fb_get_bpp(void);
int fb_is_16bit(void);

/* Legacy 8-bit Palette Indices */
#define FB_BLACK         0
#define FB_BLUE          1
#define FB_GREEN         2
#define FB_CYAN          3
#define FB_RED           4
#define FB_MAGENTA       5
#define FB_BROWN         6
#define FB_LIGHT_GREY    7
#define FB_DARK_GREY     8
#define FB_LIGHT_BLUE    9
#define FB_LIGHT_GREEN   10
#define FB_LIGHT_CYAN    11
#define FB_LIGHT_RED     12
#define FB_LIGHT_MAGENTA 13
#define FB_YELLOW        14
#define FB_WHITE         15

/* ==========================================
 * FRAMEBUFFER API 
 * Upgraded to 32-bit color containers to prevent 
 * the compiler from truncating 16-bit High Color.
 * ========================================== */
void     fb_init(void);
void     fb_clear(uint32_t color);
void     fb_put_pixel(int x, int y, uint32_t color);
uint32_t fb_get_pixel(int x, int y);
void     fb_draw_rect(int x, int y, int w, int h, uint32_t color);
void     fb_draw_rect_outline(int x, int y, int w, int h, uint32_t color);
void     fb_set_palette_entry(uint8_t index, uint8_t r, uint8_t g, uint8_t b);
void     fb_scroll_up(int pixels, uint32_t color);
void     fb_flush_rect(int x, int y, int w, int h);
void     fb_flush(void);
void     fb_blend_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha);

#endif /* RIGA_FRAMEBUFFER_H */