#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

static int clk_win = -1;
static int tick_counter = 0;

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

/* ---------- CMOS RTC Drivers ---------- */
static uint8_t cmos_read(uint8_t reg)
{
    outb(0x70, reg);
    return inb(0x71);
}

static uint8_t bcd_to_bin(uint8_t val)
{
    return ((val / 16) * 10) + (val & 0x0F);
}

static void get_datetime(int *y, int *mo, int *d, int *h, int *m, int *s)
{
    uint8_t reg_b;
    
    /* Wait for the Update In Progress (UIP) bit to clear */
    while (cmos_read(0x0A) & 0x80) { }

    *s  = cmos_read(0x00);
    *m  = cmos_read(0x02);
    *h  = cmos_read(0x04);
    *d  = cmos_read(0x07);
    *mo = cmos_read(0x08);
    *y  = cmos_read(0x09);
    
    reg_b = cmos_read(0x0B);
    
    /* Convert BCD to Binary if necessary */
    if (!(reg_b & 0x04)) {
        *s  = bcd_to_bin(*s);
        *m  = bcd_to_bin(*m);
        *h  = bcd_to_bin(*h);
        *d  = bcd_to_bin(*d);
        *mo = bcd_to_bin(*mo);
        *y  = bcd_to_bin(*y);
    }
    
    /* Handle 12-hour mode if necessary */
    if (!(reg_b & 0x02) && (*h & 0x80)) {
        *h = ((*h & 0x7F) + 12) % 24;
    }
    
    /* Assume 21st Century (2000s) */
    *y += 2000;
}

/* ---------- Widget Painter ---------- */
static void clk_paint(int win, int x, int y, int w, int h)
{
    int yr, mo, d, hr, min, sec;
    char date_str[11]; /* "YYYY-MM-DD\0" */
    char time_str[9];  /* "HH:MM:SS\0" */
    int date_w, date_x, date_y;
    int time_w, time_x, time_y;

    (void)win;

    get_datetime(&yr, &mo, &d, &hr, &min, &sec);

    /* Format Date String */
    date_str[0] = '0' + (yr / 1000);
    date_str[1] = '0' + ((yr / 100) % 10);
    date_str[2] = '0' + ((yr / 10) % 10);
    date_str[3] = '0' + (yr % 10);
    date_str[4] = '-';
    date_str[5] = '0' + (mo / 10);
    date_str[6] = '0' + (mo % 10);
    date_str[7] = '-';
    date_str[8] = '0' + (d / 10);
    date_str[9] = '0' + (d % 10);
    date_str[10] = 0;

    /* Format Time String */
    time_str[0] = '0' + (hr / 10);
    time_str[1] = '0' + (hr % 10);
    time_str[2] = ':';
    time_str[3] = '0' + (min / 10);
    time_str[4] = '0' + (min % 10);
    time_str[5] = ':';
    time_str[6] = '0' + (sec / 10);
    time_str[7] = '0' + (sec % 10);
    time_str[8] = 0;

    /* Sleek black background */
    wm_fill_rect(x, y, w, h, FB_BLACK);
    
    /* Subtle dark grey border */
    wm_fill_rect(x, y, w, 1, FB_DARK_GREY);
    wm_fill_rect(x, y + h - 1, w, 1, FB_DARK_GREY);
    wm_fill_rect(x, y, 1, h, FB_DARK_GREY);
    wm_fill_rect(x + w - 1, y, 1, h, FB_DARK_GREY);

    /* Calculate Date Position (Centered) */
    date_w = 10 * 6; /* 10 characters * 6 pixels */
    date_x = x + (w - date_w) / 2;
    date_y = y + 8;
    
    /* Calculate Time Position (Centered) */
    time_w = 8 * 6;  /* 8 characters * 6 pixels */
    time_x = x + (w - time_w) / 2;
    time_y = y + 22;
    
    /* Render Date in Cyan, Time in Matrix Green */
    wm_draw_text(date_x, date_y, date_str, FB_CYAN);
    wm_draw_text(time_x, time_y, time_str, FB_LIGHT_GREEN);
}

/* ---------- Tick Hook (Updates once per second) ---------- */
void clock_tick(void)
{
    if (wm_window_alive(clk_win)) {
        tick_counter++;
        if (tick_counter >= 100) {
            tick_counter = 0;
            wm_touch(clk_win);
        }
    }
}

/* ---------- Launcher ---------- */
void clock_launch(void)
{
    if (wm_window_alive(clk_win)) {
        wm_focus(clk_win);
        return;
    }
    
    /* Expanded to 120x45 to comfortably fit both strings */
    clk_win = wm_create_window("Clock", 510, 10, 120, 45);
    wm_set_content_handler(clk_win, clk_paint);
    wm_touch(clk_win);
}