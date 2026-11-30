#include <graphics/wallpaper.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <types.h>

static uint8_t wp_buf[640 * 480];
static int wp_active = 0;
static char wp_name[13] = "";

static uint8_t match_color(uint8_t r, uint8_t g, uint8_t b)
{
    /*
     * Map 24-bit RGB to the standard VESA 6x6x6 color cube.
     * The cube starts at index 16 in our DAC palette.
     * Each channel is quantized to 6 levels (0 to 5).
     */
    uint8_t qr = (uint16_t)r * 5 / 255;
    uint8_t qg = (uint16_t)g * 5 / 255;
    uint8_t qb = (uint16_t)b * 5 / 255;
    
    return 16 + (36 * qr) + (6 * qg) + qb;
}

int wallpaper_load(const char *filename)
{
    static uint8_t bmp_raw[921654];
    int fsize;
    int w, h, bpp, row_size;
    int x, y, data_offset;

    fsize = pen_read_file(filename, bmp_raw, sizeof(bmp_raw));
    if (fsize < 54) return -1;
    if (bmp_raw[0] != 'B' || bmp_raw[1] != 'M') return -1;

    w = bmp_raw[18] | (bmp_raw[19] << 8);
    h = bmp_raw[22] | (bmp_raw[23] << 8);
    bpp = bmp_raw[28] | (bmp_raw[29] << 8);

    if (w != 640 || h != 480 || bpp != 24) return -1;

    row_size = ((w * 3 + 3) & ~3);
    data_offset = bmp_raw[10] | (bmp_raw[11] << 8) | (bmp_raw[12] << 16) | (bmp_raw[13] << 24);

    for (y = 0; y < 480; y++) {
        int src_y = 479 - y;
        uint8_t *row = &bmp_raw[data_offset + src_y * row_size];
        for (x = 0; x < 640; x++) {
            uint8_t b = row[x * 3 + 0];
            uint8_t g = row[x * 3 + 1];
            uint8_t r = row[x * 3 + 2];
            
            /* FIXED: Route through the 256-color VESA cube */
            wp_buf[y * 640 + x] = match_color(r, g, b);
        }
    }

    wp_active = 1;
    for (x = 0; x < 12 && filename[x]; x++) wp_name[x] = filename[x];
    wp_name[x] = 0;

    return 0;
}

void wallpaper_clear(void)
{
    wp_active = 0;
    wp_name[0] = 0;
}

int wallpaper_is_active(void)
{
    return wp_active;
}

const char* wallpaper_get_name(void)
{
    return wp_name;
}

void wallpaper_blit(int x, int y, int w, int h)
{
    int row, col;
    if (!wp_active) return;

    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 640) w = 640 - x;
    if (y + h > 480) h = 480 - y;

    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            fb_put_pixel(x + col, y + row, wp_buf[(y + row) * 640 + (x + col)]);
        }
    }
}