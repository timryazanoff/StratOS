#include <drivers/mouse.h>
#include <arch/x86/pic.h>
#include <graphics/framebuffer.h>
#include <hal/input.h>

/* From mouse_entry.asm */
extern void mouse_entry(void);

/* ---------- Port I/O ---------- */
static uint8_t inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static void outb(uint16_t port, uint8_t val)
{
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* ---------- 8042 etiquette ---------- */
static void kbc_wait_input(void)
{
    volatile int t = 100000;
    while ((inb(0x64) & 0x02) && t--) { }
}

static void kbc_wait_output(void)
{
    volatile int t = 100000;
    while (!(inb(0x64) & 0x01) && t--) { }
}

static void kbc_cmd(uint8_t cmd)
{
    kbc_wait_input();
    outb(0x64, cmd);
}

static void kbc_data(uint8_t val)
{
    kbc_wait_input();
    outb(0x60, val);
}

static uint8_t kbc_read(void)
{
    kbc_wait_output();
    return inb(0x60);
}

static void mouse_cmd(uint8_t val)
{
    kbc_cmd(0xD4);
    kbc_data(val);
}

/* ---------- Cursor sprites: 10x10, four hands ---------- */
#define CUR_W 10
#define CUR_H 10

static const char *cursor_maps[4][CUR_H] = {
    {   /* ARROW */
        "B.........", "BB........", "BWB.......", "BWWB......", "BWWWB.....",
        "BWWWWB....", "BWWWWWB...", "BWWWWWWB..", "BWWWWWWWB.", "BWWWWWWWWB"
    },
    {   /* CROSS */
        "....BB....", "....BB....", "....BB....", "....BB....", "BBBBBBBBBB",
        "BBBBBBBBBB", "....BB....", "....BB....", "....BB....", "....BB...."
    },
    {   /* HAND */
        "....B.....", "...WB.....", "...WB.....", "...WB.....", ".BBWBBB...",
        ".BWWWWB...", ".BWWWWB...", "..BWWB....", "..BWWB....", "...BB....."
    },
    {   /* IBEAM */
        ".BBBBBB...", "...BB.....", "...BB.....", "...BB.....", "...BB.....",
        "...BB.....", "...BB.....", "...BB.....", "...BB.....", ".BBBBBB..."
    }
};

static int cur_kind = MOUSE_ARROW;
static int cur_x = 0, cur_y = 0, cur_saved = 0;
static uint8_t bg_buf[CUR_W * CUR_H];

static volatile int mouse_x = 320;
static volatile int mouse_y = 240;
static volatile int mouse_buttons = 0;
static volatile int mouse_dirty = 0;
static volatile int mouse_wheel_delta = 0;
static int mouse_has_wheel = 0;
static int mouse_packet_size = 3;

/* ---------- Blit-and-restore ---------- */
static void cursor_restore(void)
{
    int i;
    if (!cur_saved) return;
    for (i = 0; i < CUR_W * CUR_H; i++) {
        fb_put_pixel(cur_x + (i % CUR_W), cur_y + (i / CUR_W), bg_buf[i]);
    }
    cur_saved = 0;
}

static void cursor_draw(int x, int y)
{
    int r, c;
    uint8_t fill = (mouse_buttons & 1) ? FB_YELLOW : FB_WHITE;
    const char *const *map = cursor_maps[cur_kind];
    
    for (r = 0; r < CUR_H; r++) {
        for (c = 0; c < CUR_W; c++) {
            bg_buf[r * CUR_W + c] = fb_get_pixel(x + c, y + r);
        }
    }
    cur_saved = 1;
    
    for (r = 0; r < CUR_H; r++) {
        for (c = 0; c < CUR_W; c++) {
            char p = map[r][c];
            if (p == 'B') fb_put_pixel(x + c, y + r, FB_BLACK);
            else if (p == 'W') fb_put_pixel(x + c, y + r, fill);
        }
    }
    cur_x = x;
    cur_y = y;
}

static void cursor_flush_union(int oldx, int oldy)
{
    int x0 = (oldx < cur_x) ? oldx : cur_x;
    int y0 = (oldy < cur_y) ? oldy : cur_y;
    int x1 = ((oldx > cur_x) ? oldx : cur_x) + CUR_W;
    int y1 = ((oldy > cur_y) ? oldy : cur_y) + CUR_H;
    fb_flush_rect(x0, y0, x1 - x0, y1 - y0);
}

void mouse_set_cursor(int kind)
{
    int oldx, oldy;
    if (kind == cur_kind || kind < 0 || kind > 3) return;
    oldx = cur_x;
    oldy = cur_y;
    mouse_hide();
    cur_kind = kind;
    cursor_draw(mouse_x, mouse_y);
    cursor_flush_union(oldx, oldy);
}

/* ---------- Packet decoding (runs in IRQ context) ---------- */
static uint8_t packet[4];
static uint8_t cycle = 0;

static void mouse_decode_byte(uint8_t b)
{
    int dx, dy, dz;
    packet[cycle] = b;
    cycle++;
    
    if (cycle == 1 && !(packet[0] & 0x08)) {
        cycle = 0;
        return;
    }
    
    if (cycle == mouse_packet_size) {
        cycle = 0;
        dx = packet[1];
        dy = packet[2];
        if (packet[0] & 0x10) dx -= 256;
        if (packet[0] & 0x20) dy -= 256;
        dz = 0;
        
        if (mouse_has_wheel) {
            int8_t z = packet[3] & 0x0F;
            if (z & 0x08) z -= 16; /* Sign extend 4-bit Z */
            dz = z;
        }
        
        if (!(packet[0] & 0xC0)) {
            mouse_x += dx;
            mouse_y -= dy;
            if (mouse_x < 0) mouse_x = 0;
            if (mouse_x > FB_WIDTH - 1) mouse_x = FB_WIDTH - 1;
            if (mouse_y < 0) mouse_y = 0;
            if (mouse_y > FB_HEIGHT - 1) mouse_y = FB_HEIGHT - 1;
            mouse_buttons = packet[0] & 0x07;
            if (dz != 0) mouse_wheel_delta += dz;
            mouse_dirty = 1;

            /* ==========================================
             * INPUT HAL BRIDGE
             * Push mouse state to the unified event bus
             * ========================================== */
            input_event_t hal_ev;
            hal_ev.type = INPUT_EVENT_MOUSE_MOVE;
            hal_ev.data.mouse.x = mouse_x;
            hal_ev.data.mouse.y = mouse_y;
            hal_ev.data.mouse.buttons = mouse_buttons;
            hal_input_push_event(&hal_ev);

            if (dz != 0) {
                hal_ev.type = INPUT_EVENT_MOUSE_WHEEL;
                hal_ev.data.wheel.delta = dz;
                hal_input_push_event(&hal_ev);
            }
        }
    }
}

/* ---------- IRQ12 callback ---------- */
void mouse_callback(void)
{
    uint8_t status = inb(0x64);
    if (!(status & 0x01)) return;
    mouse_decode_byte(inb(0x60));
}

/* ---------- IDT gate installation ---------- */
typedef struct {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) idt_ptr_t;

typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  type_attr;
    uint16_t offset_high;
} __attribute__((packed)) idt_gate_t;

