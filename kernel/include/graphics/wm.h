#ifndef RIGA_GFX_WM_H
#define RIGA_GFX_WM_H

#include <types.h>

#define WM_MAX_WINDOWS 16
#define WM_MAX_BUTTONS 64
#define WM_MAX_WIDGETS 64
#define WM_LIST_MAX    64
#define WM_TITLE_HEIGHT 16
#define WM_TASKBAR_HEIGHT 24

#define WM_ANCHOR_TL 0
#define WM_ANCHOR_TR 1
#define WM_ANCHOR_BL 2
#define WM_ANCHOR_BR 3

#define WM_EV_DOWN  1
#define WM_EV_UP    2
#define WM_EV_MOVE  3
#define WM_EV_RESIZE 99

#define WM_SFX_OPEN   1
#define WM_SFX_CLOSE  2
#define WM_SFX_CLICK  3
#define WM_SFX_ERROR  4

#define WM_KIND_CHECKBOX  0
#define WM_KIND_SLIDER    1
#define WM_KIND_LISTBOX   2
#define WM_KIND_RADIO     3
#define WM_KIND_VSCROLL   4
#define WM_KIND_HSCROLL   5

typedef void (*wm_content_fn)(int win, int x, int y, int w, int h);
typedef void (*wm_input_fn)(int win, int ev, int x, int y);
typedef void (*wm_widget_fn)(int wid, int value);
typedef void (*wm_close_cb_t)(void);

typedef enum {
    DLG_ICON_NONE, DLG_ICON_INFO, DLG_ICON_WARN, DLG_ICON_ERR, DLG_ICON_QUESTION
} wm_dlg_icon_t;

typedef enum {
    DLG_BTN_OK,
    DLG_BTN_OK_CANCEL,
    DLG_BTN_YES_NO,
    DLG_BTN_YES_NO_CANCEL /* NEW: 3-Button Support */
} wm_dlg_buttons_t;
typedef enum { DLG_RES_OK, DLG_RES_CANCEL, DLG_RES_YES, DLG_RES_NO } wm_dlg_result_t;
typedef void (*wm_dlg_callback_t)(wm_dlg_result_t result);

void wm_tooltip_update(int x, int y, uint32_t current_ms);

/* ========== Core ========== */
void wm_init(void);
int  wm_create_window(const char *title, int x, int y, int w, int h);
void wm_close(int id);
void wm_focus(int id);
void wm_minimize(int id);
void wm_move(int id, int x, int y);
void wm_resize(int id, int w, int h);
void wm_get_pos(int id, int *x, int *y);
void wm_get_size(int id, int *w, int *h);
int  wm_get_focused(void);
int  wm_window_alive(int id);
int  wm_is_snapped(int id);
int  wm_is_minimized(int id);
void wm_snap(int id, int mode);
void wm_restore_geom(int id);
void wm_tile(void);
void wm_cascade(void);
void wm_cycle_focus(void);
void wm_set_content_handler(int win, wm_content_fn paint);
void wm_set_input_handler(int win, wm_input_fn fn);
void wm_set_close_handler(int win, wm_close_cb_t cb);
void wm_set_button_handler(void (*handler)(int));
void wm_set_sfx_handler(void (*fn)(int));
void wm_set_window_cursor(int win, int kind);
void wm_set_selected_icon(int idx);
void wm_touch(int win);
void wm_repaint_all(void);
void wm_redraw(void);
void wm_fill_rect(int x, int y, int w, int h, uint32_t color);
void wm_draw_text(int x, int y, const char *s, uint32_t color);
void wm_damage_body(int win, int x, int y, int w, int h);
void wm_damage_screen(int x, int y, int w, int h);

/* ========== Intrinsic measurement ========== */
int  wm_text_width(const char *s);
void wm_button_size(const char *label, int *w, int *h);

/* ========== Client geometry & chrome bands ========== */
void wm_set_chrome(int win, int top_h, int bottom_h);
void wm_get_client_rect(int win, int *x, int *y, int *w, int *h);
void wm_set_min_size(int win, int min_w, int min_h);

/* ========== SSFN typography ========== */
int  wm_load_ssfn_font(const uint8_t *font_data);
int  wm_ssfn_last_error(void);
void wm_select_ssfn_size(int size);
void wm_draw_ssfn_string(int x, int y, const char *s, uint8_t color_index);
void wm_draw_ssfn_string_sized(int x, int y, const char *s, uint8_t color_index, int size);

/* ========== Desktop icons ========== */
void wm_load_desktop_icons(void);

