#include <api/tapioca/tapioca.h>

static strat_win_t cal_win = STRAT_WIN_INVALID;

static void cal_close_cb(void) {
    cal_win = STRAT_WIN_INVALID;
}

/* ==========================================
 * CMOS RTC READER
 * Reads the hardware Real Time Clock directly
 * from the motherboard's CMOS chip.
 * ========================================== */
static uint8_t cmos_read(uint8_t reg) {
    uint8_t val;
    __asm__ volatile("outb %0, %1" : : "a"(reg), "Nd"((uint16_t)0x70));
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"((uint16_t)0x71));
    return val;
}

static uint8_t bcd_to_bin(uint8_t val) {
    return (val & 0x0F) + ((val >> 4) * 10);
}

static void get_rtc_date(int *year, int *month, int *day) {
    /* Wait for update to complete (Status Register A, bit 7) */
    while (cmos_read(0x0A) & 0x80);
    
    uint8_t y = cmos_read(0x09);
    uint8_t m = cmos_read(0x08);
    uint8_t d = cmos_read(0x07);
    uint8_t regB = cmos_read(0x0B);
    
    /* Convert BCD to binary if the hardware uses BCD mode */
    if (!(regB & 0x04)) { 
        y = bcd_to_bin(y);
        m = bcd_to_bin(m);
        d = bcd_to_bin(d);
    }
    
    *year = 2000 + y; /* Assuming 21st century */
    *month = m;
    *day = d;
}

/* ==========================================
 * DATE MATH
 * ========================================== */

/* Tomohiko Sakamoto's algorithm for Day of Week */
/* Returns 0 = Sunday, 1 = Monday, ..., 6 = Saturday */
static int day_of_week(int y, int m, int d) {
    static int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    y -= m < 3;
    return (y + y/4 - y/100 + y/400 + t[m-1] + d) % 7;
}

static int get_days_in_month(int m, int y) {
    if (m == 2) {
        int leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
        return leap ? 29 : 28;
    }
    if (m == 4 || m == 6 || m == 9 || m == 11) return 30;
    return 31;
}

static const char *month_names[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

/* ==========================================
 * STRATAPIOCA PAINT CALLBACK
 * ========================================== */
static void cal_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    
    int year, month, day;
    get_rtc_date(&year, &month, &day);
    
    int start_day = day_of_week(year, month, 1);
    int days_in_month = get_days_in_month(month, year);
    
    /* 1. Clear the canvas */
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    
    /* 2. Draw Title (Month Year) */
    char title[32];
    const char *mname = month_names[month - 1];
    int ti = 0;
    while (*mname && ti < 20) title[ti++] = *mname++;
    title[ti++] = ' ';
    
    /* Format year manually to avoid heavy sprintf dependencies */
    title[ti++] = '0' + (year / 1000);
    title[ti++] = '0' + ((year / 100) % 10);
    title[ti++] = '0' + ((year / 10) % 10);
    title[ti++] = '0' + (year % 10);
    title[ti] = 0;
    
    strat_gui_draw_text(x + 10, y + 10, title, STRAT_COLOR_BLACK);
    
    /* 3. Draw Days of the Week Header */
    const char *days[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    int start_x = x + 10;
    int start_y = y + 30;
    int cell_w = 30;
    int cell_h = 20;
    
    for (int i = 0; i < 7; i++) {
        strat_gui_draw_text(start_x + (i * cell_w) + 8, start_y, days[i], STRAT_COLOR_DARK_GREY);
    }
    
    /* 4. Draw the Grid */
    int day_num = 1;
    for (int row = 0; row < 6; row++) {
        for (int col = 0; col < 7; col++) {
            int cell_idx = (row * 7) + col;
            if (cell_idx >= start_day && day_num <= days_in_month) {
                int cx = start_x + (col * cell_w);
                int cy = start_y + 15 + (row * cell_h);
                
                char buf[3];
                buf[0] = '0' + (day_num / 10);
                buf[1] = '0' + (day_num % 10);
                if (buf[0] == '0') buf[0] = ' ';
                buf[2] = 0;
                
                /* Highlight "today" */
                if (day_num == day) {
                    strat_gui_fill_rect(cx, cy, cell_w - 2, cell_h - 2, STRAT_COLOR_BLUE);
                    strat_gui_draw_text(cx + 8, cy + 4, buf, STRAT_COLOR_WHITE);
                } else {
                    strat_gui_draw_text(cx + 8, cy + 4, buf, STRAT_COLOR_BLACK);
                }
                day_num++;
            }
        }
    }
}

void calendar_launch(void) {
    if (cal_win != STRAT_WIN_INVALID) {
        strat_gui_focus_window(cal_win);
        return;
    }
    
    cal_win = strat_gui_create_window("StratOS Calendar", 240, 200);
    strat_gui_set_close_handler(cal_win, cal_close_cb);
    strat_gui_set_content_handler(cal_win, cal_paint);
}