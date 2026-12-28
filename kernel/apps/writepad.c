#include "writepad.h"
#include <api/tapioca/tapioca.h>
#include <graphics/ttf.h> /* Pure math/rasterizer library */

#define WP_MENU_H    16
#define WP_TOOLBAR_H 28
#define WP_TEXT_PAD  12
#define WP_STATUS_H  16
#define WP_SB_W      14
#define WP_TB_BTN_W  24
#define WP_TB_BTN_H  20
#define WP_MARGIN    20

/* ========== RICH TEXT DOCUMENT MODEL ========== */
typedef struct {
    char c;
    uint8_t size;   /* 12, 16, 24, 32 */
    uint8_t style;  /* 1 = Bold, 2 = Italic */
    uint8_t align;  /* 0 = Left, 1 = Center, 2 = Right */
} wp_char_t;

strat_win_t wp_win = STRAT_WIN_INVALID;
static strat_ttf_font_t wp_font;
static int wp_font_loaded = 0;
static uint8_t wp_glyph_buf[256 * 256];
static wp_char_t wp_doc[4096];
static int wp_doc_len = 0;
static int wp_cursor = 0;
static int wp_sel_start = -1;
static int wp_sel_end = -1;
static char wp_clip[4096];
static wp_prompt_fn wp_prompt = 0;
static int wp_menu_open = -1;

/* Current Typing Attributes */
static uint8_t wp_cur_size = 24;
static uint8_t wp_cur_style = 0;
static uint8_t wp_cur_align = 0;

/* Native Scrollbar State */
static int wp_scroll_top = 0;
static int wp_max_scroll = 0;
static int wp_client_w = 0, wp_client_h = 0;
static int wp_sb_drag = 0, wp_sb_drag_y = 0, wp_sb_drag_top = 0;

/* Statically allocated font buffer to avoid kernel heap fragmentation */
static uint8_t wp_font_raw[512 * 1024]; 

/* ========== AUTOMATIC WORD WRAP LAYOUT ENGINE ========== */
typedef struct {
    int start, end, width, y, height;
    uint8_t align; 
} wp_line_t;

static wp_line_t wp_lines[1024];
static int wp_num_lines = 0;

static void wp_compute_layout(int wrap_width) {
    wp_num_lines = 0;
    int i = 0;
    int current_y = 0;
    while (i <= wp_doc_len && wp_num_lines < 1023) {
        uint8_t para_align = (i < wp_doc_len) ? wp_doc[i].align : wp_cur_align;
        int para_end = i;
        while (para_end < wp_doc_len && wp_doc[para_end].c != '\n') para_end++;

        while (i < para_end && wp_num_lines < 1023) {
            int line_start = i;
            int line_w = 0;
            int last_space = -1;
            int line_h = 24;
            while (i < para_end) {
                if (wp_doc[i].c == ' ') last_space = i;
                uint16_t glyph_idx = strat_ttf_get_glyph_index(&wp_font, (uint8_t)wp_doc[i].c);
                strat_ttf_glyph_metrics_t metrics;
                strat_ttf_rasterize(&wp_font, glyph_idx, wp_doc[i].size, wp_glyph_buf, &metrics);
                int advance_px = (metrics.advance * wp_doc[i].size) / wp_font.units_per_em;
                int char_h = wp_doc[i].size + 4;
                if (char_h > line_h) line_h = char_h;
                if (line_w + advance_px > wrap_width && i > line_start) {
                    if (last_space >= line_start) i = last_space + 1;
                    break;
                }
                line_w += advance_px;
                i++;
            }
            wp_lines[wp_num_lines].start = line_start;
            wp_lines[wp_num_lines].end = i;
            wp_lines[wp_num_lines].width = line_w;
            wp_lines[wp_num_lines].y = current_y;
            wp_lines[wp_num_lines].height = line_h;
            wp_lines[wp_num_lines].align = para_align;
            wp_num_lines++;
            current_y += line_h;
        }
        if (i == para_end && i < wp_doc_len) {
            wp_lines[wp_num_lines].start = i;
            wp_lines[wp_num_lines].end = i + 1;
            wp_lines[wp_num_lines].width = 0;
            wp_lines[wp_num_lines].y = current_y;
            wp_lines[wp_num_lines].height = 24;
            wp_lines[wp_num_lines].align = para_align;
            wp_num_lines++;
            current_y += 24;
            i++;
        } else if (i == para_end && i == wp_doc_len) {
            break;
        }
    }
}

