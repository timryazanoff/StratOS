#include <types.h>
#include <fs/vfs.h>
#include <graphics/wm.h>

#define BANNER_W 280
#define BANNER_H 60

static uint8_t about_banner_buf[BANNER_W * BANNER_H * 3];
static int about_banner_loaded = 0;

static void load_about_banner(void) {
    uint8_t hdr[54];
    int n = vfs_read_file("SYSTEM/ABOUT.BMP", hdr, 54);
    if (n < 54 || hdr[0] != 'B' || hdr[1] != 'M') return;
    
    uint32_t offset = hdr[10] | (hdr[11] << 8) | (hdr[12] << 16) | (hdr[13] << 24);
    uint32_t w = hdr[18] | (hdr[19] << 8) | (hdr[20] << 16) | (hdr[21] << 24);
    uint32_t h = hdr[22] | (hdr[23] << 8) | (hdr[24] << 16) | (hdr[25] << 24);
    uint16_t bpp = hdr[28] | (hdr[29] << 8);
    
    /* Strict validation: Must be exactly 280x60, 24-bit */
    if (w != BANNER_W || h != BANNER_H || bpp != 24) return;
    
    static uint8_t full_file[65536];
    n = vfs_read_file("SYSTEM/ABOUT.BMP", full_file, sizeof(full_file));
    if (n < (int)(offset + BANNER_W * BANNER_H * 3)) return;
    
    for (uint32_t i = 0; i < BANNER_W * BANNER_H * 3; i++) {
        about_banner_buf[i] = full_file[offset + i];
    }
    about_banner_loaded = 1;
}

void about_draw_banner(int x, int y) {
    if (!about_banner_loaded) load_about_banner();
    if (!about_banner_loaded) return;
    
    /* BMP rows are padded to 4-byte boundaries */
    uint32_t row_size = ((BANNER_W * 3 + 3) & ~3);
    
    for (int py = 0; py < BANNER_H; py++) {
        /* BMP is bottom-up, so we read from the end of the buffer */
        const uint8_t *row = &about_banner_buf[(BANNER_H - 1 - py) * row_size];
        for (int px = 0; px < BANNER_W; px++) {
            uint8_t b = row[px * 3 + 0];
            uint8_t g = row[px * 3 + 1];
            uint8_t r = row[px * 3 + 2];
            
            /* 6x6x6 Color Cube Matching (True Color -> 216 Color VGA) */
            uint8_t qr = (uint16_t)r * 5 / 255;
            uint8_t qg = (uint16_t)g * 5 / 255;
            uint8_t qb = (uint16_t)b * 5 / 255;
            uint8_t col = 16 + 36 * qr + 6 * qg + qb;
            
            /* wm_fill_rect safely handles clipping and damage tracking */
            wm_fill_rect(x + px, y + py, 1, 1, col);
        }
    }
}