#include <api/tapioca/tapioca_icon.h>
#include <fs/vfs.h>
#include <fs/pen.h>
#include <lib/libstrat.h>
#include <graphics/framebuffer.h>

/* ==========================================
 * LRU CACHE STRUCTURES
 * ========================================== */
#define ICON_CACHE_SIZE 32
#define ICON_MAX_DIM    32
#define ICON_MAX_PIXELS (ICON_MAX_DIM * ICON_MAX_DIM * 4) 

typedef struct {
    int active;
    char path[64];
    uint32_t last_used;
    int width;
    int height;
    uint8_t pixels[ICON_MAX_PIXELS]; /* RGBA Format */
} tapioca_icon_slot_t;

static tapioca_icon_slot_t g_icon_cache[ICON_CACHE_SIZE];
static uint32_t g_icon_tick = 0; 

/* ==========================================
 * INITIALIZATION
 * ========================================== */
void tapioca_icon_init(void) {
    for (int i = 0; i < ICON_CACHE_SIZE; i++) {
        g_icon_cache[i].active = 0;
        g_icon_cache[i].path[0] = 0;
        g_icon_cache[i].last_used = 0;
        g_icon_cache[i].width = 0;
        g_icon_cache[i].height = 0;
    }
    g_icon_tick = 0;
}

/* ==========================================
 * INTERNAL LRU HELPERS
 * ========================================== */
static int find_in_cache(const char *path) {
    for (int i = 0; i < ICON_CACHE_SIZE; i++) {
        if (g_icon_cache[i].active && strat_strcmp(g_icon_cache[i].path, path) == 0) {
            return i;
        }
    }
    return -1;
}

static int find_free_slot(void) {
    for (int i = 0; i < ICON_CACHE_SIZE; i++) {
        if (!g_icon_cache[i].active) return i;
    }
    return -1;
}

static int evict_lru_slot(void) {
    int oldest_idx = -1;
    uint32_t oldest_tick = 0xFFFFFFFF;
    for (int i = 0; i < ICON_CACHE_SIZE; i++) {
        if (g_icon_cache[i].active && g_icon_cache[i].last_used < oldest_tick) {
            oldest_tick = g_icon_cache[i].last_used;
            oldest_idx = i;
        }
    }
    if (oldest_idx >= 0) {
        g_icon_cache[oldest_idx].active = 0;
        g_icon_cache[oldest_idx].path[0] = 0;
    }
    return oldest_idx;
}

/* ==========================================
 * LITTLE-ENDIAN READERS
 * ========================================== */
static inline uint16_t read_u16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static inline uint32_t read_u32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24); }

/* ==========================================
 * DECODER 1: RAW BMP (Legacy Fallback)
 * ========================================== */
static int decode_bmp_24(const uint8_t *data, int size, int *out_w, int *out_h, uint8_t *out_pixels) {
    if (size < 54) return -1;
    if (data[0] != 'B' || data[1] != 'M') return -1;
    
    int32_t w = read_u32(&data[18]);
    int32_t h = (int32_t)read_u32(&data[22]);
    int bpp = read_u16(&data[28]);
    
    int abs_h = (h < 0) ? -h : h;
    int top_down = (h < 0) ? 1 : 0;
    
    if (w > ICON_MAX_DIM || abs_h > ICON_MAX_DIM || w <= 0 || abs_h <= 0 || bpp != 24) return -1; 

    int data_offset = read_u32(&data[10]);
    int row_size = ((w * 3 + 3) & ~3); 

    for (int i = 0; i < ICON_MAX_PIXELS; i++) out_pixels[i] = 0;

    for (int y = 0; y < abs_h; y++) {
        int src_y = top_down ? y : (abs_h - 1) - y; 
        const uint8_t *row = &data[data_offset + src_y * row_size];
        
        for (int x = 0; x < w; x++) {
            uint8_t b = row[x * 3 + 0];
            uint8_t g = row[x * 3 + 1];
            uint8_t r = row[x * 3 + 2];

            int dst_idx = (y * ICON_MAX_DIM + x) * 4; 
            
            /* Win9x Magenta Transparency Trap */
            if (r == 255 && g == 0 && b == 255) {
                out_pixels[dst_idx + 3] = 0; /* Alpha = 0 */
            } else {
                out_pixels[dst_idx + 0] = r;
                out_pixels[dst_idx + 1] = g;
                out_pixels[dst_idx + 2] = b;
                out_pixels[dst_idx + 3] = 255; /* Alpha = 255 */
            }
        }
    }
    *out_w = w; *out_h = abs_h;
    return 0;
}

