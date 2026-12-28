#include <graphics/framebuffer.h>
#include <arch/x86/io.h>
#include <drivers/serial.h>

#define VBE_INFO_ADDR 0x7E00

static volatile uint8_t *lfb = 0;
static uint32_t fb_pitch = 640;
static uint16_t fb_bpp = 8;

/* DYNAMIC VBE MASK ENGINE */
static uint8_t red_size = 5, red_pos = 11;
static uint8_t green_size = 6, green_pos = 5;
static uint8_t blue_size = 5, blue_pos = 0;

/* 16-Bit Shadow Buffer */
static uint16_t sh[FB_WIDTH * FB_HEIGHT]; 

/* ---------- Port I/O ---------- */
void fb_set_palette_entry(uint8_t index, uint8_t r, uint8_t g, uint8_t b) {
    outb(0x3C8, index);
    outb(0x3C9, r & 0x3F);
    outb(0x3C9, g & 0x3F);
    outb(0x3C9, b & 0x3F);
}

static void load_vesa_palette(void) {
    int i, r, g, b;
    static const uint8_t vga16[16][3] = {
        { 0,  0,  0}, { 0,  0, 42}, { 0, 42,  0}, { 0, 42, 42},
        {42,  0,  0}, {42,  0, 42}, {42, 21,  0}, {42, 42, 42},
        {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
        {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63}
    };
    if (fb_bpp != 8) return;
    for (i = 0; i < 16; i++) fb_set_palette_entry(i, vga16[i][0], vga16[i][1], vga16[i][2]);
    for (r = 0; r < 6; r++) for (g = 0; g < 6; g++) for (b = 0; b < 6; b++) {
        i = 16 + (r * 36) + (g * 6) + b;
        fb_set_palette_entry(i, (r * 63) / 5, (g * 63) / 5, (b * 63) / 5);
    }
    for (i = 0; i < 24; i++) {
        uint8_t v = (i * 63) / 23;
        fb_set_palette_entry(232 + i, v, v, v);
    }
}

/* ---------- Init ---------- */
void fb_init(void) {
    uint8_t *vbe_info   = (uint8_t *)VBE_INFO_ADDR;
    uint16_t *pitch_ptr = (uint16_t *)(VBE_INFO_ADDR + 16);
    uint32_t *phys_ptr  = (uint32_t *)(VBE_INFO_ADDR + 40);
    
    fb_pitch = *pitch_ptr;
    fb_bpp   = vbe_info[25]; /* CRITICAL FIX: Read exactly 1 byte for BPP */
    lfb      = (volatile uint8_t *)*phys_ptr;
    
    if (lfb == 0 || fb_pitch == 0) {
        fb_pitch = 640; fb_bpp = 8;
        lfb = (volatile uint8_t *)0xFD000000;
    }

    /* READ THE SILICON MASKS */
    if (fb_bpp == 16 || fb_bpp == 15) {
        red_size   = vbe_info[31]; red_pos    = vbe_info[32];
        green_size = vbe_info[33]; green_pos  = vbe_info[34];
        blue_size  = vbe_info[35]; blue_pos   = vbe_info[36];
        serial_printf("[FB] VBE Masks - R: %d bits @ %d, G: %d bits @ %d, B: %d bits @ %d\n",
            red_size, red_pos, green_size, green_pos, blue_size, blue_pos);
    }

    /* PSE Mapping Fix */
    uint32_t lfb_addr = (uint32_t)lfb;
    uint32_t cr4, pd_addr;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= 0x00000010;
    __asm__ volatile("mov %0, %%cr4" : : "r"(cr4));
    __asm__ volatile("mov %%cr3, %0" : "=r"(pd_addr));
    volatile uint32_t *pd = (volatile uint32_t *)pd_addr;
    pd[lfb_addr >> 22] = (lfb_addr & 0xFFC00000) | 0x83;
    __asm__ volatile("mov %0, %%cr3" : : "r"(pd_addr));

    load_vesa_palette();
    fb_clear(0);
    fb_flush();
}

int fb_get_bpp(void) { return fb_bpp; }
int fb_is_16bit(void) { return (fb_bpp == 16 || fb_bpp == 15); }

/* ==========================================
 * DYNAMIC COLOR PACKER
 * ========================================== */
static inline uint16_t pack_color(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t r_mask = ((uint16_t)r >> (8 - red_size)) << red_pos;
    uint16_t g_mask = ((uint16_t)g >> (8 - green_size)) << green_pos;
    uint16_t b_mask = ((uint16_t)b >> (8 - blue_size)) << blue_pos;
    return r_mask | g_mask | b_mask;
}

static inline uint16_t translate_color(uint32_t c) {
    if (!fb_is_16bit()) return (uint16_t)c;
    uint8_t r, g, b;
    if (c < 256) {
        if (c < 16) {
            static const uint8_t vga16[16][3] = {
                { 0,  0,  0}, { 0,  0, 42}, { 0, 42,  0}, { 0, 42, 42},
                {42,  0,  0}, {42,  0, 42}, {42, 21,  0}, {42, 42, 42},
                {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
                {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63}
            };
            r = (vga16[c][0] * 255) / 63; g = (vga16[c][1] * 255) / 63; b = (vga16[c][2] * 255) / 63;
        } else if (c < 232) {
            int i = c - 16;
            r = ((i / 36) * 255) / 5; g = (((i / 6) % 6) * 255) / 5; b = ((i % 6) * 255) / 5;
        } else {
            int v = ((c - 232) * 255) / 23; r = g = b = v;
        }
    } else {
        r = (c >> 16) & 0xFF;
        g = (c >> 8) & 0xFF;
        b = c & 0xFF;
    }
    return pack_color(r, g, b);
}

/* ---------- Pixel ops ---------- */
void fb_put_pixel(int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) return;
    sh[y * FB_WIDTH + x] = translate_color(color);
}

uint32_t fb_get_pixel(int x, int y) {
    if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) return 0;
    return sh[y * FB_WIDTH + x];
}

