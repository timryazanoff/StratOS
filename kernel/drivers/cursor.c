#include <types.h>
#include <fs/pen.h>
#include <graphics/framebuffer.h>

#pragma pack(push, 1)
typedef struct { uint16_t res, type, count; } ICONDIR;
typedef struct { 
    uint8_t w, h, colors, res; 
    uint16_t hot_x, hot_y; 
    uint32_t size, offset; 
} ICONDIRENTRY;
#pragma pack(pop)

static uint8_t cur_pixels[32 * 32];
static uint8_t cur_mask[32 * 32]; /* 1 = transparent, 0 = opaque */
static uint8_t cur_vesa_pal[256];
static int cur_hot_x = 0, cur_hot_y = 0;
static int cur_loaded = 0;

/* Borrowed from viewer.c */
static uint8_t match_color(uint8_t r, uint8_t g, uint8_t b) {
    uint8_t qr = (uint16_t)r * 5 / 255;
    uint8_t qg = (uint16_t)g * 5 / 255;
    uint8_t qb = (uint16_t)b * 5 / 255;
    return 16 + (36 * qr) + (6 * qg) + qb;
}

int cursor_load_cur(const char *filename) {
    uint8_t buf[65536]; /* Plenty for a cursor */
    int n = pen_read_file(filename, buf, sizeof(buf));
    if (n < 22) return -1;
    
    ICONDIR *dir = (ICONDIR*)buf;
    if (dir->type != 2 && dir->type != 1) return -1; /* 2=CUR, 1=ICO */
    if (dir->count == 0) return -1;
    
    /* Find the first 32x32 image */
    ICONDIRENTRY *entry = (ICONDIRENTRY*)(buf + 6);
    int best = -1;
    for (int i = 0; i < dir->count; i++) {
        if (entry[i].w == 32 && entry[i].h == 32) { best = i; break; }
    }
    if (best == -1) best = 0; /* Fallback to first */
    
    entry = &entry[best];
    cur_hot_x = entry->hot_x;
    cur_hot_y = entry->hot_y;
    
    uint8_t *img = buf + entry->offset;
    /* Skip BITMAPINFOHEADER (40 bytes) */
    uint8_t *pal = img + 40; 
    uint8_t *xor_mask = pal + (256 * 4);
    uint8_t *and_mask = xor_mask + (32 * 32);
    
    /* Map palette to VESA */
    for (int i = 0; i < 256; i++) {
        cur_vesa_pal[i] = match_color(pal[i*4+2], pal[i*4+1], pal[i*4+0]);
    }
    
    /* Extract pixels (BMP in ICO is bottom-up) */
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            int src_y = 31 - y;
            cur_pixels[y * 32 + x] = xor_mask[src_y * 32 + x];
            
            /* AND mask is 1bpp, packed */
            uint8_t and_byte = and_mask[src_y * 4 + (x / 8)];
            uint8_t and_bit = (and_byte >> (7 - (x % 8))) & 1;
            cur_mask[y * 32 + x] = and_bit; 
        }
    }
    
    cur_loaded = 1;
    return 0;
}

/* Call this from your mouse drawing routine in mouse.c */
void cursor_draw(int mx, int my) {
    if (!cur_loaded) return; /* Fallback to hardcoded arrow */
    
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            if (cur_mask[y * 32 + x] == 0) { /* Opaque */
                int px = mx + x - cur_hot_x;
                int py = my + y - cur_hot_y;
                if (px >= 0 && px < FB_WIDTH && py >= 0 && py < FB_HEIGHT) {
                    fb_put_pixel(px, py, cur_vesa_pal[cur_pixels[y * 32 + x]]);
                }
            }
        }
    }
}