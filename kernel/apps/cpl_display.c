#include "cpl_display.h"
#include <graphics/wm.h>
#include <graphics/theme.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

/* Extern settings API from main.c */
extern void settings_load_wallpapers(char names[][13], int *count);
extern int  settings_apply_wallpaper(const char *name);
extern uint8_t settings_get_desk_col(void);
extern void settings_update_desk_col(uint8_t c);
extern int settings_get_watermark(void);
extern void settings_update_watermark(int on);
extern int settings_get_saver_on(void);
extern int settings_get_saver_timeout(void);
extern void settings_update_saver(int on, int timeout);

static int disp_win = -1;
static void disp_close_cb(void) { disp_win = -1; }

/* Widgets */
static int disp_list_themes = -1;
static int disp_list_wp = -1;
static int disp_btn_apply_theme = -1;
static int disp_btn_apply_wp = -1;
static int disp_chk_watermark = -1;
static int disp_chk_saver = -1;
static int disp_slider_timeout = -1;

/* State */
static char wp_names[32][13];
static int wp_count = 0;

static void disp_widget_handler(int wid, int value) {
    if (wid == disp_list_themes || wid == disp_list_wp) {
        wm_touch(disp_win);
    } else if (wid == disp_chk_watermark) {
        settings_update_watermark(wm_widget_checked(disp_chk_watermark));
    } else if (wid == disp_chk_saver) {
        settings_update_saver(wm_widget_checked(disp_chk_saver), wm_widget_value(disp_slider_timeout));
    } else if (wid == disp_slider_timeout) {
        settings_update_saver(wm_widget_checked(disp_chk_saver), value);
    }
}

static void disp_paint(int win, int x, int y, int w, int h) {
    const theme_t *t = theme_get();
    (void)win; (void)w;
    
    wm_fill_rect(x, y, w, h, t->face);
    
    /* Section Headers */
    wm_draw_text(x + 10, y + 8, "Color Scheme:", FB_BLACK);
    wm_draw_text(x + 10, y + 140, "Desktop Wallpaper:", FB_BLACK);
    wm_draw_text(x + 10, y + 270, "Options:", FB_BLACK);
    
    /* Separator Lines */
    wm_fill_rect(x + 8, y + 132, w - 16, 1, t->shadow);
    wm_fill_rect(x + 8, y + 133, w - 16, 1, t->highlight);
    
    wm_fill_rect(x + 8, y + 262, w - 16, 1, t->shadow);
    wm_fill_rect(x + 8, y + 263, w - 16, 1, t->highlight);

    /* Timeout Label (Must be drawn in the paint handler!) */
    wm_draw_text(x + 10, y + 334, "Timeout:", FB_BLACK);
}

void cpl_display_launch(void) {
    int i;
    if (wm_window_alive(disp_win)) { wm_focus(disp_win); return; }
    
    /* Load wallpapers */
    settings_load_wallpapers(wp_names, &wp_count);
    
    disp_win = wm_create_window("Display Properties", 120, 60, 320, 380);
    wm_set_close_handler(disp_win, disp_close_cb);
    wm_set_content_handler(disp_win, disp_paint);
    
    /* Theme Listbox */
    disp_list_themes = wm_add_listbox(disp_win, 10, 22, 200, 100, WM_ANCHOR_TL, disp_widget_handler);
    for (i = 0; i < theme_count(); i++) {
        wm_listbox_set(disp_list_themes, i, theme_name(i));
    }
    wm_listbox_set_count(disp_list_themes, theme_count());
    wm_widget_set_value(disp_list_themes, theme_get_index());
    
    disp_btn_apply_theme = wm_add_button(disp_win, 220, 22, 80, 24, "Apply");
    
    /* Wallpaper Listbox */
    disp_list_wp = wm_add_listbox(disp_win, 10, 154, 200, 100, WM_ANCHOR_TL, disp_widget_handler);
    for (i = 0; i < wp_count; i++) {
        wm_listbox_set(disp_list_wp, i, wp_names[i]);
    }
    wm_listbox_set_count(disp_list_wp, wp_count);
    
    disp_btn_apply_wp = wm_add_button(disp_win, 220, 154, 80, 24, "Apply");
    
    /* Options */
    disp_chk_watermark = wm_add_checkbox(disp_win, 10, 310, "Show Watermark", WM_ANCHOR_TL, disp_widget_handler);
    wm_widget_set_checked(disp_chk_watermark, settings_get_watermark());
    
    disp_chk_saver = wm_add_checkbox(disp_win, 10, 330, "Screen Saver", WM_ANCHOR_TL, disp_widget_handler);
    wm_widget_set_checked(disp_chk_saver, settings_get_saver_on());
    
    disp_slider_timeout = wm_add_slider(disp_win, 70, 350, 140, 110, WM_ANCHOR_TL, disp_widget_handler);
    wm_widget_set_value(disp_slider_timeout, settings_get_saver_timeout());
}

int cpl_display_handle_button(int id) {
    if (!wm_window_alive(disp_win)) return 0;
    
    if (id == disp_btn_apply_theme) {
        int sel = wm_listbox_sel(disp_list_themes);
        if (sel >= 0 && sel < theme_count()) {
            theme_set(sel);
            wm_repaint_all(); /* Instant global repaint! */
        }
        return 1;
    }
    
    if (id == disp_btn_apply_wp) {
        int sel = wm_listbox_sel(disp_list_wp);
        if (sel >= 0 && sel < wp_count) {
            settings_apply_wallpaper(wp_names[sel]);
        }
        return 1;
    }
    
    return 0;
}