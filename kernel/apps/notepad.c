#include <api/tapioca/tapioca.h>
#include "notepad.h"

#define NP_MAX       4096
#define NP_STRIP_H   14
#define NP_STAT_H    12
#define NP_VSCROLL_W 16
#define NP_HSCROLL_H 16
#define NP_TEXT_PAD  4
#define NP_ITEM_H    14
#define NP_SEP_H     5

/* ---------- state ---------- */
static strat_win_t np_win = STRAT_WIN_INVALID;
static char np_buf[NP_MAX];
static int  np_len = 0, np_cur = 0, np_scroll = 0, np_hscroll = 0;
static int  np_dirty = 0, np_has_file = 0;
static char np_name[13] = "UNTITLED.TXT";
static int  np_menu_open = -1, np_menu_sel = -1;
static int  np_body_w = 0, np_body_h = 0;
static np_prompt_fn np_prompt = 0;
static np_help_fn   np_help_cb = 0;

/* selection + clipboard */
static int  np_sel_start = -1, np_sel_end = -1, np_dragging_text = 0;
static char np_clip[NP_MAX];
static int  np_clip_len = 0;

/* scrollbar drag */
static int np_drag_mode = 0, np_drag_start = 0, np_drag_val = 0;

/* pixel-based wrapping */
static int np_wrap_px = 200, np_wrap_on = 1;

static const char *np_file_items[5] = { "New", "Open...", "Save", "Save As...", "Exit" };
static const char *np_edit_items[4] = { "Cut", "Copy", "Paste", "Select All" };
static const char *np_help_items[2] = { "Help Topics", "About Notepad" };

#define NP_FILE_N 5
#define NP_FILE_SEP 3
#define NP_EDIT_N 4
#define NP_EDIT_SEP 2
#define NP_HELP_N 2
#define NP_HELP_SEP (-1)

typedef struct {
    int text_x, text_y, text_w, text_h;
    int rows, total_lines, max_scroll, max_hscroll;
    int vs_x, vs_y, vs_h, vthumb_h, vthumb_y;
    int hs_x, hs_y, hs_w, hthumb_w, hthumb_x;
} np_layout_t;

/* ==========================================
 * UNSAVED CHANGES GUARD & POISON PILL
 * ========================================== */
static void notepad_save_prompt_cb(int res) {
    if (res == STRAT_RES_YES) {
        if (np_has_file) {
            strat_fs_save_file(np_name, np_buf, np_len);
            np_dirty = 0;
            np_win = STRAT_WIN_INVALID; /* POISON PILL */
            strat_gui_destroy_window(np_win);
        } else {
            if (np_prompt) np_prompt(NP_PROMPT_SAVEAS, np_name);
        }
    } else if (res == STRAT_RES_NO) {
        np_win = STRAT_WIN_INVALID; /* POISON PILL */
        strat_gui_destroy_window(np_win);
    }
}

static void notepad_close_cb(void) {
    if (np_dirty) {
        strat_gui_dialog("Notepad", "Save changes to the current document?",
                         STRAT_ICON_QUESTION, STRAT_BTN_YES_NO_CANCEL, notepad_save_prompt_cb);
    } else {
        np_win = STRAT_WIN_INVALID; /* POISON PILL */
    }
}

int notepad_is_dirty(void) { return np_dirty; }

/* ---------- forward declarations ---------- */
static int  np_cell_h(void);
static void np_num_to_str(uint32_t v, char *buf);
static void np_get_sel(int *s, int *e);
static int  np_span(int i);
static int  np_line_start(int line);
static int  np_line_of(int off);
static int  np_text_width(int from, int count);
static int  np_col_at_pixel(int st, int ln, int px);
static int  np_max_line_px(void);
static void np_layout(np_layout_t *L, int x, int y, int w, int h, int follow);
static int  np_menu_width(const char **items, int count);
static void np_menu_geom(int *fx, int *fw, int *ex, int *ew, int *hx, int *hw);
static int  np_dropdown_item_at(int mx, int my, int dx, int dy, int dw, int count, int sep_after);
static void np_exec_menu(int menu, int item);
static void np_draw_menu_title(int tx, int ty, int tw, const char *label, int active);
static void np_draw_dropdown(int dx, int dy, int dw, const char **items, int count, int sep_after, int sel);
static void np_paint(int win, int x, int y, int w, int h);
static void np_input(int win, int ev, int x, int y);

/* ==========================================================
 * MEASUREMENT (Now using StratAPIoca Font Metrics!)
 * ========================================================== */
