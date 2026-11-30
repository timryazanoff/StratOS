#ifndef RIGA_FRAMEBUFFER_H
#define RIGA_FRAMEBUFFER_H

#include <types.h>

#define FB_WIDTH  640
#define FB_HEIGHT 480

/* Standard 256-color palette indices (first 16 match standard VGA) */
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

void    fb_init(void);
void    fb_clear(uint8_t color);
void    fb_put_pixel(int x, int y, uint8_t color);
uint8_t fb_get_pixel(int x, int y);
void    fb_draw_rect(int x, int y, int w, int h, uint8_t color);
void    fb_draw_rect_outline(int x, int y, int w, int h, uint8_t color);
void    fb_set_palette_entry(uint8_t index, uint8_t r, uint8_t g, uint8_t b);
void    fb_scroll_up(int pixels, uint8_t color);
void    fb_flush_rect(int x, int y, int w, int h);
void    fb_flush(void);

#endif /* RIGA_FRAMEBUFFER_H */