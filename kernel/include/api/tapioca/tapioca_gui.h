#ifndef API_TAPIOCA_GUI_H
#define API_TAPIOCA_GUI_H

#include <types.h>

/* ==========================================
 * TAPIoca GUI MODULE
 * ========================================== */

/* Opaque handle for a StratOS Window */
typedef int strat_win_t;
#define STRAT_WIN_INVALID -1

/* --- Window Lifecycle --- */
strat_win_t strat_gui_create_window(const char *title, int width, int height);
void strat_gui_destroy_window(strat_win_t win);
void strat_gui_focus_window(strat_win_t win);
int strat_gui_window_alive(strat_win_t win);

/* --- Callbacks --- */
typedef void (*strat_paint_cb)(int win, int x, int y, int w, int h);
typedef void (*strat_close_cb)(void);
typedef void (*strat_btn_cb)(int btn_id);
typedef void (*strat_input_cb)(int win, int ev, int x, int y);

void strat_gui_set_content_handler(strat_win_t win, strat_paint_cb handler);
void strat_gui_set_close_handler(strat_win_t win, strat_close_cb handler);
void strat_gui_set_button_handler(strat_win_t win, strat_btn_cb handler);
void strat_gui_set_input_handler(strat_win_t win, strat_input_cb handler);

/* --- Widgets --- */
int strat_gui_add_button(strat_win_t win, int x, int y, int w, int h, const char *label);

/* Anchored Buttons */
#define STRAT_ANCHOR_TL 0
#define STRAT_ANCHOR_TR 1
#define STRAT_ANCHOR_BL 2
#define STRAT_ANCHOR_BR 3
int strat_gui_add_button_anchor(strat_win_t win, int x, int y, int w, int h, const char *label, int anchor);

/* ==========================================
 * DIALOGS & NOTIFICATIONS
 * Unified to standard integers to prevent C enum/typedef conflicts
 * ========================================== */
#define STRAT_ICON_NONE      0
#define STRAT_ICON_INFO      1
#define STRAT_ICON_WARN      2
#define STRAT_ICON_ERR       3
#define STRAT_ICON_QUESTION  4

#define STRAT_BTN_OK             0
#define STRAT_BTN_OK_CANCEL      1
#define STRAT_BTN_YES_NO         2
#define STRAT_BTN_YES_NO_CANCEL  3

#define STRAT_RES_OK       0
#define STRAT_RES_CANCEL   1
#define STRAT_RES_YES      2
#define STRAT_RES_NO       3

typedef void (*strat_dlg_cb)(int result);

void strat_gui_dialog(const char *title, const char *msg, int icon, int buttons, strat_dlg_cb callback);
void strat_gui_notify(const char *title, const char *message, int duration_ms);

/* ==========================================
 * TEXTBOXES
 * ========================================== */
typedef int strat_textbox_t;
#define STRAT_TB_INVALID -1

strat_textbox_t strat_gui_add_textbox(strat_win_t win, int x, int y, int w, int h, const char *initial_text);
void strat_gui_textbox_set_text(strat_textbox_t tb, const char *text);
const char* strat_gui_textbox_get_text(strat_textbox_t tb);
void strat_gui_draw_textbox(strat_textbox_t tb);

/* ==========================================
 * DRAWING PRIMITIVES (16-bit High Color Safe)
 * ========================================== */
void strat_gui_fill_rect(int x, int y, int w, int h, uint32_t color);
void strat_gui_draw_text(int x, int y, const char *text, uint32_t color);
void strat_gui_put_pixel(int x, int y, uint32_t color);
void strat_gui_blend_pixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha);

/* --- Standard Colors (Mapped to VESA/StratOS Palette) --- */
#define STRAT_COLOR_BLACK       0
#define STRAT_COLOR_WHITE       15
#define STRAT_COLOR_LIGHT_GREY  7
#define STRAT_COLOR_DARK_GREY   8
#define STRAT_COLOR_BLUE        1
#define STRAT_COLOR_RED         4
#define STRAT_COLOR_GREEN       2
#define STRAT_COLOR_MAGENTA     5
#define STRAT_COLOR_LIGHT_BLUE  9
#define STRAT_COLOR_CYAN        3
#define STRAT_COLOR_YELLOW      14

/* ==========================================
 * INPUT & MOUSE EVENTS
 * ========================================== */
#define STRAT_EV_DOWN        1
#define STRAT_EV_UP          2
#define STRAT_EV_MOVE        3
#define STRAT_EV_SCROLL_DOWN 4
#define STRAT_EV_SCROLL_UP   5
#define STRAT_EV_RESIZE      99

void strat_gui_refresh(strat_win_t win);

/* --- Window State & Cursor --- */
#define STRAT_CURSOR_ARROW 0
#define STRAT_CURSOR_IBEAM 1
void strat_gui_set_cursor(strat_win_t win, int cursor_type);

/* --- Font Metrics --- */
int strat_gui_font_height(void);
int strat_gui_char_width(char c);
int strat_gui_text_width(const char *text);

/* --- Window Chrome & Sizing --- */
void strat_gui_set_chrome(strat_win_t win, int top_h, int bottom_h);
void strat_gui_set_min_size(strat_win_t win, int min_w, int min_h);
void strat_gui_get_client_rect(strat_win_t win, int *x, int *y, int *w, int *h);

/* --- Global Desktop Settings --- */
void strat_gui_set_desktop_color(uint8_t color);
void strat_gui_set_watermark(int on);
void strat_gui_repaint_desktop(void);

/* --- Context Menus --- */
void strat_gui_ctx_open(int x, int y, const char **items, int count);

/* --- Popup Menus --- */
void strat_gui_popup_menu_open(int x, int y, const char *const *items, int count, int sep, void (*cb)(int));

/* --- Global Window Management --- */
void strat_gui_tile(void);
void strat_gui_cascade(void);
void strat_gui_about(void);

#endif /* API_TAPIOCA_GUI_H */