static const char *wp_menu_file[] = { "New", "Open...", "Save", "Save As...", "Exit" };
static const char *wp_menu_edit[] = { "Cut", "Copy", "Paste", "Select All" };
extern volatile uint32_t pit_ticks;

strat_win_t writepad_win(void) { return wp_win; }
static void wp_close_cb(void) { wp_win = STRAT_WIN_INVALID; }
void writepad_init(wp_prompt_fn prompt) { wp_prompt = prompt; }

/* ========== TOOLBAR BUTTON DRAWING ========== */
static void draw_tb_btn(int rx, int ry, const char *label, int active) {
    if (active) {
        strat_gui_fill_rect(rx, ry, WP_TB_BTN_W, WP_TB_BTN_H, STRAT_COLOR_DARK_GREY);
        strat_gui_fill_rect(rx, ry, WP_TB_BTN_W, 1, STRAT_COLOR_BLACK);
        strat_gui_fill_rect(rx, ry, 1, WP_TB_BTN_H, STRAT_COLOR_BLACK);
        strat_gui_fill_rect(rx, ry + WP_TB_BTN_H - 1, WP_TB_BTN_W, 1, STRAT_COLOR_WHITE);
        strat_gui_fill_rect(rx + WP_TB_BTN_W - 1, ry, 1, WP_TB_BTN_H, STRAT_COLOR_WHITE);
        strat_gui_draw_text(rx + 6, ry + 6, label, STRAT_COLOR_WHITE);
    } else {
        strat_gui_fill_rect(rx, ry, WP_TB_BTN_W, WP_TB_BTN_H, STRAT_COLOR_LIGHT_GREY);
        strat_gui_fill_rect(rx, ry, WP_TB_BTN_W, 1, STRAT_COLOR_WHITE);
        strat_gui_fill_rect(rx, ry, 1, WP_TB_BTN_H, STRAT_COLOR_WHITE);
        strat_gui_fill_rect(rx, ry + WP_TB_BTN_H - 1, WP_TB_BTN_W, 1, STRAT_COLOR_BLACK);
        strat_gui_fill_rect(rx + WP_TB_BTN_W - 1, ry, 1, WP_TB_BTN_H, STRAT_COLOR_BLACK);
        strat_gui_draw_text(rx + 6, ry + 6, label, STRAT_COLOR_BLACK);
    }
}

static void wp_menu_dispatch(int item) {
    int m = wp_menu_open;
    wp_menu_open = -1;
    if (m == 0) {
        if (item == 0) {
            wp_doc_len = 0; wp_cursor = 0; wp_scroll_top = 0;
            wp_sel_start = -1; wp_sel_end = -1;
            strat_gui_refresh(wp_win);
        }
        else if (item == 1) { if (wp_prompt) wp_prompt(WP_MODE_OPEN, ""); }
        else if (item == 2) { writepad_save("DOC.WRP"); }
        else if (item == 3) { if (wp_prompt) wp_prompt(WP_MODE_SAVE, ""); }
        else if (item == 4) { strat_gui_destroy_window(wp_win); }
    } else if (m == 1) {
        if (item == 0) writepad_cut(wp_clip, 4096);
        else if (item == 1) writepad_copy(wp_clip, 4096);
        else if (item == 2) writepad_paste(wp_clip);
        else if (item == 3) writepad_select_all();
    }
    strat_gui_refresh(wp_win);
}

