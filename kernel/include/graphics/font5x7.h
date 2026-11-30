#ifndef RIGA_FONT5X7_H
#define RIGA_FONT5X7_H

#include <types.h>

void font5x7_draw_char(int x, int y, char c, int scale, uint8_t color);
void font5x7_draw_string(int x, int y, const char *s, int scale, uint8_t color);
int  font5x7_string_width(const char *s, int scale);

/* Coverage probe: 1 if font-space pixel (cx,cy) of glyph c is ink.
   Mirrors font5x7_draw_char's lookup, stride and MSB-first bit order. */
int  font5x7_pixel(char c, int cx, int cy);

#endif /* RIGA_FONT5X7_H */