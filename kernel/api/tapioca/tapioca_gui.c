#include <api/tapioca/tapioca_gui.h>
#include <graphics/wm.h>
#include <graphics/font.h> /* Needed for font metrics */
#include <lib/libstrat.h>

/* Extern bridges to the WM theme engine and framebuffer */
extern void wm_balloon_notify(const char *title, const char *msg, int duration_ms);
extern void wm_set_desktop_color(uint8_t c);
extern void wm_set_watermark(int on);
extern void fb_put_pixel(int x, int y, uint32_t color);
extern void fb_blend_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha);
extern void wm_popup_menu_open(int x, int y, const char *const *items, int count, int sep, void (*cb)(int));
extern void wm_repaint_all(void);

void strat_gui_put_pixel(int x, int y, uint32_t color) { fb_put_pixel(x, y, color); }
void strat_gui_blend_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha) { fb_blend_pixel(x, y, r, g, b, alpha); }
void strat_gui_popup_menu_open(int x, int y, const char *const *items, int count, int sep, void (*cb)(int)) {
    wm_popup_menu_open(x, y, items, count, sep, cb);
}

/* ==========================================
 * WINDOW LIFECYCLE
 * ========================================== */
strat_win_t strat_gui_create_window(const char *title, int width, int height) {
    return wm_create_window(title, 100, 100, width, height);
}

void strat_gui_destroy_window(strat_win_t win) {
    if (win != STRAT_WIN_INVALID) wm_close(win);
}

void strat_gui_focus_window(strat_win_t win) {
    if (win != STRAT_WIN_INVALID) wm_focus(win);
}

/* ==========================================
 * CALLBACKS & WIDGETS
 * ========================================== */
void strat_gui_set_content_handler(strat_win_t win, strat_paint_cb handler) {
    if (win != STRAT_WIN_INVALID) wm_set_content_handler(win, handler);
}

void strat_gui_set_close_handler(strat_win_t win, strat_close_cb handler) {
    if (win != STRAT_WIN_INVALID) wm_set_close_handler(win, handler);
}

void strat_gui_set_button_handler(strat_win_t win, strat_btn_cb handler) {
    (void)win;
    (void)handler;
}

int strat_gui_add_button(strat_win_t win, int x, int y, int w, int h, const char *label) {
    if (win == STRAT_WIN_INVALID) return -1;
    return wm_add_button(win, x, y, w, h, label);
}

/* ==========================================
 * DIALOGS & NOTIFICATIONS
 * ========================================== */
void strat_gui_dialog(const char *title, const char *msg, int icon, int buttons, strat_dlg_cb callback) {
    /* Bridge the TAPIoca int-based API to the WM's native enum-based API */
    wm_popup_adv(title, msg, (wm_dlg_icon_t)icon, (wm_dlg_buttons_t)buttons, (wm_dlg_callback_t)callback);
}

void strat_gui_notify(const char *title, const char *message, int duration_ms) {
    wm_balloon_notify(title, message, duration_ms);
}

/* ==========================================
 * TEXTBOXES (API Contract & State Tracker)
 * ========================================== */
#define MAX_TEXTBOXES 32
typedef struct {
    int active;
    strat_win_t win;
    int x, y, w, h;
    char text[256];
} strat_tb_impl_t;

static strat_tb_impl_t g_textboxes[MAX_TEXTBOXES];

strat_textbox_t strat_gui_add_textbox(strat_win_t win, int x, int y, int w, int h, const char *initial_text) {
    for (int i = 0; i < MAX_TEXTBOXES; i++) {
        if (!g_textboxes[i].active) {
            g_textboxes[i].active = 1;
            g_textboxes[i].win = win;
            g_textboxes[i].x = x;
            g_textboxes[i].y = y;
            g_textboxes[i].w = w;
            g_textboxes[i].h = h;
            strat_strncpy(g_textboxes[i].text, initial_text ? initial_text : "", 256);
            return i;
        }
    }
    return STRAT_TB_INVALID;
}

void strat_gui_textbox_set_text(strat_textbox_t tb, const char *text) {
    if (tb >= 0 && tb < MAX_TEXTBOXES && g_textboxes[tb].active) {
        strat_strncpy(g_textboxes[tb].text, text ? text : "", 256);
        if (g_textboxes[tb].win != STRAT_WIN_INVALID) {
            wm_touch(g_textboxes[tb].win);
        }
    }
}

