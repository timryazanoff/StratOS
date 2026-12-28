#ifndef GRAPHICS_COLOR16_H
#define GRAPHICS_COLOR16_H

#include <types.h>

/* ==========================================
 * STRATOS 16-BIT HIGH COLOR (RGB565) ENGINE
 * ========================================== */

/* Pack 8-bit RGB values into a 16-bit RGB565 integer */
#define RGB565(r, g, b) (uint16_t)( \
    (((uint16_t)(r) & 0xF8) << 8) | \
    (((uint16_t)(g) & 0xFC) << 3) | \
    ((uint16_t)(b) >> 3) )

/* ==========================================
 * STRATAPIOCA & WM STANDARD PALETTE
 * ========================================== */
#define STRAT_COLOR_BLACK       RGB565(0,   0,   0)
#define STRAT_COLOR_WHITE       RGB565(255, 255, 255)
#define STRAT_COLOR_LIGHT_GREY  RGB565(192, 192, 192)
#define STRAT_COLOR_DARK_GREY   RGB565(128, 128, 128)
#define STRAT_COLOR_GREY        RGB565(160, 160, 160)

#define STRAT_COLOR_RED         RGB565(255, 0,   0)
#define STRAT_COLOR_GREEN       RGB565(0,   255, 0)
#define STRAT_COLOR_BLUE        RGB565(0,   0,   255)
#define STRAT_COLOR_LIGHT_BLUE  RGB565(0,   120, 215) /* Windows 98/2K Titlebar Blue */

#define STRAT_COLOR_YELLOW      RGB565(255, 255, 0)
#define STRAT_COLOR_CYAN        RGB565(0,   255, 255)
#define STRAT_COLOR_MAGENTA     RGB565(255, 0,   255)

/* Legacy aliases for gradual migration */
#define FB_BLACK        STRAT_COLOR_BLACK
#define FB_WHITE        STRAT_COLOR_WHITE
#define FB_LIGHT_GREY   STRAT_COLOR_LIGHT_GREY
#define FB_DARK_GREY    STRAT_COLOR_DARK_GREY
#define FB_BLUE         STRAT_COLOR_LIGHT_BLUE
#define FB_RED          STRAT_COLOR_RED
#define FB_GREEN        STRAT_COLOR_GREEN

#endif /* GRAPHICS_COLOR16_H */