#include <types.h>
#include <arch/x86/io.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>

static int cal_win = -1;
static void cal_close_cb(void) { cal_win = -1; }

/* ==========================================
 * BARE-METAL CMOS RTC READER
 * ========================================== */
static uint8_t read_cmos(uint8_t reg) {
    outb(0x70, reg);
    return inb(0x71);
}

static uint8_t bcd_to_bin(uint8_t val) {
    return (val & 0x0F) + ((val >> 4) * 10);
}

static void get_current_date(int *y, int *m, int *d) {
    /* Read Status Register B to check BCD mode */
    outb(0x70, 0x0B);
    uint8_t regB = inb(0x71);
    uint8_t use_bcd = !(regB & 0x04);

    uint8_t cmos_y = read_cmos(0x09);
    uint8_t cmos_m = read_cmos(0x08);
    uint8_t cmos_d = read_cmos(0x07);

    *y = use_bcd ? bcd_to_bin(cmos_y) : cmos_y;
    *m = use_bcd ? bcd_to_bin(cmos_m) : cmos_m;
    *d = use_bcd ? bcd_to_bin(cmos_d) : cmos_d;
    
    /* Assume 21st century if year < 80, else 20th (handles 1980-2079) */
    *y += (*y < 80) ? 2000 : 1900;
}

/* ==========================================
 * CALENDAR MATH (Sakamoto's Algorithm)
 * Returns 0 = Sunday, 1 = Monday ... 6 = Saturday
 * ========================================== */
static int day_of_week(int y, int m, int d) {
    static int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    y -= m < 3;
    return (y + y/4 - y/100 + y/400 + t[m-1] + d) % 7;
}

static int days_in_month(int m, int y) {
    if (m == 2) return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 29 : 28;
    if (m == 4 || m == 6 || m == 9 || m == 11) return 30;
    return 31;
}

/* ==========================================
 * UI PAINTING
 * ========================================== */
static void cal_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    int cur_y, cur_m, cur_d;
    get_current_date(&cur_y, &cur_m, &cur_d);
    int first_dow = day_of_week(cur_y, cur_m, 1);
    int total_days = days_in_month(cur_m, cur_y);

    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    /* Month & Year Header */
    char header[32];
    const char *months[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
    int p = 0, i;
    const char *ms = months[cur_m - 1];
    while (*ms && p < 20) header[p++] = *ms++;
    header[p++] = ' ';
    int y_tmp = cur_y;
    char y_buf[8]; int yi = 0;
    if (y_tmp == 0) y_buf[yi++] = '0';
    while (y_tmp) { y_buf[yi++] = '0' + (y_tmp % 10); y_tmp /= 10; }
    while (yi > 0) header[p++] = y_buf[--yi];
    header[p] = 0;
    
    int header_w = font_string_width(header, font_get_default());
    wm_draw_text(x + (w - header_w) / 2, y + 8, header, FB_BLUE);

    /* Grid Metrics */
    int start_x = 12;
    int start_y = 52;
    int cell_w = 22;
    int cell_h = 16;

    /* Days of the Week Header (Individually Centered) */
    const char *dow_names[7] = {"S", "M", "T", "W", "T", "F", "S"};
    for (i = 0; i < 7; i++) {
        int hdr_w = font_string_width(dow_names[i], font_get_default());
        int hdr_x = x + start_x + (i * cell_w) + (cell_w - hdr_w) / 2;
        wm_draw_text(hdr_x, y + 28, dow_names[i], FB_DARK_GREY);
    }
    
    /* Separator Line */
    wm_fill_rect(x + 8, y + 42, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, y + 43, w - 16, 1, FB_WHITE);

    /* The Grid */
    int day_num = 1;
    for (int row = 0; row < 6; row++) {
        for (int col = 0; col < 7; col++) {
            int cell_idx = (row * 7) + col;
            if (cell_idx >= first_dow && day_num <= total_days) {
                int cx = x + start_x + (col * cell_w);
                int cy = y + start_y + (row * cell_h);
                
                /* Build the day string without leading spaces */
                char day_str[4];
                p = 0;
                if (day_num >= 10) day_str[p++] = '0' + (day_num / 10);
                day_str[p++] = '0' + (day_num % 10);
                day_str[p] = 0;
                
                /* Mathematically center the text in the 22px column */
                int text_w = font_string_width(day_str, font_get_default());
                int text_x = cx + (cell_w - text_w) / 2;
                
                /* Highlight today (bounded perfectly inside the cell) */
                if (day_num == cur_d) {
                    wm_fill_rect(cx + 2, cy, 18, 14, FB_BLUE);
                }
                
                uint8_t col_text = (day_num == cur_d) ? FB_WHITE : FB_BLACK;
                /* +4 vertically centers the 7px font inside the 14px highlight box */
                wm_draw_text(text_x, cy + 4, day_str, col_text); 
                
                day_num++;
            }
        }
    }
}

/* ==========================================
 * LAUNCHER
 * ========================================== */
void calendar_launch(void) {
    if (wm_window_alive(cal_win)) {
        wm_focus(cal_win);
        return;
    }
    cal_win = wm_create_window("Calendar", FB_WIDTH - 180, FB_HEIGHT - 180, 170, 160);
    wm_set_close_handler(cal_win, cal_close_cb);
    wm_set_content_handler(cal_win, cal_paint);
    wm_set_chrome(cal_win, 1, 0); /* Title bar, no resize grip */
}