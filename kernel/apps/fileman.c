#include <types.h>
#include <api/tapioca/tapioca.h>
#include <core/term.h>
#include "notepad.h"
#include "paint.h"
#include "fileman.h"

extern volatile uint32_t pit_ticks;

#define FM_MAX 32

static strat_win_t fm_win = STRAT_WIN_INVALID;
static int fbtn_run = -1, fbtn_refresh = -1;
static int mbtn_save = -1, mbtn_tile = -1, mbtn_casc = -1;
static int mbtn_about = -1, mbtn_quit = -1;

static char fm_names[FM_MAX][13];
static int fm_count = 0;
static int fm_loaded = 0;
static int fm_sel = -1;

static uint32_t fm_last_ms = 0;
static int fm_last_row = -1;
static uint8_t dup_buf[32768];

static const char *fm_ctx_items[4] = { "Open", "Rename", "Delete", "Duplicate" };
static fm_prompt_fn prompt_fn = 0;
static fm_quit_fn   quit_fn = 0;

void fileman_init(fm_prompt_fn prompt, fm_quit_fn quit) {
    prompt_fn = prompt;
    quit_fn = quit;
}

strat_win_t fileman_win(void) { return fm_win; }

static uint32_t fm_now_ms(void) { return pit_ticks * 10; }

