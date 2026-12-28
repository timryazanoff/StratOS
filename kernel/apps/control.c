#include <api/tapioca/tapioca.h>
#include <api/tapioca/tapioca_gui.h>
#include "control.h"

/* ==========================================
 * PERSISTENT DESKTOP SETTINGS
 * ========================================== */
static uint8_t desk_col = 3;
static int watermark_on = 1;
static int saver_on = 1;
static int saver_timeout = 60;
static int sfx_on = 1;
static void (*idle_reset_fn)(void) = 0;

/* --- Accessors --- */
uint8_t ctl_desk_col(void)     { return desk_col; }
int     ctl_watermark(void)    { return watermark_on; }
int     ctl_saver_on(void)     { return saver_on; }
int     ctl_saver_timeout(void){ return saver_timeout; }
int     ctl_sfx_on(void)       { return sfx_on; }

/* --- Persistence via TAPIoca FS --- */
static void persist_settings(void) {
    uint8_t cfg[5];
    cfg[0] = desk_col;
    cfg[1] = (uint8_t)watermark_on;
    cfg[2] = (uint8_t)saver_on;
    cfg[3] = (uint8_t)saver_timeout;
    cfg[4] = (uint8_t)sfx_on;
    strat_fs_save_file("DESKTOP.CFG", cfg, 5);
}

void ctl_settings_load(void) {
    uint8_t cfg[8];
    int n = strat_fs_load_file("DESKTOP.CFG", cfg, sizeof(cfg));
    if (n >= 4) {
        desk_col = cfg[0];
        watermark_on = cfg[1] ? 1 : 0;
        saver_on = cfg[2] ? 1 : 0;
        saver_timeout = cfg[3];
        if (n >= 5) sfx_on = cfg[4] ? 1 : 0;
        if (desk_col > 15) desk_col = 3;
        if (saver_timeout < 10 || saver_timeout > 120) saver_timeout = 60;
        strat_gui_set_desktop_color(desk_col);
        strat_gui_set_watermark(watermark_on);
    }
}

/* ==========================================
 * CONTROL PANEL GRID UI (TAPIoca)
 * ========================================== */
static strat_win_t cp_win = STRAT_WIN_INVALID;
static int cp_sel = -1;
static uint32_t cp_last_click_ms = 0;
static int cp_last_click_idx = -1;

extern volatile uint32_t pit_ticks;

typedef struct {
    const char *name;
    uint32_t color;         /* Fallback color if BMP is missing */
    const char *icon_path;  /* Path to the BMP in the VFS */
    int icon_id;            /* Cached TAPIoca Icon ID */
} cpl_applet_t;

/* Alphabetical Applet Registry */
static cpl_applet_t applets[] = {
    {"Date/Time",  STRAT_COLOR_BLUE,       "ICONS/TIME.BMP",   TAPIOCA_ICON_INVALID},
    {"Display",    STRAT_COLOR_GREEN,      "ICONS/DISP.BMP",   TAPIOCA_ICON_INVALID},
    {"Keyboard",   STRAT_COLOR_DARK_GREY,  "ICONS/KEYB.BMP",   TAPIOCA_ICON_INVALID},
    {"Mouse",      STRAT_COLOR_LIGHT_GREY, "ICONS/MOUSE.BMP",  TAPIOCA_ICON_INVALID},
    {"Network",    STRAT_COLOR_LIGHT_BLUE, "ICONS/NET.BMP",    TAPIOCA_ICON_INVALID},
    {"Sound",      STRAT_COLOR_RED,        "ICONS/SND.BMP",    TAPIOCA_ICON_INVALID},
    {"System",     STRAT_COLOR_MAGENTA,    "ICONS/SYS.BMP",    TAPIOCA_ICON_INVALID}
};
#define NUM_APPLETS (sizeof(applets)/sizeof(applets[0]))

#define CPL_ICON_W 32
#define CPL_ICON_H 32
#define CPL_CELL_W 80
#define CPL_CELL_H 64
#define CPL_PAD_X 16
#define CPL_PAD_Y 16

static void cp_close_cb(void) { cp_win = STRAT_WIN_INVALID; }

