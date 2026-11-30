#ifndef RIGA_GFX_ICON_H
#define RIGA_GFX_ICON_H

#include <types.h>

#define ICON_MAGIC "STRATOS_ICN"

typedef struct {
    int loaded;
    uint16_t w;
    uint16_t h;
    const uint8_t *pixels; /* Points into the loaded buffer */
    const uint8_t *mask;   /* Points into the loaded buffer */
} icon_t;

/* Loads an icon from a memory buffer. Returns 0 on success. */
int icon_load(const uint8_t *buf, uint32_t size, icon_t *out_icon);

/* Draws an icon at (x, y) with mask-aware transparency and screen bounds checking. */
void icon_draw(int x, int y, const icon_t *icon);

/* Returns 1 if the pixel at (lx, ly) inside the icon is opaque. */
int icon_is_opaque(const icon_t *icon, int lx, int ly);

#endif