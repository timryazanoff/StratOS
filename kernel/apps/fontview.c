#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <fs/pen.h>
#include <fs/vfs.h>
#include <lib/libstrat.h>

static int fv_win = -1;
static int fv_list = -1;

static char fv_names[32][13];
static int fv_count = 0;

static void fv_close_cb(void) {
    fv_win = -1;
    fv_list = -1;
}

/* ==========================================
 * VFS SCANNER: Finds .PSF, .SFN, and .FNT files
 * ========================================== */
static void fv_scan_fonts(void) {
    char names[32][13];
    char disp[32][64];
    uint8_t attrs[32];
    int count = pen_dir(names, disp, attrs, 32);
    fv_count = 0;
    for (int i = 0; i < count && fv_count < 32; i++) {
        int l = 0;
        while (names[i][l]) l++;
        if (l > 4 && names[i][l-4] == '.') {
            char e1 = names[i][l-3], e2 = names[i][l-2], e3 = names[i][l-1];
            if (e1 >= 'a' && e1 <= 'z') e1 -= 32;
            if (e2 >= 'a' && e2 <= 'z') e2 -= 32;
            if (e3 >= 'a' && e3 <= 'z') e3 -= 32;
            if ((e1=='P' && e2=='S' && e3=='F') || 
                (e1=='S' && e2=='F' && e3=='N') || 
                (e1=='F' && e2=='N' && e3=='T')) {
                strat_strncpy(fv_names[fv_count], names[i], 13);
                fv_count++;
            }
        }
    }
}

/* ==========================================
 * LISTBOX HANDLER
 * ========================================== */
static void fv_widget_handler(int wid, int val) {
    (void)wid; (void)val;
    /* Just trigger a repaint to update the preview pane */
    if (fv_win >= 0) wm_touch(fv_win);
}

/* ==========================================
 * UI PAINTING: The Read-Only Preview Pane
 * ========================================== */
static void fv_paint(int win, int x, int y, int w, int h) {
    (void)win;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    int sel = wm_listbox_sel(fv_list);
    
    int pv_x = x + 130;
    int pv_y = y + 10;
    int pv_w = w - 140;
    int pv_h = h - 30;
    
    /* Sunken Preview Pane Bevel */
    wm_fill_rect(pv_x, pv_y, pv_w, pv_h, FB_WHITE);
    wm_fill_rect(pv_x, pv_y, pv_w, 1, FB_DARK_GREY);
    wm_fill_rect(pv_x, pv_y, 1, pv_h, FB_DARK_GREY);
    wm_fill_rect(pv_x, pv_y + pv_h - 1, pv_w, 1, FB_WHITE);
    wm_fill_rect(pv_x + pv_w - 1, pv_y, 1, pv_h, FB_WHITE);
    
    if (sel >= 0 && sel < fv_count) {
        wm_draw_text(pv_x + 10, pv_y + 10, "Font File:", FB_BLACK);
        wm_draw_text(pv_x + 10, pv_y + 25, fv_names[sel], FB_BLUE);
        
        /* Sample Text (Rendered in default Vera font) */
        wm_draw_text(pv_x + 10, pv_y + 50, "AaBbCcDdEeFfGgHhIiJj", FB_BLACK);
        wm_draw_text(pv_x + 10, pv_y + 65, "KkLlMmNnOoPpQqRrSsTt", FB_BLACK);
        wm_draw_text(pv_x + 10, pv_y + 80, "UuVvWwXxYyZz 0123456789", FB_BLACK);
        
        wm_draw_text(pv_x + 10, pv_y + 110, "The quick brown fox jumps", FB_DARK_GREY);
        wm_draw_text(pv_x + 10, pv_y + 125, "over the lazy dog.", FB_DARK_GREY);
        
        wm_draw_text(pv_x + 10, pv_y + 155, "Preview uses default system font.", FB_DARK_GREY);
        wm_draw_text(pv_x + 10, pv_y + 170, "Custom font rendering in v0.2!", FB_DARK_GREY);
    } else {
        wm_draw_text(pv_x + 10, pv_y + 10, "Select a font from the list", FB_DARK_GREY);
        wm_draw_text(pv_x + 10, pv_y + 25, "to view its details.", FB_DARK_GREY);
    }
}

/* ==========================================
 * LAUNCHER
 * ========================================== */
void fontview_launch(void) {
    if (wm_window_alive(fv_win)) {
        wm_focus(fv_win);
        return;
    }
    
    fv_scan_fonts();
    
    fv_win = wm_create_window("Font Viewer", 120, 80, 380, 260);
    wm_set_close_handler(fv_win, fv_close_cb);
    wm_set_content_handler(fv_win, fv_paint);
    
    /* Listbox takes up the full left side since there is no Apply button */
    fv_list = wm_add_listbox(fv_win, 8, 8, 110, 230, WM_ANCHOR_TL, fv_widget_handler);
    for (int i = 0; i < fv_count; i++) {
        wm_listbox_set(fv_list, i, fv_names[i]);
    }
    wm_listbox_set_count(fv_list, fv_count);
}

/* ==========================================
 * BUTTON ROUTER (Stubbed out, no buttons)
 * ========================================== */
int fontview_handle_button(int id) {
    (void)id;
    return 0;
}