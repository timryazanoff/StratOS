#include <api/tapioca/tapioca.h>
#include <api/tapioca/tapioca_time.h>
#include "clock.h"

static strat_win_t clk_win = STRAT_WIN_INVALID;
static int last_sec = -1;

static void clk_close_cb(void) { clk_win = STRAT_WIN_INVALID; }

static void clk_paint(int win, int x, int y, int w, int h) {
    (void)win;
    strat_time_t t;
    strat_time_get(&t);
    
    /* Background */
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    
    /* 1. Time Display Panel (Inset Bevel) */
    strat_gui_fill_rect(x + 10, y + 10, w - 20, 40, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(x + 10, y + 10, w - 20, 1, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(x + 10, y + 10, 1, 40, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(x + 10, y + 49, w - 20, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(x + w - 11, y + 10, 1, 40, STRAT_COLOR_WHITE);
    
    /* Format HH:MM:SS */
    char time_str[16];
    int p = 0;
    time_str[p++] = '0' + (t.hour / 10);
    time_str[p++] = '0' + (t.hour % 10);
    time_str[p++] = ':';
    time_str[p++] = '0' + (t.minute / 10);
    time_str[p++] = '0' + (t.minute % 10);
    time_str[p++] = ':';
    time_str[p++] = '0' + (t.second / 10);
    time_str[p++] = '0' + (t.second % 10);
    time_str[p++] = 0;
    
    strat_gui_draw_text(x + (w / 2) - 24, y + 24, time_str, STRAT_COLOR_BLUE);
    
    /* 2. Date Display */
    char date_str[16];
    p = 0;
    int yr = t.year;
    date_str[p++] = '0' + (yr / 1000); yr %= 1000;
    date_str[p++] = '0' + (yr / 100); yr %= 100;
    date_str[p++] = '0' + (yr / 10); yr %= 10;
    date_str[p++] = '0' + yr;
    date_str[p++] = '-';
    date_str[p++] = '0' + (t.month / 10);
    date_str[p++] = '0' + (t.month % 10);
    date_str[p++] = '-';
    date_str[p++] = '0' + (t.day / 10);
    date_str[p++] = '0' + (t.day % 10);
    date_str[p++] = 0;
    
    strat_gui_draw_text(x + (w / 2) - 28, y + 60, date_str, STRAT_COLOR_BLACK);
    
    /* 3. Footer Info */
    strat_gui_draw_text(x + 10, y + 90, "Hardware CMOS Time", STRAT_COLOR_DARK_GREY);
}

/* ==========================================
 * TICK HANDLER (Called by main.c loop)
 * Only repaints when the second actually changes!
 * ========================================== */
void clock_tick(void) {
    if (clk_win == STRAT_WIN_INVALID) return;
    strat_time_t t;
    strat_time_get(&t);
    if (t.second != last_sec) {
        last_sec = t.second;
        strat_gui_refresh(clk_win);
    }
}

/* ==========================================
 * LAUNCHER
 * ========================================== */
void clock_launch(void) {
    if (strat_gui_window_alive(clk_win)) {
        strat_gui_focus_window(clk_win);
        return;
    }
    clk_win = strat_gui_create_window("Date/Time Properties", 200, 130);
    strat_gui_set_close_handler(clk_win, clk_close_cb);
    strat_gui_set_content_handler(clk_win, clk_paint);
    strat_gui_refresh(clk_win);
}