void fb_draw_rect(int x, int y, int w, int h, uint32_t color) {
    int x1, y1, yy;
    uint16_t c16 = translate_color(color);
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0 || x >= FB_WIDTH || y >= FB_HEIGHT) return;
    x1 = x + w - 1; y1 = y + h - 1;
    if (x1 >= FB_WIDTH) x1 = FB_WIDTH - 1; if (y1 >= FB_HEIGHT) y1 = FB_HEIGHT - 1;
    for (yy = y; yy <= y1; yy++) {
        uint32_t off = yy * FB_WIDTH + x; uint32_t count = x1 - x + 1;
        uint16_t *dst = &sh[off]; while (count--) *dst++ = c16;
    }
}

void fb_draw_rect_outline(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    fb_draw_rect(x, y, w, 1, color); fb_draw_rect(x, y + h - 1, w, 1, color);
    fb_draw_rect(x, y, 1, h, color); fb_draw_rect(x + w - 1, y, 1, h, color);
}

void fb_clear(uint32_t color) {
    uint32_t i; uint16_t c16 = translate_color(color);
    for (i = 0; i < FB_WIDTH * FB_HEIGHT; i++) sh[i] = c16;
}

void fb_scroll_up(int pixels, uint32_t color) {
    uint32_t delta, i; uint16_t c16 = translate_color(color);
    if (pixels <= 0) return; if (pixels >= FB_HEIGHT) { fb_clear(color); return; }
    delta = pixels * FB_WIDTH;
    for (i = 0; i < (FB_WIDTH * FB_HEIGHT) - delta; i++) sh[i] = sh[i + delta];
    for (i = (FB_WIDTH * FB_HEIGHT) - delta; i < FB_WIDTH * FB_HEIGHT; i++) sh[i] = c16;
}

/* ---------- The Glass ---------- */
void fb_flush_rect(int x, int y, int w, int h) {
    int x1, y1, yy;
    if (w <= 0 || h <= 0) return;
    if (x < 0) x = 0; if (y < 0) y = 0;
    if (x >= FB_WIDTH || y >= FB_HEIGHT) return;
    x1 = x + w - 1; y1 = y + h - 1;
    if (x1 >= FB_WIDTH) x1 = FB_WIDTH - 1; if (y1 >= FB_HEIGHT) y1 = FB_HEIGHT - 1;
    if (x1 < x || y1 < y) return;
    int bytes_per_pixel = (fb_bpp == 16 || fb_bpp == 15) ? 2 : 1;
    for (yy = y; yy <= y1; yy++) {
        uint32_t src_off = yy * FB_WIDTH + x;
        uint32_t dst_off = yy * fb_pitch + (x * bytes_per_pixel);
        uint32_t count = x1 - x + 1;
        const uint16_t *src = &sh[src_off];
        volatile uint8_t *dst = &lfb[dst_off];
        if (bytes_per_pixel == 2) {
            volatile uint16_t *dst16 = (volatile uint16_t *)dst;
            while (count--) *dst16++ = *src++;
        } else {
            while (count--) *dst++ = (uint8_t)(*src++);
        }
    }
}

void fb_flush(void) { fb_flush_rect(0, 0, FB_WIDTH, FB_HEIGHT); }

/* ---------- Alpha Blending ---------- */
static inline uint8_t alpha_blend_channel(uint8_t src, uint8_t dst, uint8_t alpha) {
    return (uint8_t)(((src * alpha) + (dst * (255 - alpha)) + 128) >> 8);
}

void fb_blend_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) {
    if (alpha == 0 || x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) return;
    if (fb_is_16bit()) {
        uint16_t *pixel = &sh[y * FB_WIDTH + x];
        uint16_t dst_pixel = *pixel;
        uint8_t dst_r = ((dst_pixel >> red_pos) & ((1 << red_size) - 1)) << (8 - red_size);
        uint8_t dst_g = ((dst_pixel >> green_pos) & ((1 << green_size) - 1)) << (8 - green_size);
        uint8_t dst_b = ((dst_pixel >> blue_pos) & ((1 << blue_size) - 1)) << (8 - blue_size);
        uint8_t out_r = alpha_blend_channel(r, dst_r, alpha);
        uint8_t out_g = alpha_blend_channel(g, dst_g, alpha);
        uint8_t out_b = alpha_blend_channel(b, dst_b, alpha);
        *pixel = pack_color(out_r, out_g, out_b);
    } else {
        if (alpha > 128) sh[y * FB_WIDTH + x] = 16 + ((r/51)*36) + ((g/51)*6) + (b/51);
    }
}