static void fm_num(uint32_t v, char *buf) {
    char tmp[12]; int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static void fm_refresh(void) {
    fm_count = strat_fs_list_names(".", fm_names, FM_MAX);
    fm_loaded = 1;
    fm_sel = -1;
    if (strat_gui_window_alive(fm_win)) strat_gui_refresh(fm_win);
}

static int name_is_txt(const char *n) {
    int l = 0;
    while (n[l]) l++;
    return (l > 4 && n[l - 4] == '.' &&
        (n[l - 3] == 'T' || n[l - 3] == 't') &&
        (n[l - 2] == 'X' || n[l - 2] == 'x') &&
        (n[l - 1] == 'T' || n[l - 1] == 't'));
}

static void fm_open(int row) {
    const char *n = fm_names[row];
    if (name_is_txt(n)) {
        notepad_launch();
        notepad_load(n);
        strat_gui_focus_window(notepad_win());
    } else {
        term_run(n);
        if (term_window() >= 0) {
            strat_gui_refresh(term_window());
            strat_gui_focus_window(term_window());
        }
    }
}

static void fm_paint(strat_win_t win, int x, int y, int w, int h) {
    char buf[12];
    int i;
    (void)win;
    if (!fm_loaded) {
        fm_count = strat_fs_list_names(".", fm_names, FM_MAX);
        fm_loaded = 1;
    }
    
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    strat_gui_draw_text(x + 6, y + 4, "DISK:", STRAT_COLOR_DARK_GREY);
    fm_num((uint32_t)fm_count, buf);
    strat_gui_draw_text(x + 40, y + 4, buf, STRAT_COLOR_DARK_GREY);
    
    for (i = 0; i < fm_count; i++) {
        int ry = y + 16 + i * 10;
        if (ry + 10 > y + h) break;
        if (i == fm_sel) {
            strat_gui_fill_rect(x + 2, ry, w - 4, 10, STRAT_COLOR_BLUE);
            strat_gui_draw_text(x + 6, ry + 1, fm_names[i], STRAT_COLOR_WHITE);
        } else {
            strat_gui_draw_text(x + 6, ry + 1, fm_names[i], STRAT_COLOR_BLACK);
        }
    }
}

static void fm_input(strat_win_t win, int ev, int x, int y) {
    (void)win;
    if (ev != STRAT_EV_DOWN) return;
    if (y >= 16) {
        int row = (y - 16) / 10;
        if (row >= 0 && row < fm_count) {
            uint32_t t = fm_now_ms();
            fm_sel = row;
            if (row == fm_last_row && (t - fm_last_ms) < 400) {
                fm_open(row);
                fm_last_row = -1;
            } else {
                fm_last_row = row;
                fm_last_ms = t;
            }
            strat_gui_refresh(fm_win);
        }
    }
}

void fileman_rename_to(const char *newname) {
    if (fm_sel < 0 || fm_sel >= fm_count) return;
    if (!newname || !newname[0]) return;
    strat_fs_rename(fm_names[fm_sel], newname);
    fm_refresh();
}

void fileman_ctx_action(int item) {
    if (fm_sel < 0 || fm_sel >= fm_count) return;
    if (item == 0) {
        fm_open(fm_sel);
    } else if (item == 1) {
        if (prompt_fn) prompt_fn(FM_PROMPT_RENAME, fm_names[fm_sel]);
    } else if (item == 2) {
        strat_fs_delete(fm_names[fm_sel]);
        fm_refresh();
    } else if (item == 3) {
        int n = strat_fs_load_file(fm_names[fm_sel], dup_buf, sizeof dup_buf);
        char dn[13];
        int i, j = 0;
        const char *dot = 0;
        if (n < 0) return;
        for (i = 0; i < 6 && fm_names[fm_sel][i] && fm_names[fm_sel][i] != '.'; i++) dn[j++] = fm_names[fm_sel][i];
        dn[j++] = 'C'; dn[j++] = 'P'; dn[j++] = 'Y';
        for (i = 0; fm_names[fm_sel][i]; i++) if (fm_names[fm_sel][i] == '.') dot = &fm_names[fm_sel][i];
        if (dot) for (i = 0; dot[i] && j < 12; i++) dn[j++] = dot[i];
        dn[j] = 0;
        strat_fs_save_file(dn, dup_buf, n);
        fm_refresh();
    }
}

int fileman_right_click(int x, int y) {
    int cx, cy, cw, ch, row;
    strat_gui_get_client_rect(fm_win, &cx, &cy, &cw, &ch);
    row = (y - (cy + 16)) / 10;
    if (row < 0 || row >= fm_count) return 0;
    fm_sel = row;
    strat_gui_refresh(fm_win);
    strat_gui_ctx_open(x, y, fm_ctx_items, 4);
    return 1;
}

void fileman_launch(void) {
    if (strat_gui_window_alive(fm_win)) { strat_gui_focus_window(fm_win); return; }
    fm_loaded = 0;
    fm_sel = -1;
    
    fm_win = strat_gui_create_window("StratOS Explorer", 420, 120, 220, 250);
    strat_gui_set_content_handler(fm_win, fm_paint);
    strat_gui_set_input_handler(fm_win, fm_input);
    
    strat_gui_set_chrome(fm_win, 16, 24);
    strat_gui_set_min_size(fm_win, 200, 150);
    
    mbtn_save  = strat_gui_add_button(fm_win, 4,   16, 38, 16, "SAVE");
    mbtn_tile  = strat_gui_add_button(fm_win, 46,  16, 38, 16, "TILE");
    mbtn_casc  = strat_gui_add_button(fm_win, 88,  16, 38, 16, "CASC");
    mbtn_about = strat_gui_add_button(fm_win, 130, 16, 38, 16, "ABOUT");
    mbtn_quit  = strat_gui_add_button(fm_win, 172, 16, 38, 16, "QUIT");
    
    fbtn_run     = strat_gui_add_button_anchor(fm_win, 8, 6, 44, 16, "RUN", STRAT_ANCHOR_BL);
    fbtn_refresh = strat_gui_add_button_anchor(fm_win, 8, 6, 62, 16, "REFRESH", STRAT_ANCHOR_BR);
    
    fm_refresh();
}

int fileman_button_hit(int id) {
    if (id == fbtn_refresh) { fm_refresh(); return 1; }
    if (id == fbtn_run) {
        if (fm_sel >= 0 && fm_sel < fm_count) fm_open(fm_sel);
        return 1;
    }
    if (id == mbtn_save) { paint_save_dat(); return 1; }
    if (id == mbtn_tile) { strat_gui_tile(); return 1; }
    if (id == mbtn_casc) { strat_gui_cascade(); return 1; }
    if (id == mbtn_about) { strat_gui_about(); return 1; }
    if (id == mbtn_quit) { if (quit_fn) quit_fn(); return 1; }
    return 0;
}