/* ========== Widgets (w/h <= 0 means "measure from label") ========== */
int  wm_add_button(int win, int x, int y, int w, int h, const char *label);
int  wm_add_button_anchor(int win, int x, int y, int w, int h, const char *label, int anchor);
int  wm_add_checkbox(int win, int x, int y, const char *label, int anchor, wm_widget_fn handler);
int  wm_add_slider(int win, int x, int y, int w, int vmax, int anchor, wm_widget_fn handler);
int  wm_add_listbox(int win, int x, int y, int w, int h, int anchor, wm_widget_fn handler);
int  wm_add_radio(int win, int x, int y, int group, const char *label, int anchor, wm_widget_fn handler);
int  wm_add_vscroll(int win, int x, int y, int h, int vmax, int anchor, wm_widget_fn handler);
int  wm_add_hscroll(int win, int x, int y, int w, int vmax, int anchor, wm_widget_fn handler);
int  wm_widget_press(int x, int y);
void wm_widget_move(int x, int y);
void wm_widget_release(void);
void wm_widget_set_value(int wid, int v);
void wm_widget_set_rect(int wid, int x, int y, int w, int h);
void wm_widget_set_checked(int wid, int v);
void wm_listbox_set(int wid, int index, const char *text);
void wm_listbox_set_count(int wid, int count);
int  wm_listbox_sel(int wid);
int  wm_widget_checked(int wid);
int  wm_widget_value(int wid);

/* ========== Dialogs (auto-sized) ========== */
void wm_popup(const char *title, const char *msg, void (*on_ok)(void));
void wm_popup_adv(const char *title, const char *msg, wm_dlg_icon_t icon,
                  wm_dlg_buttons_t buttons, wm_dlg_callback_t cb);
int  wm_dialog_active(void);
int  wm_dialog_click(int x, int y);

/* ========== Global popup menus ========== */
typedef void (*wm_menu_cb_t)(int item);
void wm_popup_menu_open(int x, int y, const char *const *items, int count,
                        int sep_after, wm_menu_cb_t cb);
void wm_popup_menu_close(void);
int  wm_popup_menu_is_open(void);
void wm_popup_menu_hover(int x, int y);
int  wm_popup_menu_click(int x, int y);

/* ========== Desktop & taskbar ========== */
void wm_set_desktop_color(uint8_t c);
void wm_set_watermark(int on);
void wm_set_muted(int muted);
int  wm_taskbar_tick(void);
int  wm_start_click(int x, int y);
int  wm_menu_is_open(void);
void wm_menu_set_open(int open);
/* Updates hover state for BOTH the Start menu and the taskbar tabs. */
void wm_menu_update_hover(int x, int y);
int  wm_menu_click(int x, int y, int *item);
int  wm_icon_at(int x, int y);
int  wm_taskbar_at(int x, int y);
int  wm_mute_at(int x, int y);
/* Draws a PNG from the VFS with 1-bit transparency */
void wm_draw_png(int x, int y, const char *vfs_path);
void wm_set_busy(int busy);

void wm_set_ghost_rect(int x, int y, int w, int h);
void wm_clear_ghost_rect(void);

/* ========== Hit testing ========== */
int  wm_window_at(int x, int y);
int  wm_titlebar_at(int x, int y);
int  wm_closebox_at(int x, int y);
int  wm_minbox_at(int x, int y);
int  wm_maxbox_at(int x, int y);
int  wm_resize_at(int x, int y);
int  wm_body_at(int x, int y);
int  wm_mouse_press(int x, int y);
void wm_mouse_release(void);
int  wm_cursor_kind_at(int x, int y);
void wm_send_input(int win, int ev, int x, int y);
int wm_consume_body_click(int x, int y);

/* ==========================================
 * SESSION PERSISTENCE API
 * ========================================== */
typedef struct {
    char title[24];
    int16_t x, y, w, h;
    uint8_t minimized;
} wm_session_win_t;

int wm_get_session(wm_session_win_t *out, int max);

/* ========== Overlays & misc ========== */
int  wm_minimize_all(int *ids, int max);
void wm_restore_all(const int *ids, int n);
int  wm_count_alive(void);
int wm_get_window_list(int *ids, char titles[][24], int max);
void wm_get_focused_title(char *buf, int max);
void wm_about_open(void);
void wm_about_close(void);
int  wm_about_is_open(void);
int  wm_about_ok_at(int x, int y);
int wm_about_closebox_at(int x, int y);
int wm_about_close_at(int x, int y);
void wm_help_open(void);
void wm_help_close(void);
int  wm_help_is_open(void);
void wm_run_open(const char *title, const char *initial);
void wm_run_close(void);
int  wm_run_is_open(void);
void wm_run_set_text(const char *s);
int  wm_run_ok_at(int x, int y);
int wm_run_cancel_at(int x, int y);
int wm_run_close_at(int x, int y);
void wm_ctx_open(int x, int y, const char **items, int count);
void wm_ctx_close(void);
int  wm_ctx_is_open(void);
int  wm_ctx_click(int x, int y);

void wm_set_icon_pos(int id, int x, int y);
void wm_get_icon_pos(int id, int *x, int *y);
int wm_get_icon_count(void);

void wm_rubberband_tick(int x, int y, int buttons);
void wm_clear_icon_selection(void);
int wm_is_icon_selected(int idx);

void wm_update_tray(void);

int wm_showdesk_at(int x, int y);

#endif /* RIGA_GFX_WM_H */