/* ==========================================
 * DECODER 2: ICO CONTAINER (The New Standard)
 * ========================================== */
static int decode_ico(const uint8_t *data, int size, int *out_w, int *out_h, uint8_t *out_pixels) {
    if (size < 6) return -1;
    uint16_t reserved = read_u16(&data[0]);
    uint16_t type     = read_u16(&data[2]);
    uint16_t count    = read_u16(&data[4]);

    if (reserved != 0 || type != 1 || count == 0) return -1;

    /* 1. Find the best image entry (Prefer 32x32, then 16x16, then highest color) */
    int best_idx = -1;
    int best_score = -1;
    
    for (int i = 0; i < count; i++) {
        int offset = 6 + (i * 16);
        if (offset + 16 > size) break;
        
        int w = data[offset + 0]; if (w == 0) w = 256;
        int h = data[offset + 1]; if (h == 0) h = 256;
        int bpp = read_u16(&data[offset + 6]);
        
        int score = 0;
        if (w == 32 && h == 32) score += 1000;
        else if (w == 16 && h == 16) score += 500;
        else if (w <= 32 && h <= 32) score += 100; /* Accept smaller, reject larger */
        else continue; /* Skip icons > 32x32 for now */
        
        score += bpp; /* Prefer higher color depth */
        
        if (score > best_score) {
            best_score = score;
            best_idx = i;
        }
    }

    if (best_idx < 0) return -1;

    /* 2. Parse the selected entry */
    int entry_off = 6 + (best_idx * 16);
    uint32_t img_size = read_u32(&data[entry_off + 8]);
    uint32_t img_off  = read_u32(&data[entry_off + 12]);
    
    if (img_off + img_size > (uint32_t)size) return -1;
    
    const uint8_t *img_data = data + img_off;
    uint32_t header_size = read_u32(img_data);
    if (header_size != 40) return -1; /* Must be BITMAPINFOHEADER */

    int w = read_u32(img_data + 4);
    int h_raw = read_u32(img_data + 8);
    int h = h_raw / 2; /* ICO height includes AND mask */
    int bpp = read_u16(img_data + 14);
    
    if (w > 32 || h > 32 || w <= 0 || h <= 0) return -1;

    /* 3. Decode Pixels (XOR Mask) */
    int row_size_xor = ((w * bpp + 31) / 32) * 4;
    int row_size_and = ((w + 31) / 32) * 4;
    
    const uint8_t *xor_mask = img_data + 40;
    const uint8_t *and_mask = xor_mask + (h * row_size_xor);
    
    /* Clear buffer to transparent */
    for (int i = 0; i < ICON_MAX_PIXELS; i++) out_pixels[i] = 0;

    for (int y = 0; y < h; y++) {
        int src_y = (h - 1) - y; /* BMPs are bottom-up */
        const uint8_t *row_xor = xor_mask + (src_y * row_size_xor);
        const uint8_t *row_and = and_mask + (src_y * row_size_and);
        
        for (int x = 0; x < w; x++) {
            int dst_idx = (y * ICON_MAX_DIM + x) * 4; 
            uint8_t r = 0, g = 0, b = 0, a = 255;
            
            if (bpp == 32) {
                b = row_xor[x * 4 + 0];
                g = row_xor[x * 4 + 1];
                r = row_xor[x * 4 + 2];
                a = row_xor[x * 4 + 3];
                /* Fallback: If 32-bit icon has 0 alpha, check AND mask just in case */
                if (a == 0) {
                    int bit_idx = 7 - (x % 8);
                    int mask_byte = row_and[x / 8];
                    if ((mask_byte >> bit_idx) & 1) a = 0; else a = 255;
                }
            } 
            else if (bpp == 24) {
                b = row_xor[x * 3 + 0];
                g = row_xor[x * 3 + 1];
                r = row_xor[x * 3 + 2];
                /* 24-bit relies entirely on AND mask for transparency */
                int bit_idx = 7 - (x % 8);
                int mask_byte = row_and[x / 8];
                if ((mask_byte >> bit_idx) & 1) a = 0; else a = 255;
            }
            else if (bpp == 8) {
                /* Palette support (Simplified: treat as grayscale for now or skip) */
                /* For this sprint, we focus on 24/32 bit high-color ICOs */
                a = 0; 
            }

            out_pixels[dst_idx + 0] = r;
            out_pixels[dst_idx + 1] = g;
            out_pixels[dst_idx + 2] = b;
            out_pixels[dst_idx + 3] = a;
        }
    }
    
    *out_w = w;
    *out_h = h;
    return 0;
}