/* ---------- Init ---------- */
void mouse_init(void)
{
    idt_ptr_t idtr;
    idt_gate_t *gate;
    uint8_t id;
    
    kbc_cmd(0xA8);
    kbc_cmd(0x20);
    uint8_t cmd = kbc_read();
    cmd |= 0x02;
    kbc_cmd(0x60);
    kbc_data(cmd);
    
    mouse_cmd(0xF6); kbc_wait_output(); (void)kbc_read();
    mouse_cmd(0xF4); kbc_wait_output(); (void)kbc_read();
    
    /* Intellimouse Wheel Handshake (200-100-80) */
    mouse_cmd(0xF3); kbc_wait_output(); (void)kbc_read();
    mouse_cmd(200);  kbc_wait_output(); (void)kbc_read();
    mouse_cmd(0xF3); kbc_wait_output(); (void)kbc_read();
    mouse_cmd(100);  kbc_wait_output(); (void)kbc_read();
    mouse_cmd(0xF3); kbc_wait_output(); (void)kbc_read();
    mouse_cmd(80);   kbc_wait_output(); (void)kbc_read();
    
    mouse_cmd(0xF2); kbc_wait_output();
    id = kbc_read();
    if (id == 3 || id == 4) {
        mouse_has_wheel = 1;
        mouse_packet_size = 4;
    }
    
    __asm__ volatile("sidt %0" : "=m"(idtr));
    gate = (idt_gate_t *)idtr.base + 0x2C;
    
    gate->offset_low  = (uint16_t)((uint32_t)mouse_entry & 0xFFFF);
    gate->selector    = 0x08;
    gate->zero        = 0;
    gate->type_attr   = 0x8E;
    gate->offset_high = (uint16_t)(((uint32_t)mouse_entry >> 16) & 0xFFFF);
    
    pic_unmask(12);
    
    cur_kind = MOUSE_ARROW;
    mouse_x = FB_WIDTH / 2;
    mouse_y = FB_HEIGHT / 2;
    cursor_draw(mouse_x, mouse_y);
}

/* ---------- Poll from the main loop ---------- */
int mouse_poll(int *x, int *y, int *buttons)
{
    int mx, my, mb;
    int oldx, oldy;
    
    if (!mouse_dirty) return 0;
    
    __asm__ volatile("cli");
    mx = mouse_x;
    my = mouse_y;
    mb = mouse_buttons;
    mouse_dirty = 0;
    __asm__ volatile("sti");
    
    oldx = cur_x;
    oldy = cur_y;
    cursor_restore();
    cursor_draw(mx, my);
    cursor_flush_union(oldx, oldy);
    
    if (x) *x = mx;
    if (y) *y = my;
    if (buttons) *buttons = mb;
    return 1;
}

int mouse_get_wheel(void)
{
    int dz;
    __asm__ volatile("cli");
    dz = mouse_wheel_delta;
    mouse_wheel_delta = 0;
    __asm__ volatile("sti");
    return dz;
}

void mouse_hide(void)
{
    cursor_restore();
}

void mouse_show(void)
{
    cursor_draw(mouse_x, mouse_y);
}