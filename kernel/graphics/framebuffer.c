#include <graphics/framebuffer.h>

#define VBE_INFO_ADDR 0x7E00

static volatile uint8_t *lfb = 0;
static uint32_t fb_pitch = 640;

/* RAM shadow buffer for fast reads and WM damage tracking */
static uint8_t sh[FB_WIDTH * FB_HEIGHT];

/* ---------- Port I/O (For VGA DAC Palette) ---------- */
static void outb(uint16_t port, uint8_t val)
{
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

void fb_set_palette_entry(uint8_t index, uint8_t r, uint8_t g, uint8_t b)
{
    outb(0x3C8, index);
    outb(0x3C9, r & 0x3F);
    outb(0x3C9, g & 0x3F);
    outb(0x3C9, b & 0x3F);
}

static void load_vesa_palette(void)
{
    int i, r, g, b;
    static const uint8_t vga16[16][3] = {
        { 0,  0,  0}, { 0,  0, 42}, { 0, 42,  0}, { 0, 42, 42},
        {42,  0,  0}, {42,  0, 42}, {42, 21,  0}, {42, 42, 42},
        {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
        {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63}
    };

    for (i = 0; i < 16; i++) {
        fb_set_palette_entry(i, vga16[i][0], vga16[i][1], vga16[i][2]);
    }

    for (r = 0; r < 6; r++) {
        for (g = 0; g < 6; g++) {
            for (b = 0; b < 6; b++) {
                i = 16 + (r * 36) + (g * 6) + b;
                fb_set_palette_entry(i, (r * 63) / 5, (g * 63) / 5, (b * 63) / 5);
            }
        }
    }

    for (i = 0; i < 24; i++) {
        uint8_t v = (i * 63) / 23;
        fb_set_palette_entry(232 + i, v, v, v);
    }
}

/* ---------- Init ---------- */
void fb_init(void)
{
    uint16_t *pitch_ptr = (uint16_t *)(VBE_INFO_ADDR + 16);
    uint32_t *phys_ptr = (uint32_t *)(VBE_INFO_ADDR + 40);
    
    fb_pitch = *pitch_ptr;
    lfb = (volatile uint8_t *)*phys_ptr;

    if (lfb == 0 || fb_pitch == 0) {
        fb_pitch = 640;
        lfb = (volatile uint8_t *)0xFD000000; /* QEMU default */
    }

    /* ==========================================
     * THE VMWARE / 86BOX LFB MAPPING FIX
     * Maps the 4MB chunk containing the VESA LFB
     * using PSE (Page Size Extension) to prevent
     * a Triple Fault when drawing to high memory.
     * ========================================== */
    uint32_t lfb_addr = (uint32_t)lfb;
    uint32_t cr4, pd_addr;
    
    /* 1. Enable PSE in CR4 */
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= 0x00000010; 
    __asm__ volatile("mov %0, %%cr4" : : "r"(cr4));

    /* 2. Get Page Directory physical address */
    __asm__ volatile("mov %%cr3, %0" : "=r"(pd_addr));
    
    /* 3. Map the 4MB page: Present (1) + Writable (2) + PSE (0x80) = 0x83 */
    volatile uint32_t *pd = (volatile uint32_t *)pd_addr;
    uint32_t pde_index = lfb_addr >> 22;
    pd[pde_index] = (lfb_addr & 0xFFC00000) | 0x83;

    /* 4. Flush TLB to apply mapping */
    __asm__ volatile("mov %0, %%cr3" : : "r"(pd_addr));

    load_vesa_palette();
    fb_clear(0);
    fb_flush();
}

/* ---------- Pixel ops ---------- */
void fb_put_pixel(int x, int y, uint8_t color)
{
    if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) return;
    sh[y * FB_WIDTH + x] = color;
}

uint8_t fb_get_pixel(int x, int y)
{
    if (x < 0 || y < 0 || x >= FB_WIDTH || y >= FB_HEIGHT) return 0;
    return sh[y * FB_WIDTH + x];
}

void fb_draw_rect(int x, int y, int w, int h, uint8_t color)
{
    int x1, y1, yy;
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0) return;
    if (x >= FB_WIDTH || y >= FB_HEIGHT) return;
    x1 = x + w - 1;
    y1 = y + h - 1;
    if (x1 >= FB_WIDTH) x1 = FB_WIDTH - 1;
    if (y1 >= FB_HEIGHT) y1 = FB_HEIGHT - 1;

    for (yy = y; yy <= y1; yy++) {
        uint32_t off = yy * FB_WIDTH + x;
        uint32_t count = x1 - x + 1;
        uint8_t *dst = &sh[off];
        while (count--) {
            *dst++ = color;
        }
    }
}

void fb_draw_rect_outline(int x, int y, int w, int h, uint8_t color)
{
    if (w <= 0 || h <= 0) return;
    fb_draw_rect(x, y, w, 1, color);
    fb_draw_rect(x, y + h - 1, w, 1, color);
    fb_draw_rect(x, y, 1, h, color);
    fb_draw_rect(x + w - 1, y, 1, h, color);
}

void fb_clear(uint8_t color)
{
    uint32_t i;
    for (i = 0; i < FB_WIDTH * FB_HEIGHT; i++) {
        sh[i] = color;
    }
}

void fb_scroll_up(int pixels, uint8_t color)
{
    uint32_t delta;
    uint32_t i;
    if (pixels <= 0) return;
    if (pixels >= FB_HEIGHT) {
        fb_clear(color);
        return;
    }
    delta = pixels * FB_WIDTH;
    for (i = 0; i < (FB_WIDTH * FB_HEIGHT) - delta; i++) {
        sh[i] = sh[i + delta];
    }
    for (i = (FB_WIDTH * FB_HEIGHT) - delta; i < FB_WIDTH * FB_HEIGHT; i++) {
        sh[i] = color;
    }
}

/* ---------- The Glass (Flush to LFB) ---------- */
void fb_flush_rect(int x, int y, int w, int h)
{
    int x1, y1, yy;
    if (w <= 0 || h <= 0) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= FB_WIDTH || y >= FB_HEIGHT) return;
    x1 = x + w - 1;
    y1 = y + h - 1;
    if (x1 >= FB_WIDTH) x1 = FB_WIDTH - 1;
    if (y1 >= FB_HEIGHT) y1 = FB_HEIGHT - 1;
    if (x1 < x || y1 < y) return;

    for (yy = y; yy <= y1; yy++) {
        uint32_t src_off = yy * FB_WIDTH + x;
        uint32_t dst_off = yy * fb_pitch + x;
        uint32_t count = x1 - x + 1;

        const uint8_t *src = &sh[src_off];
        volatile uint8_t *dst = &lfb[dst_off];
        while (count--) {
            *dst++ = *src++;
        }
    }
}

void fb_flush(void)
{
    fb_flush_rect(0, 0, FB_WIDTH, FB_HEIGHT);
}