/* ==========================================
 * PUBLIC API: LOAD
 * ========================================== */
int tapioca_icon_load(const char *path) {
    if (!path || !path[0]) return TAPIOCA_ICON_INVALID;
    
    int idx = find_in_cache(path);
    if (idx >= 0) {
        g_icon_cache[idx].last_used = ++g_icon_tick;
        return idx;
    }
    
    idx = find_free_slot();
    if (idx < 0) idx = evict_lru_slot();
    if (idx < 0) return TAPIOCA_ICON_INVALID; 
    
    static uint8_t file_buf[8192]; /* Increased for ICO headers */
    int n = pen_read_file(path, file_buf, sizeof(file_buf));
    
    /* VFS Slash Fallback */
    if (n <= 0) {
        const char *slash = 0;
        const char *p = path;
        while (*p) { if (*p == '/' || *p == '\\') slash = p; p++; }
        if (slash) {
            char dir[64];
            int dirlen = slash - path;
            if (dirlen > 63) dirlen = 63;
            for (int i = 0; i < dirlen; i++) dir[i] = path[i];
            dir[dirlen] = 0;
            
            char old_cwd[64];
            pen_get_cwd(old_cwd, 64);
            pen_chdir(dir);
            n = pen_read_file(slash + 1, file_buf, sizeof(file_buf));
            pen_chdir(old_cwd);
        }
    }
    
    if (n <= 0) return TAPIOCA_ICON_INVALID;

    int w = 0, h = 0;
    int success = -1;

    /* SNIFFER: Check Magic Bytes */
    if (n >= 6 && file_buf[0] == 0 && file_buf[1] == 0 && file_buf[2] == 1 && file_buf[3] == 0) {
        /* Valid ICO Header */
        success = decode_ico(file_buf, n, &w, &h, g_icon_cache[idx].pixels);
    } 
    else if (n >= 2 && file_buf[0] == 'B' && file_buf[1] == 'M') {
        /* Valid BMP Header */
        success = decode_bmp_24(file_buf, n, &w, &h, g_icon_cache[idx].pixels);
    }

    if (success != 0) return TAPIOCA_ICON_INVALID;

    g_icon_cache[idx].active = 1;
    strat_strncpy(g_icon_cache[idx].path, path, 64);
    g_icon_cache[idx].last_used = ++g_icon_tick;
    g_icon_cache[idx].width = w;
    g_icon_cache[idx].height = h;
    
    return idx;
}

void tapioca_icon_unload(int id) {
    if (id >= 0 && id < ICON_CACHE_SIZE) {
        g_icon_cache[id].active = 0;
        g_icon_cache[id].path[0] = 0;
    }
}

/* ==========================================
 * PUBLIC API: DRAW
 * ========================================== */
void tapioca_icon_draw(int id, int x, int y) {
    if (id < 0 || id >= ICON_CACHE_SIZE || !g_icon_cache[id].active) return;
    
    g_icon_cache[id].last_used = ++g_icon_tick;
    
    int w = g_icon_cache[id].width;
    int h = g_icon_cache[id].height;
    uint8_t *pixels = g_icon_cache[id].pixels;

    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            int idx = (row * ICON_MAX_DIM + col) * 4;
            uint8_t r = pixels[idx + 0];
            uint8_t g = pixels[idx + 1];
            uint8_t b = pixels[idx + 2];
            uint8_t a = pixels[idx + 3];

            if (a > 0) {
                if (a == 255) {
                    uint32_t col32 = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
                    fb_put_pixel(x + col, y + row, col32);
                } else {
                    fb_blend_pixel(x + col, y + row, r, g, b, a);
                }
            }
        }
    }
}

int tapioca_icon_get_width(int id) {
    if (id < 0 || id >= ICON_CACHE_SIZE || !g_icon_cache[id].active) return 0;
    return g_icon_cache[id].width;
}

int tapioca_icon_get_height(int id) {
    if (id < 0 || id >= ICON_CACHE_SIZE || !g_icon_cache[id].active) return 0;
    return g_icon_cache[id].height;
}