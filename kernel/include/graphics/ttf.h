#ifndef TTF_H
#define TTF_H

#include <types.h>

/* Zero-allocation Font Structure (Just points into the VFS buffer) */
typedef struct {
    const uint8_t *data;
    uint32_t size;
    
    /* Table Pointers */
    const uint8_t *head;
    const uint8_t *maxp;
    const uint8_t *cmap;
    const uint8_t *loca;
    const uint8_t *glyf;
    const uint8_t *hhea;
    const uint8_t *hmtx;
    
    /* Parsed Globals */
    uint16_t units_per_em;
    uint16_t num_glyphs;
    int16_t  index_to_loc_format; /* 0 = short (uint16), 1 = long (uint32) */
    uint16_t num_h_metrics;
    int16_t  ascent;
    int16_t  descent;
} strat_ttf_font_t;

/* Initialize and parse the font tables from a memory buffer */
int strat_ttf_init(strat_ttf_font_t *font, const uint8_t *data, uint32_t size);

/* Get the glyph index for a Unicode codepoint (Supports ASCII/Latin via CMap Format 4) */
uint16_t strat_ttf_get_glyph_index(const strat_ttf_font_t *font, uint32_t codepoint);

/* Get the horizontal advance width for a glyph */
int strat_ttf_get_advance(const strat_ttf_font_t *font, uint16_t glyph_index);

/* Rasterize a glyph into an 8-bit alpha bitmap buffer.
   Returns the width and height of the rendered glyph, and the x/y offsets. */
typedef struct {
    int width, height;
    int x_offset, y_offset;
    int advance;
} strat_ttf_glyph_metrics_t;

void strat_ttf_rasterize(const strat_ttf_font_t *font, uint16_t glyph_index, 
                         int pixel_height, uint8_t *out_bitmap, strat_ttf_glyph_metrics_t *metrics);

#endif