static int np_cell_h(void) { return strat_gui_font_height(); }

static void np_num_to_str(uint32_t v, char *buf) {
    char tmp[12]; int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static void np_get_sel(int *s, int *e) {
    if (np_sel_start < 0 || np_sel_end < 0 || np_sel_start == np_sel_end) { *s = -1; *e = -1; return; }
    *s = (np_sel_start < np_sel_end) ? np_sel_start : np_sel_end;
    *e = (np_sel_start < np_sel_end) ? np_sel_end : np_sel_start;
}

static int np_span(int i) {
    int take = 0, w = 0;
    if (i < 0 || i >= np_len) return 0;
    while (i + take < np_len && np_buf[i + take] != '\n') {
        if (np_wrap_on) {
            int cwid = strat_gui_char_width(np_buf[i + take]);
            if (take > 0 && w + cwid > np_wrap_px) break;
            w += cwid;
        }
        take++;
    }
    return take;
}

static int np_line_start(int line) {
    int i = 0, cur = 0;
    if (line <= 0) return 0;
    while (i < np_len && cur < line) {
        int take;
        if (np_buf[i] == '\n') { i++; cur++; continue; }
        take = np_span(i); if (take == 0) take = 1;
        i += take; cur++;
    }
    return (cur == line) ? i : -1;
}

static int np_line_of(int off) {
    int line = 0, i = 0;
    while (i < np_len) {
        if (np_buf[i] == '\n') { if (i >= off) return line; i++; line++; continue; }
        int take = np_span(i); if (take == 0) take = 1;
        if (i + take >= off) return line;
        i += take; line++;
    }
    return line;
}

static int np_text_width(int from, int count) {
    int i, w = 0;
    if (from < 0) return 0;
    for (i = 0; i < count && from + i < np_len; i++) {
        if (np_buf[from + i] == '\n') break;
        w += strat_gui_char_width(np_buf[from + i]);
    }
    return w;
}

static int np_col_at_pixel(int st, int ln, int px) {
    int i, w = 0;
    if (px <= 0) return 0;
    for (i = 0; i < ln; i++) {
        int cwid = strat_gui_char_width(np_buf[st + i]);
        if (px < w + cwid) return (px < w + cwid / 2) ? i : i + 1;
        w += cwid;
    }
    return ln;
}

static int np_max_line_px(void) {
    int i = 0, best = 0;
    while (i < np_len) {
        int take = 0, w = 0;
        if (np_buf[i] == '\n') { i++; continue; }
        while (i + take < np_len && np_buf[i + take] != '\n') {
            w += strat_gui_char_width(np_buf[i + take]); take++;
        }
        if (w > best) best = w;
        i += (take > 0) ? take : 1;
    }
    return best;
}

/* ==========================================================
 * LAYOUT
 * ========================================================== */
static void np_layout(np_layout_t *L, int x, int y, int w, int h, int follow) {
    int ch = np_cell_h(); int best, cl;
    L->text_x = x; L->text_y = y + NP_STRIP_H;
    L->text_w = w - NP_VSCROLL_W; L->text_h = h - NP_STRIP_H - NP_STAT_H - NP_HSCROLL_H;
    if (L->text_w < 16) L->text_w = 16; if (L->text_h < ch) L->text_h = ch;
    L->rows = L->text_h / ch; if (L->rows < 1) L->rows = 1;
    best = np_max_line_px();
    L->max_hscroll = best - (L->text_w - NP_TEXT_PAD * 2);
    if (L->max_hscroll < 0) L->max_hscroll = 0;
    if (np_hscroll > L->max_hscroll) np_hscroll = L->max_hscroll;
    if (np_hscroll < 0) np_hscroll = 0;
    np_wrap_px = L->text_w - NP_TEXT_PAD * 2; if (np_wrap_px < 8) np_wrap_px = 8;
    np_wrap_on = (np_hscroll == 0);
    L->total_lines = np_line_of(np_len) + 1;
    if (L->total_lines < L->rows) L->total_lines = L->rows;
    L->max_scroll = L->total_lines - L->rows; if (L->max_scroll < 0) L->max_scroll = 0;
    if (np_scroll > L->max_scroll) np_scroll = L->max_scroll;
    if (np_scroll < 0) np_scroll = 0;
    if (follow) {
        static int last_cur = -1; cl = np_line_of(np_cur);
        if (np_cur != last_cur && np_drag_mode == 0) {
            if (cl < np_scroll) np_scroll = cl;
            if (cl >= np_scroll + L->rows) np_scroll = cl - L->rows + 1;
            last_cur = np_cur;
        }
        if (np_scroll > L->max_scroll) np_scroll = L->max_scroll;
        if (np_scroll < 0) np_scroll = 0;
    }
    L->vs_x = x + w - NP_VSCROLL_W; L->vs_y = y + NP_STRIP_H;
    L->vs_h = h - NP_STRIP_H - NP_STAT_H; if (L->vs_h < 4) L->vs_h = 4;
    L->vthumb_h = (L->vs_h * L->rows) / L->total_lines;
    if (L->vthumb_h < 16) L->vthumb_h = 16; if (L->vthumb_h > L->vs_h) L->vthumb_h = L->vs_h;
    L->vthumb_y = L->vs_y + ((L->max_scroll > 0) ? ((L->vs_h - L->vthumb_h) * np_scroll) / L->max_scroll : 0);
    L->hs_x = x; L->hs_y = y + h - NP_STAT_H - NP_HSCROLL_H;
    L->hs_w = w - NP_VSCROLL_W; if (L->hs_w < 4) L->hs_w = 4;
    L->hthumb_w = (L->hs_w * L->text_w) / (L->max_hscroll + L->text_w);
    if (L->hthumb_w < 16) L->hthumb_w = 16; if (L->hthumb_w > L->hs_w) L->hthumb_w = L->hs_w;
    L->hthumb_x = L->hs_x + ((L->max_hscroll > 0) ? ((L->hs_w - L->hthumb_w) * np_hscroll) / L->max_hscroll : 0);
}

/* ==========================================================
 * MENUS
 * ========================================================== */
static int np_menu_width(const char **items, int count) {
    int i, best = 0;
    for (i = 0; i < count; i++) {
        int w = strat_gui_text_width(items[i]); if (w > best) best = w;
    }
    return best + 24;
}

static void np_menu_geom(int *fx, int *fw, int *ex, int *ew, int *hx, int *hw) {
    int a = strat_gui_text_width("File") + 16;
    int b = strat_gui_text_width("Edit") + 16;
    int c = strat_gui_text_width("Help") + 16;
    *fx = 4;                 *fw = a;
    *ex = 4 + a + 2;         *ew = b;
    *hx = 4 + a + 2 + b + 2; *hw = c;
}

static int np_dropdown_item_at(int mx, int my, int dx, int dy, int dw, int count, int sep_after) {
    int ry = my - dy, i, iy = 0;
    if (mx < dx || mx >= dx + dw) return -1; if (ry < 0) return -1;
    for (i = 0; i < count; i++) {
        if (ry >= iy && ry < iy + NP_ITEM_H) return i;
        iy += NP_ITEM_H; if (i == sep_after) iy += NP_SEP_H;
    }
    return -1;
}

static void np_exec_menu(int menu, int item) {
    int i, s, e;
    if (menu == 0) {                        /* File */
        if (item == 0) {
            const char *d = "UNTITLED.TXT";
            np_len = 0; np_buf[0] = 0; np_cur = 0; np_scroll = 0; np_hscroll = 0;
            np_dirty = 0; np_has_file = 0; np_sel_start = -1; np_sel_end = -1;
            for (i = 0; d[i]; i++) np_name[i] = d[i]; np_name[i] = 0;
        } else if (item == 1) { if (np_prompt) np_prompt(NP_PROMPT_OPEN, ""); }
        else if (item == 2) {
            if (np_has_file) { strat_fs_save_file(np_name, np_buf, np_len); np_dirty = 0; }
            else if (np_prompt) np_prompt(NP_PROMPT_SAVEAS, np_name);
        } else if (item == 3) { if (np_prompt) np_prompt(NP_PROMPT_SAVEAS, np_name); }
        else if (item == 4) { strat_win_t w = np_win; np_win = STRAT_WIN_INVALID; np_menu_open = -1; np_menu_sel = -1; strat_gui_destroy_window(w); return; }
    } else if (menu == 1) {                 /* Edit */
        np_get_sel(&s, &e);
        if (item == 0) { if (s >= 0) { np_clip_len = e - s; for (i = 0; i < np_clip_len; i++) np_clip[i] = np_buf[s + i]; np_clip[np_clip_len] = 0; for (i = s; i < np_len - (e - s); i++) np_buf[i] = np_buf[i + (e - s)]; np_len -= (e - s); np_buf[np_len] = 0; np_cur = s; np_sel_start = -1; np_sel_end = -1; np_dirty = 1; } }
        else if (item == 1) { if (s >= 0) { np_clip_len = e - s; for (i = 0; i < np_clip_len; i++) np_clip[i] = np_buf[s + i]; np_clip[np_clip_len] = 0; } }
        else if (item == 2) {
            if (np_clip_len > 0 && np_len + np_clip_len < NP_MAX - 1) {
                if (s >= 0) { for (i = s; i < np_len - (e - s); i++) np_buf[i] = np_buf[i + (e - s)]; np_len -= (e - s); np_cur = s; }
                for (i = np_len; i >= np_cur; i--) np_buf[i + np_clip_len] = np_buf[i];
                for (i = 0; i < np_clip_len; i++) np_buf[np_cur + i] = np_clip[i];
                np_len += np_clip_len; np_buf[np_len] = 0; np_cur += np_clip_len; np_sel_start = -1; np_sel_end = -1; np_dirty = 1;
            }
        } else if (item == 3) { np_sel_start = 0; np_sel_end = np_len; np_cur = np_len; }
    } else if (menu == 2) {                 /* Help */
        if (item == 0) { if (np_help_cb) np_help_cb(); }
        else if (item == 1) { strat_gui_dialog("Notepad", "Notepad - StratOS text editor", STRAT_ICON_INFO, STRAT_BTN_OK, 0); }
    }
}

static void np_draw_menu_title(int tx, int ty, int tw, const char *label, int active) {
    if (active) { strat_gui_fill_rect(tx, ty, tw, 12, STRAT_COLOR_BLUE); strat_gui_draw_text(tx + 4, ty + 2, label, STRAT_COLOR_WHITE); }
    else { strat_gui_draw_text(tx + 4, ty + 2, label, STRAT_COLOR_BLACK); }
}

static void np_draw_dropdown(int dx, int dy, int dw, const char **items, int count, int sep_after, int sel) {
    int i, iy = dy;
    int total_h = count * NP_ITEM_H + ((sep_after >= 0) ? NP_SEP_H : 0);
    strat_gui_fill_rect(dx, dy, dw, total_h, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(dx, dy, dw, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(dx, dy, 1, total_h, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(dx, dy + total_h - 1, dw, 1, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(dx + dw - 1, dy, 1, total_h, STRAT_COLOR_BLACK);
    for (i = 0; i < count; i++) {
        if (sel == i) { strat_gui_fill_rect(dx + 2, iy, dw - 4, NP_ITEM_H, STRAT_COLOR_BLUE); strat_gui_draw_text(dx + 6, iy + 3, items[i], STRAT_COLOR_WHITE); }
        else { strat_gui_draw_text(dx + 6, iy + 3, items[i], STRAT_COLOR_BLACK); }
        iy += NP_ITEM_H;
        if (i == sep_after) { strat_gui_fill_rect(dx + 2, iy + 2, dw - 4, 1, STRAT_COLOR_DARK_GREY); iy += NP_SEP_H; }
    }
}

/* ==========================================================
 * PAINT
 * ========================================================== */
static void np_paint(int win, int x, int y, int w, int h) {
    np_layout_t L; int ch = np_cell_h(); int r, c, cl, draw_x;
    int sel_s = -1, sel_e = -1; int fx, fw, ex, ew, hx, hw;
    int file_dw, edit_dw, help_dw; char linebuf[128], numbuf[12];
    int stat_y, p, q; const char *lit;
    (void)win; np_body_w = w; np_body_h = h;
    np_layout(&L, x, y, w, h, 1); np_get_sel(&sel_s, &sel_e);
    np_menu_geom(&fx, &fw, &ex, &ew, &hx, &hw);
    file_dw = np_menu_width(np_file_items, NP_FILE_N);
    edit_dw = np_menu_width(np_edit_items, NP_EDIT_N);
    help_dw = np_menu_width(np_help_items, NP_HELP_N);
    cl = np_line_of(np_cur);
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, y, w, NP_STRIP_H, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, y + NP_STRIP_H - 1, w, 1, STRAT_COLOR_DARK_GREY);
    np_draw_menu_title(x + fx, y + 1, fw, "File", np_menu_open == 0);
    np_draw_menu_title(x + ex, y + 1, ew, "Edit", np_menu_open == 1);
    np_draw_menu_title(x + hx, y + 1, hw, "Help", np_menu_open == 2);
    strat_gui_fill_rect(L.text_x, L.text_y, L.text_w, L.text_h, STRAT_COLOR_WHITE);
    draw_x = L.text_x + NP_TEXT_PAD - np_hscroll;
    for (r = 0; r < L.rows; r++) {
        int st = np_line_start(np_scroll + r); int ln, row_y, cx_pix;
        if (st < 0) break; ln = np_span(st); row_y = L.text_y + 2 + r * ch;
        if (row_y + ch > L.text_y + L.text_h) break;
        if (sel_s >= 0 && sel_e > st && sel_s < st + ln) {
            int a = (sel_s > st) ? (sel_s - st) : 0; int b = (sel_e < st + ln) ? (sel_e - st) : ln;
            int hx1 = draw_x + np_text_width(st, a); int hx2 = draw_x + np_text_width(st, b);
            if (hx1 < L.text_x) hx1 = L.text_x; if (hx2 > L.text_x + L.text_w) hx2 = L.text_x + L.text_w;
            if (hx2 > hx1) strat_gui_fill_rect(hx1, row_y, hx2 - hx1, ch, STRAT_COLOR_BLUE);
        }
        cx_pix = 0;
        for (c = 0; c < ln; c++) {
            char one[2]; int idx = st + c; int is_sel = (sel_s >= 0 && idx >= sel_s && idx < sel_e);
            int px = draw_x + cx_pix; one[0] = np_buf[idx]; one[1] = 0;
            if (px + 16 >= L.text_x && px < L.text_x + L.text_w)
                strat_gui_draw_text(px, row_y, one, is_sel ? STRAT_COLOR_WHITE : STRAT_COLOR_BLACK);
            cx_pix += strat_gui_char_width(np_buf[idx]);
            if (px > L.text_x + L.text_w) break;
        }
        if (np_scroll + r == cl) {
            int cc = np_cur - st; int caret_x;
            if (cc < 0) cc = 0; if (cc > ln) cc = ln;
            caret_x = draw_x + np_text_width(st, cc);
            if (caret_x >= L.text_x && caret_x < L.text_x + L.text_w)
                strat_gui_fill_rect(caret_x, row_y, 1, ch, STRAT_COLOR_BLACK);
        }
    }
    stat_y = y + h - NP_STAT_H;
    strat_gui_fill_rect(x, stat_y, w, NP_STAT_H, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, stat_y, w, 1, STRAT_COLOR_DARK_GREY);
    p = 0; lit = "Ln "; while (*lit && p < 100) linebuf[p++] = *lit++;
    np_num_to_str((uint32_t)(cl + 1), numbuf); for (q = 0; numbuf[q] && p < 100; q++) linebuf[p++] = numbuf[q];
    lit = ", Col "; while (*lit && p < 100) linebuf[p++] = *lit++;
    { int st = np_line_start(cl); int col = (st >= 0 && st <= np_cur) ? (np_cur - st + 1) : 1; np_num_to_str((uint32_t)col, numbuf); }
    for (q = 0; numbuf[q] && p < 100; q++) linebuf[p++] = numbuf[q];
    if (np_sel_start >= 0 && np_sel_end != np_sel_start) {
        int s, e; np_get_sel(&s, &e); lit = "  Sel "; while (*lit && p < 100) linebuf[p++] = *lit++;
        np_num_to_str((uint32_t)(e - s), numbuf); for (q = 0; numbuf[q] && p < 100; q++) linebuf[p++] = numbuf[q];
    }
    { int words = 0, in_word = 0, wi; for (wi = 0; wi < np_len; wi++) { if (np_buf[wi] > ' ') { if (!in_word) { words++; in_word = 1; } } else { in_word = 0; } }
      lit = "  |  Words: "; while (*lit && p < 110) linebuf[p++] = *lit++; np_num_to_str((uint32_t)words, numbuf); for (q = 0; numbuf[q] && p < 120; q++) linebuf[p++] = numbuf[q]; }
    linebuf[p] = 0; strat_gui_draw_text(x + 4, stat_y + 2, linebuf, STRAT_COLOR_BLACK);
    if (np_dirty) strat_gui_draw_text(x + w - 12, stat_y + 2, "*", STRAT_COLOR_RED);
    strat_gui_fill_rect(L.vs_x, L.vs_y, NP_VSCROLL_W, L.vs_h, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(L.vs_x + 2, L.vthumb_y, NP_VSCROLL_W - 4, L.vthumb_h, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(L.vs_x + 2, L.vthumb_y, NP_VSCROLL_W - 4, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(L.vs_x + 2, L.vthumb_y, 1, L.vthumb_h, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(L.vs_x + NP_VSCROLL_W - 3, L.vthumb_y, 1, L.vthumb_h, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(L.vs_x + 2, L.vthumb_y + L.vthumb_h - 1, NP_VSCROLL_W - 4, 1, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(L.hs_x, L.hs_y, L.hs_w, NP_HSCROLL_H, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(L.hthumb_x, L.hs_y + 2, L.hthumb_w, NP_HSCROLL_H - 4, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(L.hthumb_x, L.hs_y + 2, L.hthumb_w, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(L.hthumb_x, L.hs_y + 2, 1, NP_HSCROLL_H - 4, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(L.hthumb_x + L.hthumb_w - 1, L.hs_y + 2, 1, NP_HSCROLL_H - 4, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(L.hthumb_x, L.hs_y + NP_HSCROLL_H - 3, L.hthumb_w, 1, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(L.vs_x, L.hs_y, NP_VSCROLL_W, NP_HSCROLL_H, STRAT_COLOR_LIGHT_GREY);
    if (np_menu_open == 0) np_draw_dropdown(x + fx, L.text_y, file_dw, np_file_items, NP_FILE_N, NP_FILE_SEP, np_menu_sel);
    else if (np_menu_open == 1) np_draw_dropdown(x + ex, L.text_y, edit_dw, np_edit_items, NP_EDIT_N, NP_EDIT_SEP, np_menu_sel);
    else if (np_menu_open == 2) np_draw_dropdown(x + hx, L.text_y, help_dw, np_help_items, NP_HELP_N, NP_HELP_SEP, np_menu_sel);
}

/* ==========================================================
 * INPUT
 * ========================================================== */
static void np_input(int win, int ev, int x, int y) {
    np_layout_t L; int ch = np_cell_h(); int fx, fw, ex, ew, hx, hw;
    int file_dw, edit_dw, help_dw; int item, track, delta, nv;
    (void)win; np_body_w = (np_body_w > 0) ? np_body_w : 1; np_body_h = (np_body_h > 0) ? np_body_h : 1;
    np_layout(&L, 0, 0, np_body_w, np_body_h, 0);
    np_menu_geom(&fx, &fw, &ex, &ew, &hx, &hw);
    file_dw = np_menu_width(np_file_items, NP_FILE_N); edit_dw = np_menu_width(np_edit_items, NP_EDIT_N); help_dw = np_menu_width(np_help_items, NP_HELP_N);
    if (ev == STRAT_EV_MOVE) {
        if (np_drag_mode == 1) { track = L.vs_h - L.vthumb_h; if (track > 0) { delta = y - np_drag_start; nv = np_drag_val + (delta * L.max_scroll) / track; if (nv < 0) nv = 0; if (nv > L.max_scroll) nv = L.max_scroll; if (nv != np_scroll) { np_scroll = nv; strat_gui_refresh(np_win); } } return; }
        if (np_drag_mode == 2) { track = L.hs_w - L.hthumb_w; if (track > 0) { delta = x - np_drag_start; nv = np_drag_val + (delta * L.max_hscroll) / track; if (nv < 0) nv = 0; if (nv > L.max_hscroll) nv = L.max_hscroll; if (nv != np_hscroll) { np_hscroll = nv; strat_gui_refresh(np_win); } } return; }
        if (np_dragging_text) { int row = (y - NP_STRIP_H - 2) / ch + np_scroll; int st = np_line_start(row); int new_cur; if (st < 0) new_cur = np_len; else { int ln = np_span(st); int px = x - NP_TEXT_PAD + np_hscroll; new_cur = st + np_col_at_pixel(st, ln, px); } if (new_cur < 0) new_cur = 0; if (new_cur > np_len) new_cur = np_len; if (new_cur != np_cur) { np_cur = new_cur; np_sel_end = np_cur; strat_gui_refresh(np_win); } return; }
        if (np_menu_open >= 0) { int sel; if (np_menu_open == 0) sel = np_dropdown_item_at(x, y, fx, NP_STRIP_H, file_dw, NP_FILE_N, NP_FILE_SEP); else if (np_menu_open == 1) sel = np_dropdown_item_at(x, y, ex, NP_STRIP_H, edit_dw, NP_EDIT_N, NP_EDIT_SEP); else sel = np_dropdown_item_at(x, y, hx, NP_STRIP_H, help_dw, NP_HELP_N, NP_HELP_SEP); if (sel != np_menu_sel) { np_menu_sel = sel; strat_gui_refresh(np_win); } } return;
    }
    if (ev == STRAT_EV_UP) { np_drag_mode = 0; if (np_dragging_text) { np_dragging_text = 0; if (np_sel_start == np_sel_end) { np_sel_start = -1; np_sel_end = -1; } strat_gui_refresh(np_win); } return; }
    if (ev != STRAT_EV_DOWN) return;
    if (x >= L.vs_x && y >= L.vs_y && y < L.vs_y + L.vs_h) { if (y >= L.vthumb_y && y < L.vthumb_y + L.vthumb_h) { np_drag_mode = 1; np_drag_start = y; np_drag_val = np_scroll; } else if (y < L.vthumb_y) { np_scroll -= L.rows; if (np_scroll < 0) np_scroll = 0; strat_gui_refresh(np_win); } else { np_scroll += L.rows; if (np_scroll > L.max_scroll) np_scroll = L.max_scroll; strat_gui_refresh(np_win); } return; }
    if (y >= L.hs_y && y < L.hs_y + NP_HSCROLL_H && x < L.hs_w) { if (x >= L.hthumb_x && x < L.hthumb_x + L.hthumb_w) { np_drag_mode = 2; np_drag_start = x; np_drag_val = np_hscroll; } else if (x < L.hthumb_x) { np_hscroll -= L.text_w; if (np_hscroll < 0) np_hscroll = 0; strat_gui_refresh(np_win); } else { np_hscroll += L.text_w; if (np_hscroll > L.max_hscroll) np_hscroll = L.max_hscroll; strat_gui_refresh(np_win); } return; }
    if (np_menu_open >= 0) {
        if (np_menu_open == 0) item = np_dropdown_item_at(x, y, fx, NP_STRIP_H, file_dw, NP_FILE_N, NP_FILE_SEP);
        else if (np_menu_open == 1) item = np_dropdown_item_at(x, y, ex, NP_STRIP_H, edit_dw, NP_EDIT_N, NP_EDIT_SEP);
        else item = np_dropdown_item_at(x, y, hx, NP_STRIP_H, help_dw, NP_HELP_N, NP_HELP_SEP);
        if (item >= 0) { int m = np_menu_open; np_menu_open = -1; np_menu_sel = -1; np_exec_menu(m, item); if (strat_gui_window_alive(np_win)) strat_gui_refresh(np_win); return; }
        if (y < NP_STRIP_H) { if (x >= fx && x < fx + fw) { np_menu_open = 0; np_menu_sel = -1; strat_gui_refresh(np_win); return; } if (x >= ex && x < ex + ew) { np_menu_open = 1; np_menu_sel = -1; strat_gui_refresh(np_win); return; } if (x >= hx && x < hx + hw) { np_menu_open = 2; np_menu_sel = -1; strat_gui_refresh(np_win); return; } }
        np_menu_open = -1; np_menu_sel = -1; strat_gui_refresh(np_win); return;
    }
    if (y < NP_STRIP_H) { if (x >= fx && x < fx + fw) { np_menu_open = 0; np_menu_sel = -1; strat_gui_refresh(np_win); } else if (x >= ex && x < ex + ew) { np_menu_open = 1; np_menu_sel = -1; strat_gui_refresh(np_win); } else if (x >= hx && x < hx + hw) { np_menu_open = 2; np_menu_sel = -1; strat_gui_refresh(np_win); } return; }
    if (y >= NP_STRIP_H && y < L.hs_y && x < L.vs_x) {
        int row = (y - NP_STRIP_H - 2) / ch + np_scroll; int st = np_line_start(row); int new_cur;
        if (st < 0) new_cur = np_len; else { int ln = np_span(st); int px = x - NP_TEXT_PAD + np_hscroll; new_cur = st + np_col_at_pixel(st, ln, px); }
        if (new_cur < 0) new_cur = 0; if (new_cur > np_len) new_cur = np_len;
        np_cur = new_cur; np_sel_start = np_cur; np_sel_end = np_cur; np_dragging_text = 1; strat_gui_refresh(np_win);
    }
}

/* ==========================================================
 * PUBLIC API
 * ========================================================== */
void notepad_init(np_prompt_fn prompt, np_help_fn help) { np_prompt = prompt; np_help_cb = help; }
int notepad_win(void) { return np_win; }

void notepad_launch(void) {
    if (strat_gui_window_alive(np_win)) { strat_gui_focus_window(np_win); return; }
    np_win = strat_gui_create_window("Notepad", 320, 240);
    if (np_win == STRAT_WIN_INVALID) return;
    strat_gui_set_content_handler(np_win, np_paint);
    strat_gui_set_input_handler(np_win, np_input);
    strat_gui_set_close_handler(np_win, notepad_close_cb);
    strat_gui_set_cursor(np_win, STRAT_CURSOR_IBEAM);
    strat_gui_refresh(np_win);
}

void notepad_key(char kc) {
    int i, s, e;
    if (!strat_gui_window_alive(np_win)) return;
    np_get_sel(&s, &e);
    if (kc == 0x10) { if (np_cur > 0) np_cur--; np_sel_start = -1; np_sel_end = -1; }
    else if (kc == 0x11) { if (np_cur < np_len) np_cur++; np_sel_start = -1; np_sel_end = -1; }
    else if (kc == 0x14) { int st = np_line_start(np_line_of(np_cur)); np_cur = (st >= 0) ? st : 0; np_sel_start = -1; np_sel_end = -1; }
    else if (kc == 0x15) { int st = np_line_start(np_line_of(np_cur)); if (st >= 0) np_cur = st + np_span(st); np_sel_start = -1; np_sel_end = -1; }
    else if (kc == 0x12 || kc == 0x13) {
        int line = np_line_of(np_cur); int st = np_line_start(line); int colpx = (st >= 0) ? np_text_width(st, np_cur - st) : 0;
        int tgt = (kc == 0x12) ? line - 1 : line + 1; int ns; if (tgt < 0) tgt = 0; ns = np_line_start(tgt);
        if (ns >= 0) { int ln = np_span(ns); np_cur = ns + np_col_at_pixel(ns, ln, colpx); }
        np_sel_start = -1; np_sel_end = -1;
    }
    else if (kc == 8) {
        if (s >= 0) { for (i = s; i < np_len - (e - s); i++) np_buf[i] = np_buf[i + (e - s)]; np_len -= (e - s); np_cur = s; np_dirty = 1; np_sel_start = -1; np_sel_end = -1; }
        else if (np_cur > 0) { for (i = np_cur - 1; i < np_len; i++) np_buf[i] = np_buf[i + 1]; np_len--; np_cur--; np_dirty = 1; }
    }
    else if (kc == 0x17) { if (np_has_file) { strat_fs_save_file(np_name, np_buf, np_len); np_dirty = 0; } else if (np_prompt) np_prompt(NP_PROMPT_SAVEAS, np_name); }
    else if (kc == 0x18) { if (np_prompt) np_prompt(NP_PROMPT_OPEN, ""); }
    else if (kc == 0x19) {
        const char *d = "UNTITLED.TXT"; np_len = 0; np_buf[0] = 0; np_cur = 0; np_scroll = 0; np_hscroll = 0;
        np_dirty = 0; np_has_file = 0; np_sel_start = -1; np_sel_end = -1;
        for (i = 0; d[i]; i++) np_name[i] = d[i]; np_name[i] = 0;
    }
    else if (kc == '\n' || kc >= ' ') {
        if (s >= 0) { for (i = s; i < np_len - (e - s); i++) np_buf[i] = np_buf[i + (e - s)]; np_len -= (e - s); np_cur = s; np_sel_start = -1; np_sel_end = -1; }
        if (np_len < NP_MAX - 1) { for (i = np_len; i > np_cur; i--) np_buf[i] = np_buf[i - 1]; np_buf[np_cur++] = kc; np_len++; np_buf[np_len] = 0; np_dirty = 1; }
    }
    strat_gui_refresh(np_win);
}

void notepad_paste(const char *text) { int i; for (i = 0; text && text[i]; i++) notepad_key(text[i]); }

void notepad_load(const char *name) {
    int n, i;
    notepad_launch(); if (!strat_gui_window_alive(np_win)) return;
    n = strat_fs_load_file(name, np_buf, NP_MAX - 1);
    if (n < 0) n = 0; np_len = n; np_buf[np_len] = 0;
    np_cur = 0; np_scroll = 0; np_hscroll = 0; np_dirty = 0; np_has_file = 1; np_sel_start = -1; np_sel_end = -1;
    for (i = 0; name[i] && i < 12; i++) np_name[i] = name[i]; np_name[i] = 0;
    strat_gui_refresh(np_win); strat_gui_focus_window(np_win);
}

void notepad_save_as(const char *name) {
    int i; if (!name || !name[0]) return; if (!strat_gui_window_alive(np_win)) return;
    for (i = 0; name[i] && i < 12; i++) np_name[i] = name[i]; np_name[i] = 0;
    strat_fs_save_file(np_name, np_buf, np_len); np_dirty = 0; np_has_file = 1;
    strat_gui_refresh(np_win); strat_gui_focus_window(np_win);
}

int notepad_escape(void) {
    if (np_menu_open >= 0 && strat_gui_window_alive(np_win)) {
        np_menu_open = -1; np_menu_sel = -1; strat_gui_refresh(np_win); return 1;
    }
    return 0;
}