const char* strat_gui_textbox_get_text(strat_textbox_t tb) {
    if (tb >= 0 && tb < MAX_TEXTBOXES && g_textboxes[tb].active) {
        return g_textboxes[tb].text;
    }
    return "";
}

void strat_gui_draw_textbox(strat_textbox_t tb) {
    if (tb < 0 || tb >= MAX_TEXTBOXES || !g_textboxes[tb].active) return;
    strat_tb_impl_t *b = &g_textboxes[tb];
    
    /* Background */
    strat_gui_fill_rect(b->x, b->y, b->w, b->h, STRAT_COLOR_WHITE);
    
    /* 1px Inset Bevel Borders */
    strat_gui_fill_rect(b->x, b->y, b->w, 1, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(b->x, b->y, 1, b->h, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(b->x, b->y + b->h - 1, b->w, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(b->x + b->w - 1, b->y, 1, b->h, STRAT_COLOR_WHITE);
    
    /* Text */
    strat_gui_draw_text(b->x + 4, b->y + 4, b->text, STRAT_COLOR_BLACK);
}

/* ==========================================
 * CANVAS & DRAWING PRIMITIVES
 * ========================================== */
void strat_gui_fill_rect(int x, int y, int w, int h, uint32_t color) {
    wm_fill_rect(x, y, w, h, color);
}

void strat_gui_draw_text(int x, int y, const char *text, uint32_t color) {
    wm_draw_text(x, y, text, color);
}

void strat_gui_refresh(strat_win_t win) {
    if (win != STRAT_WIN_INVALID) wm_touch(win);
}

void strat_gui_set_input_handler(strat_win_t win, strat_input_cb handler) {
    if (win != STRAT_WIN_INVALID) wm_set_input_handler(win, (void (*)(int, int, int, int))handler);
}

int strat_gui_window_alive(strat_win_t win) {
    if (win == STRAT_WIN_INVALID) return 0;
    return wm_window_alive(win);
}

void strat_gui_set_cursor(strat_win_t win, int cursor_type) {
    if (win != STRAT_WIN_INVALID) wm_set_window_cursor(win, cursor_type);
}

int strat_gui_font_height(void) {
    const font_t *f = font_get_default();
    if (f->width == 5 && f->height == 7) return 8;
    return (int)f->height + 2;
}

int strat_gui_char_width(char c) {
    return font_char_width(c, font_get_default());
}

int strat_gui_text_width(const char *text) {
    extern int wm_text_width(const char *s);
    return wm_text_width(text);
}

void strat_gui_set_chrome(strat_win_t win, int top_h, int bottom_h) {
    if (win != STRAT_WIN_INVALID) wm_set_chrome(win, top_h, bottom_h);
}

void strat_gui_set_desktop_color(uint8_t color) {
    wm_set_desktop_color(color);
}

void strat_gui_set_watermark(int on) {
    wm_set_watermark(on);
}

void strat_gui_set_min_size(strat_win_t win, int min_w, int min_h) {
    if (win != STRAT_WIN_INVALID) wm_set_min_size(win, min_w, min_h);
}

void strat_gui_get_client_rect(strat_win_t win, int *x, int *y, int *w, int *h) {
    if (win != STRAT_WIN_INVALID) wm_get_client_rect(win, x, y, w, h);
}

int strat_gui_add_button_anchor(strat_win_t win, int x, int y, int w, int h, const char *label, int anchor) {
    if (win == STRAT_WIN_INVALID) return -1;
    return wm_add_button_anchor(win, x, y, w, h, label, anchor);
}

void strat_gui_ctx_open(int x, int y, const char **items, int count) {
    wm_ctx_open(x, y, items, count);
}

void strat_gui_tile(void) { wm_tile(); }
void strat_gui_cascade(void) { wm_cascade(); }
void strat_gui_about(void) { wm_about_open(); }

/* ==========================================
 * GLOBAL DESKTOP REFRESH
 * Routes the TAPIoca repaint call to the WM
 * ========================================== */
void strat_gui_repaint_desktop(void) {
    wm_repaint_all();
}