static void cp_paint(int win, int x, int y, int w, int h) {
    (void)win;
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_WHITE);
    
    for (int i = 0; i < NUM_APPLETS; i++) {
        int col = i % 4; 
        int row = i / 4;
        
        int cx = x + CPL_PAD_X + col * CPL_CELL_W;
        int cy = y + CPL_PAD_Y + row * CPL_CELL_H;
        
        /* 1. Selection Highlight (Win9x Style) */
        if (i == cp_sel) {
            strat_gui_fill_rect(cx - 4, cy - 4, CPL_CELL_W + 8, CPL_CELL_H + 8, STRAT_COLOR_LIGHT_BLUE);
        }
        
        /* 2. Icon Rendering (TAPIoca or Fallback) */
        int ix = cx + (CPL_CELL_W - CPL_ICON_W) / 2;
        int iy = cy;
        
        if (applets[i].icon_id != TAPIOCA_ICON_INVALID) {
            /* SUCCESS: Draw the cached 16-bit BMP! */
            tapioca_icon_draw(applets[i].icon_id, ix, iy);
        } else {
            /* FALLBACK: Draw the 32x32 Beveled Rect if BMP is missing */
            strat_gui_fill_rect(ix, iy, CPL_ICON_W, CPL_ICON_H, applets[i].color);
            strat_gui_fill_rect(ix, iy, CPL_ICON_W, 1, STRAT_COLOR_WHITE);
            strat_gui_fill_rect(ix, iy, 1, CPL_ICON_H, STRAT_COLOR_WHITE);
            strat_gui_fill_rect(ix, iy + CPL_ICON_H - 1, CPL_ICON_W, 1, STRAT_COLOR_DARK_GREY);
            strat_gui_fill_rect(ix + CPL_ICON_W - 1, iy, 1, CPL_ICON_H, STRAT_COLOR_DARK_GREY);
        }
        
        /* 3. Label */
        int tx = cx;
        int ty = cy + CPL_ICON_H + 4;
        uint32_t text_col = (i == cp_sel) ? STRAT_COLOR_WHITE : STRAT_COLOR_BLACK;
        strat_gui_draw_text(tx + 4, ty, applets[i].name, text_col);
    }
}

static void cp_input(int win, int ev, int mx, int my) {
    (void)win;
    if (ev == STRAT_EV_DOWN) {
        int idx = -1;
        /* Hit-test the grid */
        for (int i = 0; i < NUM_APPLETS; i++) {
            int col = i % 4;
            int row = i / 4;
            int cx = CPL_PAD_X + col * CPL_CELL_W;
            int cy = CPL_PAD_Y + row * CPL_CELL_H;
            if (mx >= cx && mx < cx + CPL_CELL_W && my >= cy && my < cy + CPL_CELL_H) {
                idx = i;
                break;
            }
        }
        
        if (idx >= 0) {
            uint32_t now = pit_ticks * 10;
            /* Double-Click Detection */
            if (idx == cp_last_click_idx && (now - cp_last_click_ms) < 400) {
                if (idx == 0) { /* "Date/Time" is index 0 */
                    extern void clock_launch(void);
                    clock_launch();
                } else if (idx == 1) { /* "Display" is index 1 */
                    extern void cpl_display_launch(void);
                    cpl_display_launch();
                } else if (idx == 6) { /* "System" is index 6 */
                    extern void sysprops_launch(void);
                    sysprops_launch();
                } else {
                    strat_gui_dialog(applets[idx].name, "This applet is coming soon to StratOS 0.2!", 
                                     STRAT_ICON_INFO, STRAT_BTN_OK, 0);
                }
                cp_last_click_idx = -1;
            } else {
                cp_sel = idx;
                cp_last_click_idx = idx;
                cp_last_click_ms = now;
                strat_gui_refresh(cp_win);
            }
        } else {
            if (cp_sel != -1) {
                cp_sel = -1;
                strat_gui_refresh(cp_win);
            }
        }
    }
}

/* ==========================================
 * PUBLIC API
 * ========================================== */
void control_init(void (*idle_reset)(void)) {
    idle_reset_fn = idle_reset;
}

void control_launch(void) {
    if (cp_win != STRAT_WIN_INVALID) {
        strat_gui_focus_window(cp_win);
        return;
    }
    
    cp_win = strat_gui_create_window("Control Panel", 380, 280);
    strat_gui_set_close_handler(cp_win, cp_close_cb);
    strat_gui_set_content_handler(cp_win, cp_paint);
    strat_gui_set_input_handler(cp_win, cp_input);
    strat_gui_refresh(cp_win);
}