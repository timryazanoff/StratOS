#include "fontview.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

#define FV_MAX_FONTS 64
#define FV_DIR_MAX 128

static int fv_win = -1;
static void fv_close_cb(void) { fv_win = -1; }
static int fv_list = -1;
static int fv_btn_set = -1;
static int fv_btn_close = -1;

typedef struct {
    char filename[16];
    char display_name[24];
} fv_font_t;

static fv_font_t fv_fonts[FV_MAX_FONTS];
static int fv_font_count = 0;

/* ==========================================
 * SAFE LOCAL STRING HELPERS
 * ========================================== */
static void str_copy_local(char *dst, int cap, const char *src) {
    int i = 0;
    if (!src) { dst[0] = 0; return; }
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void str_append_local(char *dst, int cap, const char *src) {
    int i = 0;
    while (dst[i] && i < cap - 1) i++;
    int j = 0;
    while (src[j] && i < cap - 1) { dst[i++] = src[j++]; }
    dst[i] = 0;
}

static int has_extension(const char *name, const char *ext) {
    int l = 0, el = 0, i;
    while (name[l]) l++;
    while (ext[el]) el++;
    if (l < el + 1) return 0;
    if (name[l - el - 1] != '.') return 0;
    for (i = 0; i < el; i++) {
        char c1 = name[l - el + i];
        char c2 = ext[i];
        if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
        if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
        if (c1 != c2) return 0;
    }
    return 1;
}

/* ==========================================
 * VFS FONT SCANNER
 * ========================================== */
static void fv_scan_fonts(void) {
    char dir_names[FV_DIR_MAX][13];
    char display_names[FV_DIR_MAX][64]; /* NEW: Array for Visual LFN */
    uint8_t attrs[FV_DIR_MAX];
    int count, i;
    
    fv_font_count = 0;
    
    char saved_cwd[64];
    pen_get_cwd(saved_cwd, sizeof(saved_cwd));
    int in_fonts_dir = 0;
    
    if (pen_chdir("FONTS") == 0) {
        in_fonts_dir = 1;
    }
    
    /* FIXED: Pass the new display_names array to satisfy the 4-arg signature */
    count = pen_dir(dir_names, display_names, attrs, FV_DIR_MAX);
    
    for (i = 0; i < count && fv_font_count < FV_MAX_FONTS; i++) {
        if (attrs[i] & 0x10) continue; 
        
        if (has_extension(dir_names[i], "PSF") || 
            has_extension(dir_names[i], "FNT") || 
            has_extension(dir_names[i], "SFN") ||
            has_extension(dir_names[i], "TTF")) {
            
            str_copy_local(fv_fonts[fv_font_count].filename, 16, dir_names[i]);
            
            /* Use the beautiful LFN display name if available, fallback to 8.3 */
            if (display_names[i][0]) {
                str_copy_local(fv_fonts[fv_font_count].display_name, 24, display_names[i]);
            } else {
                int l = 0;
                while (dir_names[i][l] && dir_names[i][l] != '.') l++;
                int copy_len = l < 23 ? l : 23;
                int k;
                for (k = 0; k < copy_len; k++) {
                    fv_fonts[fv_font_count].display_name[k] = dir_names[i][k];
                }
                fv_fonts[fv_font_count].display_name[copy_len] = 0;
            }
            
            fv_font_count++;
        }
    }
    
    if (in_fonts_dir) {
        pen_chdir(saved_cwd);
    }
}

/* ==========================================
 * UI PAINT
 * ========================================== */
static void fv_paint(int win, int x, int y, int w, int h) {
    int sel, prev_y;
    char info[64];
    (void)win; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    wm_draw_text(x + 8, y + 8, "StratOS Font Vault", FB_BLUE);
    wm_fill_rect(x + 8, y + 20, w - 16, 1, FB_DARK_GREY);
    
    sel = wm_listbox_sel(fv_list);
    prev_y = y + h - 60;
    
    /* Sunken Preview/Info Box */
    wm_fill_rect(x + 8, prev_y, w - 16, 48, FB_WHITE);
    wm_fill_rect(x + 8, prev_y, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, prev_y, 1, 48, FB_DARK_GREY);
    wm_fill_rect(x + 8, prev_y + 47, w - 16, 1, FB_WHITE);
    wm_fill_rect(x + w - 9, prev_y, 1, 48, FB_WHITE);
    
    if (sel >= 0 && sel < fv_font_count) {
        str_copy_local(info, 64, "File: ");
        str_append_local(info, 64, fv_fonts[sel].filename);
        wm_draw_text(x + 16, prev_y + 8, info, FB_BLACK);
        
        str_copy_local(info, 64, "Type: ");
        if (has_extension(fv_fonts[sel].filename, "PSF")) str_append_local(info, 64, "PC Screen Font (Bitmap)");
        else if (has_extension(fv_fonts[sel].filename, "FNT")) str_append_local(info, 64, "FNT Bitmap Font");
        else if (has_extension(fv_fonts[sel].filename, "SFN")) str_append_local(info, 64, "SSFN Vector Font");
        else if (has_extension(fv_fonts[sel].filename, "TTF")) str_append_local(info, 64, "TrueType (Metadata parsing coming in 0.2)");
        
        wm_draw_text(x + 16, prev_y + 24, info, FB_DARK_GREY);
    } else {
        wm_draw_text(x + 16, prev_y + 20, "Select a font from the list", FB_DARK_GREY);
    }
}

static void fv_widget(int wid, int value) {
    (void)wid; (void)value;
    wm_touch(fv_win);
}

/* ==========================================
 * LAUNCH & BUTTON ROUTING
 * ========================================== */
void fontview_launch(void) {
    int i;
    if (wm_window_alive(fv_win)) { wm_focus(fv_win); return; }
    
    fv_scan_fonts();
    
    fv_win = wm_create_window("Font Vault", 140, 80, 360, 320);
    wm_set_close_handler(fv_win, fv_close_cb);
    wm_set_content_handler(fv_win, fv_paint);
    wm_set_min_size(fv_win, 300, 260);
    
    fv_list = wm_add_listbox(fv_win, 8, 28, 344, 180, WM_ANCHOR_TL, fv_widget);
    wm_listbox_set_count(fv_list, 0);
    for (i = 0; i < fv_font_count; i++) {
        wm_listbox_set(fv_list, i, fv_fonts[i].display_name);
    }
    wm_listbox_set_count(fv_list, fv_font_count);
    
    fv_btn_set   = wm_add_button(fv_win, 160, 280, 90, 24, "Set System");
    fv_btn_close = wm_add_button(fv_win, 258, 280, 90, 24, "Close");
}

int fontview_handle_button(int id) {
    if (id == fv_btn_close) {
        wm_close(fv_win);
        return 1;
    }
    if (id == fv_btn_set) {
        int sel = wm_listbox_sel(fv_list);
        if (sel >= 0 && sel < fv_font_count) {
            char path[32];
            uint8_t test_buf[16];
            int n, len;
            
            /* Check if it lives in /FONTS/ */
            str_copy_local(path, 32, "FONTS/");
            str_append_local(path, 32, fv_fonts[sel].filename);
            
            n = pen_read_file(path, test_buf, 16);
            if (n <= 0) {
                /* Fallback to root directory */
                str_copy_local(path, 32, fv_fonts[sel].filename);
            }
            
            len = 0;
            while (path[len]) len++;
            
            /* Write to both locations to ensure the kernel finds it on next boot */
            pen_write_file("SYSTEM/SYSFONT.CFG", (const uint8_t*)path, len);
            pen_write_file("SYSFONT.CFG", (const uint8_t*)path, len);
            
            wm_popup_adv("Font Vault", "System font updated.\nReboot to apply changes.", DLG_ICON_INFO, DLG_BTN_OK, 0);
        }
        return 1;
    }
    return 0;
}