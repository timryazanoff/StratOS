#include <graphics/icon.h>
#include <graphics/framebuffer.h>
#include "../lib/string.h"

int icon_load(const uint8_t *buf, uint32_t size, icon_t *out_icon) {
    uint16_t w, h;
    uint32_t pixel_size, mask_size;
    int i;
    
    if (!buf || !out_icon || size < 16) return -1;
    
    /* Verify Magic */
    for (i = 0; i < 11; i++) {
        if (buf[i] != ICON_MAGIC[i]) return -1;
    }
    
    w = *(const uint16_t*)&buf[12];
    h = *(const uint16_t*)&buf[14];
    
    if (w == 0 || h == 0 || w > 64 || h > 64) return -1;
    
    pixel_size = (uint32_t)w * h;
    mask_size = (pixel_size + 7) / 8;
    
    if (size < 16 + pixel_size + mask_size) return -1;
    
    out_icon->loaded = 1;
    out_icon->w = w;
    out_icon->h = h;
    out_icon->pixels = &buf[16];
    out_icon->mask = &buf[16 + pixel_size];
    
    return 0;
}

void icon_draw(int x, int y, const icon_t *icon) {
    int row, col, px, py, bit_idx, byte_idx, bit_off;
    uint8_t color;
    
    if (!icon || !icon->loaded) return;
    
    for (row = 0; row < icon->h; row++) {
        py = y + row;
        if (py < 0 || py >= FB_HEIGHT) continue;
        
        for (col = 0; col < icon->w; col++) {
            px = x + col;
            if (px < 0 || px >= FB_WIDTH) continue;
            
            /* Check 1bpp Mask (MSB first) */
            bit_idx = row * icon->w + col;
            byte_idx = bit_idx / 8;
            bit_off = 7 - (bit_idx % 8);
            
            if (icon->mask[byte_idx] & (1 << bit_off)) {
                color = icon->pixels[bit_idx];
                fb_put_pixel(px, py, color);
            }
        }
    }
}

int icon_is_opaque(const icon_t *icon, int lx, int ly) {
    int bit_idx, byte_idx, bit_off;
    if (!icon || !icon->loaded) return 0;
    if (lx < 0 || ly < 0 || lx >= icon->w || ly >= icon->h) return 0;
    
    bit_idx = ly * icon->w + lx;
    byte_idx = bit_idx / 8;
    bit_off = 7 - (bit_idx % 8);
    
    return (icon->mask[byte_idx] & (1 << bit_off)) ? 1 : 0;
}