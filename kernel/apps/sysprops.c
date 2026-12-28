#include <api/tapioca/tapioca.h>
#include "sysprops.h"

/* ==========================================
 * SAFE EXTERN BRIDGES TO KERNEL TELEMETRY
 * Keeps us 100% decoupled from raw kernel headers
 * ========================================== */
extern uint32_t pmm_get_total_pages(void);
extern uint32_t pmm_get_free_pages(void);
extern const char* audio_get_hw_name(void);
extern int audio_get_hw_id(void);
extern uint32_t pit_ticks;

/* ==========================================
 * INTERNAL STATE & HELPERS
 * ========================================== */
static strat_win_t sp_win = STRAT_WIN_INVALID;
static int btn_ok = -1;

static void sp_close_cb(void) { 
    sp_win = STRAT_WIN_INVALID; 
}

static void sp_num_to_str(uint32_t v, char *buf) {
    char tmp[12]; int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

/* ==========================================
 * PAINT CALLBACK (Pure TAPIoca)
 * ========================================== */
static void sp_paint(int win, int x, int y, int w, int h) {
    (void)win;
    
    /* Background */
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    
    /* Section 1: OS Info */
    strat_gui_draw_text(x + 10, y + 10, "StratOS v0.2 (Build 2026)", STRAT_COLOR_BLUE);
    strat_gui_draw_text(x + 10, y + 24, "Beyond the stratOSphere.", STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(x + 8, y + 38, w - 16, 1, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(x + 8, y + 39, w - 16, 1, STRAT_COLOR_WHITE);
    
    /* Section 2: Hardware Telemetry */
    char buf[64];
    int ty = y + 50;
    
    /* CPU Speed (Approximate via PIT ticks if available, else placeholder) */
    strat_gui_draw_text(x + 10, ty, "Processor:", STRAT_COLOR_BLACK);
    strat_gui_draw_text(x + 90, ty, "x86 Compatible (Ring 0)", STRAT_COLOR_DARK_GREY);
    ty += 16;
    
    /* RAM Stats */
    uint32_t total_mb = (pmm_get_total_pages() * 4096) / (1024 * 1024);
    uint32_t free_mb = (pmm_get_free_pages() * 4096) / (1024 * 1024);
    
    strat_gui_draw_text(x + 10, ty, "Physical Memory:", STRAT_COLOR_BLACK);
    sp_num_to_str(total_mb, buf);
    int len = 0; while(buf[len]) len++;
    buf[len++] = ' '; buf[len++] = 'M'; buf[len++] = 'B'; buf[len] = 0;
    strat_gui_draw_text(x + 110, ty, buf, STRAT_COLOR_BLACK);
    ty += 16;
    
    strat_gui_draw_text(x + 10, ty, "Available Memory:", STRAT_COLOR_BLACK);
    sp_num_to_str(free_mb, buf);
    len = 0; while(buf[len]) len++;
    buf[len++] = ' '; buf[len++] = 'M'; buf[len++] = 'B'; buf[len] = 0;
    strat_gui_draw_text(x + 110, ty, buf, STRAT_COLOR_BLACK);
    ty += 16;
    
    /* Audio Hardware */
    strat_gui_draw_text(x + 10, ty, "Audio Device:", STRAT_COLOR_BLACK);
    const char *audio_name = audio_get_hw_name();
    strat_gui_draw_text(x + 110, ty, audio_name ? audio_name : "None", STRAT_COLOR_BLACK);
    ty += 16;
    
    /* Uptime */
    uint32_t uptime_sec = (pit_ticks * 10) / 1000;
    uint32_t mins = uptime_sec / 60;
    uint32_t secs = uptime_sec % 60;
    
    strat_gui_draw_text(x + 10, ty, "System Uptime:", STRAT_COLOR_BLACK);
    sp_num_to_str(mins, buf);
    len = 0; while(buf[len]) len++;
    buf[len++] = 'm'; buf[len++] = ' '; 
    sp_num_to_str(secs, buf + len);
    len = 0; while(buf[len]) len++;
    buf[len++] = 's'; buf[len] = 0;
    strat_gui_draw_text(x + 110, ty, buf, STRAT_COLOR_BLACK);
}

/* ==========================================
 * BUTTON HANDLER
 * ========================================== */
int sysprops_handle_button(int id) {
    if (id == btn_ok) {
        strat_gui_destroy_window(sp_win);
        sp_win = STRAT_WIN_INVALID;
        return 1;
    }
    return 0;
}

/* ==========================================
 * PUBLIC LAUNCH API
 * ========================================== */
void sysprops_launch(void) {
    if (strat_gui_window_alive(sp_win)) {
        strat_gui_focus_window(sp_win);
        return;
    }
    
    sp_win = strat_gui_create_window("System Properties", 320, 200);
    strat_gui_set_close_handler(sp_win, sp_close_cb);
    strat_gui_set_content_handler(sp_win, sp_paint);
    
    /* Add the OK button at the bottom right */
    btn_ok = strat_gui_add_button_anchor(sp_win, 8, 6, 60, 20, "OK", STRAT_ANCHOR_BR);
    
    strat_gui_refresh(sp_win);
}