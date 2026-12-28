#include <api/tapioca/tapioca.h>
#include "cpl_display.h"

/* ==========================================
 * EXTERN BRIDGES TO OS SETTINGS (main.c)
 * ========================================== */
extern void settings_update_desk_col(uint8_t c);
extern uint8_t settings_get_desk_col(void);
extern void settings_update_watermark(int on);
extern int settings_get_watermark(void);
extern void settings_load_wallpapers(char names[][13], int *count);
extern int settings_apply_wallpaper(const char *name);

static strat_win_t disp_win = STRAT_WIN_INVALID;
static void disp_close_cb(void) { disp_win = STRAT_WIN_INVALID; }

/* State */
static uint8_t cur_col = 0;
static int cur_wm = 1;
static char wp_names[32][13];
static int wp_count = 0;
static int wp_sel = -1;

#define SWATCH_SIZE 20
#define SWATCH_GAP  4
#define LIST_X      180
#define LIST_Y      30
#define LIST_W      140
#define LIST_H      160
#define ROW_H       16

/* ==========================================
 * PAINT CALLBACK
 * ========================================== */
static void disp_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    
    /* Background */
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    
    /* 1. Desktop Color Section */
    strat_gui_draw_text(x + 10, y + 10, "Desktop Color:", STRAT_COLOR_BLACK);
    for (int i = 0; i < 16; i++) {
        int row = i / 8;
        int col = i % 8;
        int sx = x + 10 + col * (SWATCH_SIZE + SWATCH_GAP);
        int sy = y + 26 + row * (SWATCH_SIZE + SWATCH_GAP);
        
        /* Highlight selected */
        if (i == cur_col) {
            strat_gui_fill_rect(sx - 2, sy - 2, SWATCH_SIZE + 4, SWATCH_SIZE + 4, STRAT_COLOR_BLUE);
        }
        
        strat_gui_fill_rect(sx, sy, SWATCH_SIZE, SWATCH_SIZE, i);
        
        /* 3D Bevel */
        strat_gui_fill_rect(sx, sy, SWATCH_SIZE, 1, STRAT_COLOR_WHITE);
        strat_gui_fill_rect(sx, sy, 1, SWATCH_SIZE, STRAT_COLOR_WHITE);
        strat_gui_fill_rect(sx, sy + SWATCH_SIZE - 1, SWATCH_SIZE, 1, STRAT_COLOR_DARK_GREY);
        strat_gui_fill_rect(sx + SWATCH_SIZE - 1, sy, 1, SWATCH_SIZE, STRAT_COLOR_DARK_GREY);
    }
    
    /* 2. Wallpaper Section */
    strat_gui_draw_text(x + LIST_X, y + 10, "Wallpaper:", STRAT_COLOR_BLACK);
    
    /* Listbox inset bevel */
    strat_gui_fill_rect(x + LIST_X - 1, y + LIST_Y - 1, LIST_W + 2, LIST_H + 2, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(x + LIST_X, y + LIST_Y, LIST_W, LIST_H, STRAT_COLOR_WHITE);
    
    /* Draw Wallpaper Items */
    int vis_rows = LIST_H / ROW_H;
    for (int i = 0; i < vis_rows; i++) {
        int idx = i; /* Simple list, no scroll for now to keep it clean */
        if (idx >= wp_count) break;
        
        int iy = y + LIST_Y + i * ROW_H;
        if (idx == wp_sel) {
            strat_gui_fill_rect(x + LIST_X + 2, iy, LIST_W - 4, ROW_H, STRAT_COLOR_BLUE);
            strat_gui_draw_text(x + LIST_X + 6, iy + 4, wp_names[idx], STRAT_COLOR_WHITE);
        } else {
            strat_gui_draw_text(x + LIST_X + 6, iy + 4, wp_names[idx], STRAT_COLOR_BLACK);
        }
    }
    
    /* 3. Watermark Checkbox */
    int chk_x = x + 10, chk_y = y + 90;
    strat_gui_fill_rect(chk_x, chk_y, 12, 12, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(chk_x, chk_y, 12, 1, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(chk_x, chk_y, 1, 12, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(chk_x, chk_y + 11, 12, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(chk_x + 11, chk_y, 1, 12, STRAT_COLOR_WHITE);
    
    if (cur_wm) {
        /* Draw Checkmark */
        strat_gui_fill_rect(chk_x + 2, chk_y + 5, 2, 2, STRAT_COLOR_BLACK);
        strat_gui_fill_rect(chk_x + 4, chk_y + 7, 2, 2, STRAT_COLOR_BLACK);
        strat_gui_fill_rect(chk_x + 6, chk_y + 5, 2, 2, STRAT_COLOR_BLACK);
        strat_gui_fill_rect(chk_x + 8, chk_y + 3, 2, 2, STRAT_COLOR_BLACK);
    }
    strat_gui_draw_text(chk_x + 18, chk_y + 2, "Show StratOS Watermark", STRAT_COLOR_BLACK);
}

/* ==========================================
 * APPLY SETTINGS HELPER
 * ========================================== */
static void apply_settings(void) {
    settings_update_desk_col(cur_col);
    settings_update_watermark(cur_wm);
    if (wp_sel >= 0 && wp_sel < wp_count) {
        settings_apply_wallpaper(wp_names[wp_sel]);
    }
    strat_gui_repaint_desktop();
}

/* ==========================================
 * INPUT CALLBACK
 * ========================================== */
static void disp_input(int win, int ev, int mx, int my) {
    (void)win;
    if (ev != STRAT_EV_DOWN) return;
    
    /* 1. Swatch Clicks */
    for (int i = 0; i < 16; i++) {
        int row = i / 8;
        int col = i % 8;
        int sx = 10 + col * (SWATCH_SIZE + SWATCH_GAP);
        int sy = 26 + row * (SWATCH_SIZE + SWATCH_GAP);
        if (mx >= sx && mx < sx + SWATCH_SIZE && my >= sy && my < sy + SWATCH_SIZE) {
            cur_col = i;
            apply_settings();
            strat_gui_refresh(disp_win);
            return;
        }
    }
    
    /* 2. Wallpaper List Clicks */
    if (mx >= LIST_X && mx < LIST_X + LIST_W && my >= LIST_Y && my < LIST_Y + LIST_H) {
        int row = (my - LIST_Y) / ROW_H;
        if (row >= 0 && row < wp_count) {
            wp_sel = row;
            apply_settings();
            strat_gui_refresh(disp_win);
        }
        return;
    }
    
    /* 3. Watermark Checkbox Click */
    int chk_x = 10, chk_y = 90;
    if (mx >= chk_x && mx < chk_x + 180 && my >= chk_y && my < chk_y + 16) {
        cur_wm = !cur_wm;
        apply_settings();
        strat_gui_refresh(disp_win);
        return;
    }
}

/* ==========================================
 * PUBLIC API
 * ========================================== */
void cpl_display_launch(void) {
    if (strat_gui_window_alive(disp_win)) {
        strat_gui_focus_window(disp_win);
        return;
    }
    
    /* Load current state */
    cur_col = settings_get_desk_col();
    cur_wm = settings_get_watermark();
    settings_load_wallpapers(wp_names, &wp_count);
    wp_sel = -1;
    
    disp_win = strat_gui_create_window("Display Properties", 340, 220);
    strat_gui_set_close_handler(disp_win, disp_close_cb);
    strat_gui_set_content_handler(disp_win, disp_paint);
    strat_gui_set_input_handler(disp_win, disp_input);
    strat_gui_refresh(disp_win);
}