static void wp_paint(int win, int x, int y, int w, int h) {
    (void)win;
    wp_client_w = w; wp_client_h = h;
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    int file_w = strat_gui_text_width("File") + 16;
    int edit_w = strat_gui_text_width("Edit") + 16;

    /* 1. MENU STRIP */
    strat_gui_fill_rect(x, y, w, WP_MENU_H, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, y + WP_MENU_H - 1, w, 1, STRAT_COLOR_DARK_GREY);
    int tx = x + 4;
    if (wp_menu_open == 0) { strat_gui_fill_rect(tx, y + 1, file_w, WP_MENU_H - 2, STRAT_COLOR_BLUE); strat_gui_draw_text(tx + 8, y + 3, "File", STRAT_COLOR_WHITE); }
    else strat_gui_draw_text(tx + 8, y + 3, "File", STRAT_COLOR_BLACK);
    tx += file_w;
    if (wp_menu_open == 1) { strat_gui_fill_rect(tx, y + 1, edit_w, WP_MENU_H - 2, STRAT_COLOR_BLUE); strat_gui_draw_text(tx + 8, y + 3, "Edit", STRAT_COLOR_WHITE); }
    else strat_gui_draw_text(tx + 8, y + 3, "Edit", STRAT_COLOR_BLACK);

    /* 2. FORMATTING TOOLBAR */
    int tb_y = y + WP_MENU_H;
    strat_gui_fill_rect(x, tb_y, w, WP_TOOLBAR_H, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, tb_y + WP_TOOLBAR_H - 1, w, 1, STRAT_COLOR_DARK_GREY);
    int bx = x + 8;
    int by = tb_y + 4;
    draw_tb_btn(bx, by, "B", wp_cur_style & 1); bx += WP_TB_BTN_W + 4;
    draw_tb_btn(bx, by, "I", wp_cur_style & 2); bx += WP_TB_BTN_W + 8;
    strat_gui_fill_rect(bx, by, 1, WP_TB_BTN_H, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(bx + 1, by, 1, WP_TB_BTN_H, STRAT_COLOR_WHITE);
    bx += 8;
    draw_tb_btn(bx, by, "12", wp_cur_size == 12); bx += WP_TB_BTN_W + 4;
    draw_tb_btn(bx, by, "24", wp_cur_size == 24); bx += WP_TB_BTN_W + 4;
    draw_tb_btn(bx, by, "32", wp_cur_size == 32); bx += WP_TB_BTN_W + 8;
    strat_gui_fill_rect(bx, by, 1, WP_TB_BTN_H, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(bx + 1, by, 1, WP_TB_BTN_H, STRAT_COLOR_WHITE);
    bx += 8;
    draw_tb_btn(bx, by, "L", wp_cur_align == 0); bx += WP_TB_BTN_W + 4;
    draw_tb_btn(bx, by, "C", wp_cur_align == 1); bx += WP_TB_BTN_W + 4;
    draw_tb_btn(bx, by, "R", wp_cur_align == 2);

    /* 3. STATUS BAR */
    int status_y = y + h - WP_STATUS_H;
    strat_gui_fill_rect(x, status_y, w, WP_STATUS_H, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, status_y, w, 1, STRAT_COLOR_DARK_GREY);

    /* 4. PAPER AREA & VERTICAL SCROLLBAR */
    int paper_y = y + WP_MENU_H + WP_TOOLBAR_H + WP_TEXT_PAD;
    int paper_h = h - WP_MENU_H - WP_TOOLBAR_H - WP_TEXT_PAD - WP_STATUS_H;
    int paper_w = w - WP_SB_W;

    strat_gui_fill_rect(x, paper_y, paper_w, paper_h, STRAT_COLOR_WHITE);
    int sb_x = x + paper_w;
    int sb_y = paper_y;
    int sb_h = paper_h;

    if (!wp_font_loaded) {
        strat_gui_draw_text(x + 50, paper_y + 20, "Error: No TTF font loaded.", STRAT_COLOR_RED);
        return;
    }

    wp_compute_layout(paper_w - (WP_MARGIN * 2));
    int sel_s = -1, sel_e = -1;
    if (wp_sel_start >= 0 && wp_sel_end >= 0 && wp_sel_start != wp_sel_end) {
        sel_s = (wp_sel_start < wp_sel_end) ? wp_sel_start : wp_sel_end;
        sel_e = (wp_sel_start < wp_sel_end) ? wp_sel_end : wp_sel_start;
    }
    int caret_x = x + WP_MARGIN;
    int caret_y = paper_y + 10 - wp_scroll_top;
    int caret_h = 24;

    for (int ln = 0; ln < wp_num_lines; ln++) {
        int line_y = paper_y + 10 + wp_lines[ln].y - wp_scroll_top;
        int line_h = wp_lines[ln].height;
        int line_w = wp_lines[ln].width;
        uint8_t align = wp_lines[ln].align;
        int available_w = paper_w - (WP_MARGIN * 2);
        int cursor_x = x + WP_MARGIN;

        if (align == 1 && line_w < available_w) cursor_x += (available_w - line_w) / 2;
        else if (align == 2 && line_w < available_w) cursor_x += (available_w - line_w);

        if (line_y + line_h < paper_y) continue;
        if (line_y > paper_y + paper_h) break;

        for (int j = wp_lines[ln].start; j < wp_lines[ln].end; j++) {
            if (wp_doc[j].c == '\n') continue; 
            uint16_t glyph_idx = strat_ttf_get_glyph_index(&wp_font, (uint8_t)wp_doc[j].c);
            strat_ttf_glyph_metrics_t metrics;
            strat_ttf_rasterize(&wp_font, glyph_idx, wp_doc[j].size, wp_glyph_buf, &metrics);
            int advance_px = (metrics.advance * wp_doc[j].size) / wp_font.units_per_em;
            int is_sel = (sel_s >= 0 && j >= sel_s && j < sel_e);

            if (is_sel) {
                int bg_y = line_y;
                int bg_h = line_h;
                if (bg_y < paper_y) { bg_h -= (paper_y - bg_y); bg_y = paper_y; }
                if (bg_y + bg_h > paper_y + paper_h) bg_h = paper_y + paper_h - bg_y;
                if (bg_h > 0) strat_gui_fill_rect(cursor_x, bg_y, advance_px, bg_h, STRAT_COLOR_BLUE);
            }

            if (metrics.width > 0 && metrics.height > 0) {
                int draw_x = cursor_x + metrics.x_offset;
                int draw_y = line_y + line_h - 4 - metrics.y_offset;
                int bold = (wp_doc[j].style & 1);
                int italic = (wp_doc[j].style & 2);

                for (int row = 0; row < metrics.height; row++) {
                    int shear = italic ? (metrics.height - row) / 4 : 0;
                    for (int col = 0; col < metrics.width; col++) {
                        uint8_t alpha = wp_glyph_buf[row * metrics.width + col];
                        if (alpha > 16) {
                            int px = draw_x + col + shear;
                            int py = draw_y + row;
                            if (px >= x && px < x + paper_w && py >= paper_y && py < paper_y + paper_h) {
                                if (is_sel) {
                                    if (alpha > 128) strat_gui_put_pixel(px, py, STRAT_COLOR_WHITE);
                                } else {
                                    /* TRUE 24-BIT HIGH COLOR ANTI-ALIASING */
                                    uint8_t gray_val = 255 - alpha;
                                    uint32_t text_col = ((uint32_t)gray_val << 16) | ((uint32_t)gray_val << 8) | gray_val;
                                    strat_gui_put_pixel(px, py, text_col);
                                }
                                if (bold && px + 1 < x + paper_w) {
                                    if (is_sel) {
                                        if (alpha > 128) strat_gui_put_pixel(px + 1, py, STRAT_COLOR_WHITE);
                                    } else {
                                        uint8_t gray_val = 255 - alpha;
                                        uint32_t text_col = ((uint32_t)gray_val << 16) | ((uint32_t)gray_val << 8) | gray_val;
                                        strat_gui_put_pixel(px + 1, py, text_col);
                                    }
                                }
                            }
                        }
                    }
                }
            }
            if (j == wp_cursor) { caret_x = cursor_x; caret_y = line_y; caret_h = line_h; }
            cursor_x += advance_px;
        }
        if (wp_cursor == wp_lines[ln].end) { caret_x = cursor_x; caret_y = line_y; caret_h = line_h; }
    }

    if (wp_cursor == wp_doc_len && wp_num_lines > 0) {
        int ln = wp_num_lines - 1;
        int line_w = wp_lines[ln].width;
        uint8_t align = wp_lines[ln].align;
        int available_w = paper_w - (WP_MARGIN * 2);
        caret_x = x + WP_MARGIN;
        if (align == 1 && line_w < available_w) caret_x += (available_w - line_w) / 2;
        else if (align == 2 && line_w < available_w) caret_x += (available_w - line_w);
        caret_x += line_w;
        caret_y = paper_y + 10 + wp_lines[ln].y - wp_scroll_top;
        caret_h = wp_lines[ln].height;
    }

    if ((pit_ticks / 50) % 2 == 0) {
        if (caret_y >= paper_y && caret_y < paper_y + paper_h) {
            if (caret_x >= x && caret_x < x + paper_w) {
                strat_gui_fill_rect(caret_x, caret_y, 2, caret_h, STRAT_COLOR_BLACK);
            }
        }
    }

    int total_h = (wp_num_lines > 0) ? (wp_lines[wp_num_lines - 1].y + wp_lines[wp_num_lines - 1].height + 20) : 0;
    wp_max_scroll = total_h - paper_h;
    if (wp_max_scroll < 0) wp_max_scroll = 0;
    if (wp_scroll_top > wp_max_scroll) wp_scroll_top = wp_max_scroll;
    if (caret_y < paper_y + 10) { wp_scroll_top -= (paper_y + 10 - caret_y); if (wp_scroll_top < 0) wp_scroll_top = 0; }
    else if (caret_y + caret_h > paper_y + paper_h - 10) { wp_scroll_top += (caret_y + caret_h - (paper_y + paper_h - 10)); if (wp_scroll_top > wp_max_scroll) wp_scroll_top = wp_max_scroll; }

    strat_gui_fill_rect(sb_x, sb_y, WP_SB_W, sb_h, STRAT_COLOR_DARK_GREY);
    int thumb_h = sb_h, thumb_y = sb_y;
    if (wp_max_scroll > 0) {
        thumb_h = (sb_h * paper_h) / (wp_max_scroll + paper_h);
        if (thumb_h < 16) thumb_h = 16; if (thumb_h > sb_h) thumb_h = sb_h;
        thumb_y = sb_y + ((sb_h - thumb_h) * wp_scroll_top) / wp_max_scroll;
    }
    strat_gui_fill_rect(sb_x + 1, thumb_y, WP_SB_W - 2, thumb_h, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(sb_x + 1, thumb_y, WP_SB_W - 2, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(sb_x + 1, thumb_y, 1, thumb_h, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(sb_x + WP_SB_W - 2, thumb_y, 1, thumb_h, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(sb_x + 1, thumb_y + thumb_h - 1, WP_SB_W - 2, 1, STRAT_COLOR_BLACK);

    int line = 1, col = 1, words = 0, in_word = 0;
    for (int i = 0; i < wp_cursor; i++) { if (wp_doc[i].c == '\n') { line++; col = 1; } else { col++; } }
    for (int i = 0; i < wp_doc_len; i++) { if (wp_doc[i].c > ' ') { if (!in_word) { words++; in_word = 1; } } else { in_word = 0; } }
    
    char status[64]; int p = 0;
    const char *s1 = "Ln "; while (*s1 && p < 50) status[p++] = *s1++;
    int tmp = line; if (tmp >= 10) status[p++] = '0' + (tmp / 10); status[p++] = '0' + (tmp % 10);
    status[p++] = ','; status[p++] = ' ';
    s1 = "Col "; while (*s1 && p < 50) status[p++] = *s1++;
    tmp = col; if (tmp >= 100) status[p++] = '0' + (tmp / 100); if (tmp >= 10) status[p++] = '0' + ((tmp / 10) % 10); status[p++] = '0' + (tmp % 10);
    status[p++] = ' '; status[p++] = '|'; status[p++] = ' ';
    s1 = "Words: "; while (*s1 && p < 50) status[p++] = *s1++;
    tmp = words; if (tmp >= 100) status[p++] = '0' + (tmp / 100); if (tmp >= 10) status[p++] = '0' + ((tmp / 10) % 10); status[p++] = '0' + (tmp % 10);
    status[p] = 0;
    strat_gui_draw_text(x + 8, status_y + 4, status, STRAT_COLOR_BLACK);
}

static int wp_hit_test(int click_x, int click_y, int paper_x, int paper_w) {
    int best_idx = wp_doc_len;
    for (int ln = 0; ln < wp_num_lines; ln++) {
        int line_y = WP_MENU_H + WP_TOOLBAR_H + WP_TEXT_PAD + 10 + wp_lines[ln].y - wp_scroll_top;
        int line_h = wp_lines[ln].height;
        if (click_y >= line_y && click_y < line_y + line_h) {
            int line_w = wp_lines[ln].width;
            uint8_t align = wp_lines[ln].align;
            int available_w = paper_w - (WP_MARGIN * 2);
            int cursor_x = paper_x + WP_MARGIN;
            if (align == 1 && line_w < available_w) cursor_x += (available_w - line_w) / 2;
            else if (align == 2 && line_w < available_w) cursor_x += (available_w - line_w);
            int best_x_dist = 0x7FFFFFFF;
            int line_best_idx = wp_lines[ln].start;
            for (int j = wp_lines[ln].start; j < wp_lines[ln].end; j++) {
                if (wp_doc[j].c == '\n') { line_best_idx = j; break; }
                uint16_t glyph_idx = strat_ttf_get_glyph_index(&wp_font, (uint8_t)wp_doc[j].c);
                strat_ttf_glyph_metrics_t metrics;
                strat_ttf_rasterize(&wp_font, glyph_idx, wp_doc[j].size, wp_glyph_buf, &metrics);
                int advance_px = (metrics.advance * wp_doc[j].size) / wp_font.units_per_em;
                int char_mid = cursor_x + (advance_px / 2);
                int x_dist = click_x - char_mid;
                if (x_dist < 0) x_dist = -x_dist;
                if (x_dist < best_x_dist) {
                    best_x_dist = x_dist;
                    line_best_idx = (click_x < char_mid) ? j : j + 1;
                }
                cursor_x += advance_px;
            }
            return line_best_idx;
        }
    }
    return best_idx;
}

static void wp_input(int win, int ev, int x, int y) {
    (void)win;
    int file_w = strat_gui_text_width("File") + 16;
    int edit_w = strat_gui_text_width("Edit") + 16;
    int sb_w = WP_SB_W;
    int paper_w = wp_client_w - sb_w;
    int paper_h = wp_client_h - WP_MENU_H - WP_TOOLBAR_H - WP_TEXT_PAD - WP_STATUS_H;
    int paper_y = WP_MENU_H + WP_TOOLBAR_H + WP_TEXT_PAD;
    int sb_x = paper_w;
    int sb_y = WP_MENU_H + WP_TOOLBAR_H + WP_TEXT_PAD;
    int sb_h = paper_h;

    if (ev == 4) { wp_scroll_top += 28; if (wp_scroll_top > wp_max_scroll) wp_scroll_top = wp_max_scroll; strat_gui_refresh(wp_win); return; }
    else if (ev == 5) { wp_scroll_top -= 28; if (wp_scroll_top < 0) wp_scroll_top = 0; strat_gui_refresh(wp_win); return; }
    
    if (ev == STRAT_EV_MOVE) {
        if (wp_sb_drag && wp_max_scroll > 0) {
            int t_h = (sb_h * paper_h) / (wp_max_scroll + paper_h); if (t_h < 16) t_h = 16; if (t_h > sb_h) t_h = sb_h;
            int track = sb_h - t_h;
            if (track > 0) { int nt = wp_sb_drag_top + ((y - wp_sb_drag_y) * wp_max_scroll) / track; if (nt < 0) nt = 0; if (nt > wp_max_scroll) nt = wp_max_scroll; if (nt != wp_scroll_top) { wp_scroll_top = nt; strat_gui_refresh(wp_win); } }
        }
        return;
    }
    if (ev == STRAT_EV_UP) { wp_sb_drag = 0; return; }
    
    if (ev == STRAT_EV_DOWN) {
        if (y < WP_MENU_H) {
            int cx, cy, cw, ch;
            strat_gui_get_client_rect(wp_win, &cx, &cy, &cw, &ch);
            if (x >= 4 && x < 4 + file_w) { wp_menu_open = 0; strat_gui_popup_menu_open(cx + 4, cy + WP_MENU_H, wp_menu_file, 5, -1, wp_menu_dispatch); strat_gui_refresh(wp_win); return; }
            if (x >= 4 + file_w && x < 4 + file_w + edit_w) { wp_menu_open = 1; strat_gui_popup_menu_open(cx + 4 + file_w, cy + WP_MENU_H, wp_menu_edit, 4, -1, wp_menu_dispatch); strat_gui_refresh(wp_win); return; }
        }
        if (y >= WP_MENU_H && y < WP_MENU_H + WP_TOOLBAR_H) {
            int bx = 8;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_style ^= 1; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 4;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_style ^= 2; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 8;
            bx += 8;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_size = 12; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 4;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_size = 24; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 4;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_size = 32; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 8;
            bx += 8;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_align = 0; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 4;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_align = 1; strat_gui_refresh(wp_win); return; }
            bx += WP_TB_BTN_W + 4;
            if (x >= bx && x < bx + WP_TB_BTN_W) { wp_cur_align = 2; strat_gui_refresh(wp_win); return; }
            return;
        }
        if (y >= paper_y && y < paper_y + paper_h && x >= 0 && x < paper_w) {
            int new_cursor = wp_hit_test(x, y, 0, paper_w);
            if (new_cursor != wp_cursor) { wp_cursor = new_cursor; strat_gui_refresh(wp_win); }
            return;
        }
        if (x >= sb_x && x < sb_x + sb_w && y >= sb_y && y < sb_y + sb_h) {
            if (wp_max_scroll > 0) {
                int t_h = (sb_h * paper_h) / (wp_max_scroll + paper_h); if (t_h < 16) t_h = 16; if (t_h > sb_h) t_h = sb_h;
                int t_y = sb_y + ((sb_h - t_h) * wp_scroll_top) / wp_max_scroll;
                if (y >= t_y && y < t_y + t_h) { wp_sb_drag = 1; wp_sb_drag_y = y; wp_sb_drag_top = wp_scroll_top; }
                else if (y < t_y) { wp_scroll_top -= paper_h; if (wp_scroll_top < 0) wp_scroll_top = 0; strat_gui_refresh(wp_win); }
                else { wp_scroll_top += paper_h; if (wp_scroll_top > wp_max_scroll) wp_scroll_top = wp_max_scroll; strat_gui_refresh(wp_win); }
            }
            return;
        }
    }
    
    int is_edit_key = (ev == 8 || ev == 127 || ev == 13 || ev == 10 || (ev >= 32 && ev < 127));
    if (is_edit_key && wp_sel_start >= 0 && wp_sel_end >= 0 && wp_sel_start != wp_sel_end) {
        int s = wp_sel_start, e = wp_sel_end;
        if (s > e) { int tmp = s; s = e; e = tmp; }
        for (int i = s; i < wp_doc_len - (e - s); i++) wp_doc[i] = wp_doc[i + (e - s)];
        wp_doc_len -= (e - s);
        wp_cursor = s;
        wp_sel_start = -1; wp_sel_end = -1;
        if (ev == 8 || ev == 127) { strat_gui_refresh(wp_win); return; }
    }
    
    if (ev == 0x10) { if (wp_cursor > 0) { wp_cursor--; wp_sel_start = -1; wp_sel_end = -1; strat_gui_refresh(wp_win); } }
    else if (ev == 0x11) { if (wp_cursor < wp_doc_len) { wp_cursor++; wp_sel_start = -1; wp_sel_end = -1; strat_gui_refresh(wp_win); } }
    else if (ev == 8 || ev == 127) {
        if (wp_cursor > 0) {
            for (int i = wp_cursor - 1; i < wp_doc_len; i++) wp_doc[i] = wp_doc[i+1];
            wp_cursor--; wp_doc_len--; strat_gui_refresh(wp_win);
        }
    } else if (ev == 13 || ev == 10) {
        if (wp_doc_len < 4094) {
            for (int i = wp_doc_len; i >= wp_cursor; i--) wp_doc[i+1] = wp_doc[i];
            wp_doc[wp_cursor].c = '\n';
            wp_doc[wp_cursor].size = wp_cur_size;
            wp_doc[wp_cursor].style = wp_cur_style;
            wp_doc[wp_cursor].align = wp_cur_align;
            wp_cursor++; wp_doc_len++; strat_gui_refresh(wp_win);
        }
    } else if (ev >= 32 && ev < 127) {
        if (wp_doc_len < 4094) {
            for (int i = wp_doc_len; i >= wp_cursor; i--) wp_doc[i+1] = wp_doc[i];
            wp_doc[wp_cursor].c = (char)ev;
            wp_doc[wp_cursor].size = wp_cur_size;
            wp_doc[wp_cursor].style = wp_cur_style;
            wp_doc[wp_cursor].align = wp_cur_align;
            wp_cursor++; wp_doc_len++; strat_gui_refresh(wp_win);
        }
    }
}

void writepad_select_all(void) {
    wp_sel_start = 0;
    wp_sel_end = wp_doc_len;
    wp_cursor = wp_doc_len;
    strat_gui_refresh(wp_win);
}

int writepad_copy(char *buf, int cap) {
    int s = wp_sel_start, e = wp_sel_end;
    if (s < 0 || e < 0 || s == e) { if (buf && cap > 0) buf[0] = 0; return 0; }
    if (s > e) { int tmp = s; s = e; e = tmp; }
    int len = e - s;
    for (int i = 0; i < len; i++) {
        if (buf && i < cap - 1) buf[i] = wp_doc[s + i].c;
        if (i < 4095) wp_clip[i] = wp_doc[s + i].c;
    }
    if (buf && len < cap) buf[len] = 0;
    if (len < 4096) wp_clip[len] = 0;
    return len;
}

void writepad_cut(char *buf, int cap) {
    int s = wp_sel_start, e = wp_sel_end;
    if (s < 0 || e < 0 || s == e) return;
    if (s > e) { int tmp = s; s = e; e = tmp; }
    int len = e - s;
    if (buf && cap > 0) {
        for (int i = 0; i < len; i++) {
            if (i < cap - 1) buf[i] = wp_doc[s + i].c;
            if (i < 4095) wp_clip[i] = wp_doc[s + i].c;
        }
        if (len < cap) buf[len] = 0;
        if (len < 4096) wp_clip[len] = 0;
    } else {
        for (int i = 0; i < len; i++) {
            if (i < 4095) wp_clip[i] = wp_doc[s + i].c;
        }
        if (len < 4096) wp_clip[len] = 0;
    }
    for (int i = s; i < wp_doc_len - len; i++) wp_doc[i] = wp_doc[i + len];
    wp_doc_len -= len;
    wp_cursor = s;
    wp_sel_start = -1; wp_sel_end = -1;
    strat_gui_refresh(wp_win);
}

void writepad_paste(const char *text) {
    if (!text) return;
    int len = 0; while (text[len]) len++;
    if (len == 0) return;
    if (wp_sel_start >= 0 && wp_sel_end >= 0 && wp_sel_start != wp_sel_end) {
        int s = wp_sel_start, e = wp_sel_end;
        if (s > e) { int tmp = s; s = e; e = tmp; }
        for (int i = s; i < wp_doc_len - (e - s); i++) wp_doc[i] = wp_doc[i + (e - s)];
        wp_doc_len -= (e - s); wp_cursor = s;
    }
    if (wp_doc_len + len >= 4094) len = 4094 - wp_doc_len;
    for (int i = wp_doc_len; i >= wp_cursor; i--) wp_doc[i + len] = wp_doc[i];
    for (int i = 0; i < len; i++) {
        wp_doc[wp_cursor + i].c = text[i];
        wp_doc[wp_cursor + i].size = wp_cur_size;
        wp_doc[wp_cursor + i].style = wp_cur_style;
        wp_doc[wp_cursor + i].align = wp_cur_align;
    }
    wp_doc_len += len; wp_cursor += len;
    wp_sel_start = -1; wp_sel_end = -1;
    strat_gui_refresh(wp_win);
}

void writepad_save(const char *filename) {
    strat_fs_save_file(filename, (uint8_t*)wp_doc, wp_doc_len * sizeof(wp_char_t));
    strat_gui_dialog("WritePad", "Document saved to disk.", STRAT_ICON_INFO, STRAT_BTN_OK, 0);
}

void writepad_load(const char *filename) {
    writepad_launch();
    if (!strat_gui_window_alive(wp_win)) return;
    int l = 0;
    while (filename[l]) l++;
    if (l > 4 && filename[l-4] == '.' &&
        (filename[l-3] == 'T' || filename[l-3] == 't') &&
        (filename[l-2] == 'X' || filename[l-2] == 'x') &&
        (filename[l-1] == 'T' || filename[l-1] == 't')) {
        strat_gui_dialog("WritePad", "Use Notepad to open .TXT files.", STRAT_ICON_WARN, STRAT_BTN_OK, 0);
        return;
    }
    int n = strat_fs_load_file(filename, (uint8_t*)wp_doc, 4095 * sizeof(wp_char_t));
    if (n > 0) {
        wp_doc_len = n / sizeof(wp_char_t);
        wp_cursor = wp_doc_len;
        wp_scroll_top = 0;
        wp_sel_start = -1; wp_sel_end = -1;
        strat_gui_refresh(wp_win);
    } else {
        strat_gui_dialog("WritePad", "File not found or invalid format.", STRAT_ICON_WARN, STRAT_BTN_OK, 0);
    }
}

void writepad_launch(void) {
    if (strat_gui_window_alive(wp_win)) { strat_gui_focus_window(wp_win); return; }
    if (!wp_font_loaded) {
        int sz = strat_fs_load_file("VERA.TTF", wp_font_raw, sizeof(wp_font_raw));
        if (sz > 0 && strat_ttf_init(&wp_font, wp_font_raw, sz) == 0) wp_font_loaded = 1;
    }
    
    wp_win = strat_gui_create_window("WritePad", 480, 360);
    strat_gui_set_close_handler(wp_win, wp_close_cb);
    strat_gui_set_content_handler(wp_win, wp_paint);
    strat_gui_set_input_handler(wp_win, wp_input);
}