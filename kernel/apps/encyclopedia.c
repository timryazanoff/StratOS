#include "encyclopedia.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

static int ency_win = -1;
static void ency_close_cb(void) { ency_win = -1; }

static char ency_files[32][13];
static char ency_titles[32][64];
static int ency_count = 0;
static int ency_sel = -1;

static void ency_load_article(int idx);
static char ency_content[4096];

#define ENCY_LEFT_W 160
#define ENCY_TOOLBAR_H 26
#define ENCY_ROW_H 16

/* Right Pane Scrollbar State */
static int ency_scroll_top = 0;
static int ency_max_scroll = 0;
static int ency_client_w = 0, ency_client_h = 0;
static int ency_sb_drag = 0, ency_sb_drag_y = 0, ency_sb_drag_top = 0;

/* Left Pane Scrollbar State */
static int ency_list_scroll = 0;
static int ency_list_max_scroll = 0;
static int ency_lsb_drag = 0, ency_lsb_drag_y = 0, ency_lsb_drag_top = 0;

/* History Stack */
#define HISTORY_MAX 64
static int history_stack[HISTORY_MAX];
static int history_pos = -1;
static int history_max = -1;

static void ency_push_history(int idx) {
    if (history_pos >= 0 && history_stack[history_pos] == idx) return;
    history_pos++;
    if (history_pos >= HISTORY_MAX) {
        for(int i = 0; i < HISTORY_MAX - 1; i++) history_stack[i] = history_stack[i+1];
        history_pos = HISTORY_MAX - 1;
    }
    history_stack[history_pos] = idx;
    history_max = history_pos;
}

static void ency_load_article(int idx);

static void ency_load_and_render(int idx) {
    ency_sel = idx;
    ency_load_article(idx);
    ency_scroll_top = 0;
    wm_touch(ency_win);
}

static void ency_load_index(void) {
    char old_cwd[64];
    pen_get_cwd(old_cwd, 64);
    if (pen_chdir("ENCY") != 0) {
        pen_chdir(old_cwd);
        ency_count = 0;
        return;
    }
    char raw_names[32][13];
    char raw_lfn[32][64];
    uint8_t attrs[32];
    int raw_count = pen_dir(raw_names, raw_lfn, attrs, 32);
    if (raw_count < 0) raw_count = 0;
    
    ency_count = 0;
    for (int i = 0; i < raw_count && ency_count < 32; i++) {
        if (attrs[i] & 0x10) continue;
        if (attrs[i] & 0x02) continue;
        strat_strncpy(ency_files[ency_count], raw_names[i], 13);
        strat_strncpy(ency_titles[ency_count], raw_lfn[i], 64);
        ency_count++;
    }
    pen_chdir(old_cwd);
}

static void ency_load_article(int idx) {
    if (idx < 0 || idx >= ency_count) {
        ency_content[0] = 0;
        return;
    }
    char old_cwd[64];
    pen_get_cwd(old_cwd, 64);
    pen_chdir("ENCY");
    int n = pen_read_file(ency_files[idx], (uint8_t*)ency_content, 4095);
    if (n > 0) {
        ency_content[n] = 0;
    } else {
        ency_content[0] = 0;
    }
    pen_chdir(old_cwd);
}

static void draw_ency_btn(int rx, int ry, int rw, int rh, const char *label, int enabled) {
    wm_fill_rect(rx, ry, rw, rh, FB_LIGHT_GREY);
    if (enabled) {
        wm_fill_rect(rx, ry, rw, 1, FB_WHITE);
        wm_fill_rect(rx, ry, 1, rh, FB_WHITE);
        wm_fill_rect(rx, ry + rh - 1, rw, 1, FB_BLACK);
        wm_fill_rect(rx + rw - 1, ry, 1, rh, FB_BLACK);
        wm_draw_text(rx + 4, ry + 4, label, FB_BLACK);
    } else {
        wm_fill_rect(rx, ry, rw, 1, FB_DARK_GREY);
        wm_fill_rect(rx, ry, 1, rh, FB_DARK_GREY);
        wm_fill_rect(rx, ry + rh - 1, rw, 1, FB_WHITE);
        wm_fill_rect(rx + rw - 1, ry, 1, rh, FB_WHITE);
        wm_draw_text(rx + 4, ry + 4, label, FB_DARK_GREY);
    }
}

static void ency_paint(int win, int x, int y, int w, int h) {
    (void)win;
    ency_client_w = w; ency_client_h = h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    /* 1. TIME MACHINE TOOLBAR */
    wm_fill_rect(x, y, w, ENCY_TOOLBAR_H, FB_LIGHT_GREY);
    wm_fill_rect(x, y + ENCY_TOOLBAR_H - 1, w, 1, FB_DARK_GREY);
    int btn_w = 54, btn_h = 18, btn_y = y + 4;
    int bx = x + 6;
    draw_ency_btn(bx, btn_y, btn_w, btn_h, "< Back", history_pos > 0);
    bx += btn_w + 4;
    draw_ency_btn(bx, btn_y, btn_w, btn_h, "Fwd >", history_pos < history_max);
    bx += btn_w + 4;
    draw_ency_btn(bx, btn_y, btn_w, btn_h, "Home", 1);

    int top_offset = ENCY_TOOLBAR_H;

    /* 2. LEFT PANE (Custom Resizable Listbox) */
    int left_x = x + 4;
    int left_y = y + top_offset + 4;
    int left_w = ENCY_LEFT_W - 8;
    int left_h = h - top_offset - 8;
    if (left_h < 0) left_h = 0;

    wm_fill_rect(left_x, left_y, left_w, left_h, FB_WHITE);
    wm_fill_rect(left_x, left_y, left_w, 1, FB_DARK_GREY);
    wm_fill_rect(left_x, left_y, 1, left_h, FB_DARK_GREY);
    wm_fill_rect(left_x, left_y + left_h - 1, left_w, 1, FB_WHITE);
    wm_fill_rect(left_x + left_w - 1, left_y, 1, left_h, FB_WHITE);

    int list_x = left_x + 2;
    int list_y = left_y + 2;
    int list_w = left_w - 16;
    int list_h = left_h - 4;

    for (int i = 0; i < ency_count; i++) {
        int item_y = list_y + (i * ENCY_ROW_H) - ency_list_scroll;
        if (item_y + ENCY_ROW_H < list_y) continue;
        if (item_y > list_y + list_h) break;

        if (i == ency_sel) {
            wm_fill_rect(list_x, item_y, list_w, ENCY_ROW_H, FB_BLUE);
            wm_draw_text(list_x + 4, item_y + 4, ency_titles[i], FB_WHITE);
        } else {
            wm_draw_text(list_x + 4, item_y + 4, ency_titles[i], FB_BLACK);
        }
    }

    int total_list_h = ency_count * ENCY_ROW_H;
    ency_list_max_scroll = total_list_h - list_h;
    if (ency_list_max_scroll < 0) ency_list_max_scroll = 0;
    if (ency_list_scroll > ency_list_max_scroll) ency_list_scroll = ency_list_max_scroll;

    int lsb_x = left_x + left_w - 14;
    int lsb_y = list_y;
    int lsb_h = list_h;
    wm_fill_rect(lsb_x, lsb_y, 14, lsb_h, FB_DARK_GREY);

    int lthumb_h = lsb_h, lthumb_y = lsb_y;
    if (ency_list_max_scroll > 0) {
        lthumb_h = (lsb_h * list_h) / (ency_list_max_scroll + list_h);
        if (lthumb_h < 16) lthumb_h = 16;
        if (lthumb_h > lsb_h) lthumb_h = lsb_h;
        lthumb_y = lsb_y + ((lsb_h - lthumb_h) * ency_list_scroll) / ency_list_max_scroll;
    }
    wm_fill_rect(lsb_x + 1, lthumb_y, 12, lthumb_h, FB_LIGHT_GREY);
    wm_fill_rect(lsb_x + 1, lthumb_y, 12, 1, FB_WHITE);
    wm_fill_rect(lsb_x + 1, lthumb_y, 1, lthumb_h, FB_WHITE);
    wm_fill_rect(lsb_x + 12, lthumb_y, 1, lthumb_h, FB_BLACK);
    wm_fill_rect(lsb_x + 1, lthumb_y + lthumb_h - 1, 12, 1, FB_BLACK);

    /* 3. RIGHT PANE (Article Viewer) */
    int right_x = x + ENCY_LEFT_W + 4;
    int right_y = y + top_offset + 4;
    int right_w = w - ENCY_LEFT_W - 8 - 14;
    int right_h = h - top_offset - 8;
    if (right_h < 0) right_h = 0;
    if (right_w < 0) right_w = 0;

    wm_fill_rect(right_x, right_y, right_w, right_h, FB_WHITE);
    wm_fill_rect(right_x, right_y, right_w, 1, FB_DARK_GREY);
    wm_fill_rect(right_x, right_y, 1, right_h, FB_DARK_GREY);
    wm_fill_rect(right_x, right_y + right_h - 1, right_w, 1, FB_WHITE);
    wm_fill_rect(right_x + right_w - 1, right_y, 1, right_h, FB_WHITE);

    int sb_x = x + w - 18;
    int sb_y = right_y;
    int sb_h = right_h;
    wm_fill_rect(sb_x, sb_y, 14, sb_h, FB_DARK_GREY);

    if (ency_sel >= 0 && ency_content[0] != 0) {
        int i = 0;
        int current_y = 0;
        
        while (i < 4096 && ency_content[i] != 0) {
            int is_header = 0;
            int is_quote = 0;
            int prefix_skip = 0;

            if (ency_content[i] == '#' && ency_content[i+1] == ' ') {
                is_header = 1;
                prefix_skip = 2;
            } else if (ency_content[i] == '>' && ency_content[i+1] == ' ') {
                is_quote = 1;
                prefix_skip = 2;
            }

            int indent = is_quote ? 16 : 0;
            int max_w = right_w - 24 - indent;
            if (max_w < 10) max_w = 10;
            int char_w = 6;

            int para_end = i + prefix_skip;
            while (para_end < 4096 && ency_content[para_end] != '\n' && ency_content[para_end] != '\r' && ency_content[para_end] != 0) {
                para_end++;
            }

            int line_start = i + prefix_skip;
            while (line_start < para_end) {
                int line_len = 0;
                int line_w = 0;
                int last_space = -1;
                int curr = line_start;

                while (curr < para_end) {
                    if (ency_content[curr] == ' ') last_space = line_len;
                    if (line_w + char_w > max_w && line_len > 0) {
                        if (last_space >= 0) {
                            int rewind = line_len - last_space;
                            curr -= rewind;
                            line_len = last_space;
                        }
                        break;
                    }
                    line_len++;
                    line_w += char_w;
                    curr++;
                }

                int draw_y = right_y + 12 + current_y - ency_scroll_top;
                int draw_x = right_x + 12 + indent;
                int line_h = is_header ? 20 : 14;

                /* ==========================================
                 * GOLDEN MASTER STRICT CULLING
                 * Only draw if the ENTIRE line fits perfectly
                 * inside the white paper area. Prevents bleed
                 * while allowing current_y to accumulate for
                 * the scrollbar math at the end of the loop.
                 * ========================================== */
                if (draw_y >= right_y && draw_y + line_h <= right_y + right_h) {
                    if (is_quote) {
                        wm_fill_rect(right_x + 12 + 4, draw_y, 2, line_h, FB_DARK_GREY);
                    }

                    int chunk_start = line_start;
                    int is_bold = 0;
                    uint8_t text_col = is_header ? FB_BLUE : (is_quote ? FB_DARK_GREY : FB_BLACK);

                    for (int k = line_start; k <= curr; k++) {
                        if (k < curr - 1 && ency_content[k] == '*' && ency_content[k+1] == '*') {
                            if (k > chunk_start) {
                                char tmp[128];
                                int clen = k - chunk_start;
                                for(int ci=0; ci<clen; ci++) tmp[ci] = ency_content[chunk_start + ci];
                                tmp[clen] = 0;
                                wm_draw_text(draw_x, draw_y, tmp, text_col);
                                int w = wm_text_width(tmp);
                                if (is_bold || is_header) wm_draw_text(draw_x + 1, draw_y, tmp, text_col);
                                draw_x += w + (is_bold || is_header ? 1 : 0);
                            }
                            is_bold = !is_bold;
                            k++;
                            chunk_start = k + 1;
                        } else if (k == curr) {
                            if (k > chunk_start) {
                                char tmp[128];
                                int clen = k - chunk_start;
                                for(int ci=0; ci<clen; ci++) tmp[ci] = ency_content[chunk_start + ci];
                                tmp[clen] = 0;
                                wm_draw_text(draw_x, draw_y, tmp, text_col);
                                int w = wm_text_width(tmp);
                                if (is_bold || is_header) wm_draw_text(draw_x + 1, draw_y, tmp, text_col);
                                draw_x += w + (is_bold || is_header ? 1 : 0);
                            }
                        }
                    }

                    if (is_header) {
                        int total_w = draw_x - (right_x + 12 + indent);
                        wm_fill_rect(right_x + 12 + indent, draw_y + line_h - 2, total_w, 1, FB_BLUE);
                    }
                }

                current_y += line_h;
                line_start = curr;
                if (line_start < para_end && ency_content[line_start] == ' ') line_start++;
                if (curr == line_start && line_len == 0) line_start++;
            }

            i = para_end;
            if (i < 4096 && ency_content[i] == '\r') i++;
            if (i < 4096 && ency_content[i] == '\n') i++;
            current_y += 6;
        }

        ency_max_scroll = current_y - right_h + 12;
        if (ency_max_scroll < 0) ency_max_scroll = 0;
        if (ency_scroll_top > ency_max_scroll) ency_scroll_top = ency_max_scroll;

    } else if (ency_count == 0) {
        wm_draw_text(right_x + 12, right_y + 12, "No articles found in /ENCY/.", FB_DARK_GREY);
    } else {
        wm_draw_text(right_x + 12, right_y + 12, "Select an article from the index.", FB_DARK_GREY);
    }

    int thumb_h = sb_h, thumb_y = sb_y;
    if (ency_max_scroll > 0) {
        thumb_h = (sb_h * right_h) / (ency_max_scroll + right_h);
        if (thumb_h < 16) thumb_h = 16;
        if (thumb_h > sb_h) thumb_h = sb_h;
        thumb_y = sb_y + ((sb_h - thumb_h) * ency_scroll_top) / ency_max_scroll;
    }
    wm_fill_rect(sb_x + 1, thumb_y, 12, thumb_h, FB_LIGHT_GREY);
    wm_fill_rect(sb_x + 1, thumb_y, 12, 1, FB_WHITE);
    wm_fill_rect(sb_x + 1, thumb_y, 1, thumb_h, FB_WHITE);
    wm_fill_rect(sb_x + 12, thumb_y, 1, thumb_h, FB_BLACK);
    wm_fill_rect(sb_x + 1, thumb_y + thumb_h - 1, 12, 1, FB_BLACK);
}

static void ency_input(int win, int ev, int mx, int my) {
    (void)win;
    int top_offset = ENCY_TOOLBAR_H;
    int right_y = top_offset + 4;
    int right_h = ency_client_h - top_offset - 8;
    if (right_h < 0) right_h = 0;

    int sb_x = ency_client_w - 18;
    int sb_y = right_y;
    int sb_h = right_h;

    int left_x = 4;
    int left_y = top_offset + 4;
    int left_w = ENCY_LEFT_W - 8;
    int left_h = ency_client_h - top_offset - 8;
    if (left_h < 0) left_h = 0;

    int list_x = left_x + 2;
    int list_y = left_y + 2;
    int list_w = left_w - 16;
    int list_h = left_h - 4;

    int lsb_x = left_x + left_w - 14;
    int lsb_y = list_y;
    int lsb_h = list_h;

    if (ev == 4) {
        if (mx < ENCY_LEFT_W) {
            ency_list_scroll += ENCY_ROW_H;
            if (ency_list_scroll > ency_list_max_scroll) ency_list_scroll = ency_list_max_scroll;
            wm_touch(ency_win);
            return;
        } else {
            ency_scroll_top += 28;
            if (ency_scroll_top > ency_max_scroll) ency_scroll_top = ency_max_scroll;
            wm_touch(ency_win);
            return;
        }
    } else if (ev == 5) {
        if (mx < ENCY_LEFT_W) {
            ency_list_scroll -= ENCY_ROW_H;
            if (ency_list_scroll < 0) ency_list_scroll = 0;
            wm_touch(ency_win);
            return;
        } else {
            ency_scroll_top -= 28;
            if (ency_scroll_top < 0) ency_scroll_top = 0;
            wm_touch(ency_win);
            return;
        }
    }

    if (ev == WM_EV_MOVE) {
        if (ency_sb_drag && ency_max_scroll > 0) {
            int t_h = (sb_h * right_h) / (ency_max_scroll + right_h);
            if (t_h < 16) t_h = 16;
            int track = sb_h - t_h;
            if (track > 0) {
                int nt = ency_sb_drag_top + ((my - ency_sb_drag_y) * ency_max_scroll) / track;
                if (nt < 0) nt = 0;
                if (nt > ency_max_scroll) nt = ency_max_scroll;
                if (nt != ency_scroll_top) {
                    ency_scroll_top = nt;
                    wm_touch(ency_win);
                }
            }
        }
        if (ency_lsb_drag && ency_list_max_scroll > 0) {
            int t_h = (lsb_h * list_h) / (ency_list_max_scroll + list_h);
            if (t_h < 16) t_h = 16;
            int track = lsb_h - t_h;
            if (track > 0) {
                int nt = ency_lsb_drag_top + ((my - ency_lsb_drag_y) * ency_list_max_scroll) / track;
                if (nt < 0) nt = 0;
                if (nt > ency_list_max_scroll) nt = ency_list_max_scroll;
                if (nt != ency_list_scroll) {
                    ency_list_scroll = nt;
                    wm_touch(ency_win);
                }
            }
        }
        return;
    }

    if (ev == WM_EV_UP) {
        ency_sb_drag = 0;
        ency_lsb_drag = 0;
        return;
    }

    if (ev == WM_EV_DOWN) {
        if (my < ENCY_TOOLBAR_H) {
            int btn_w = 54, btn_h = 18, btn_y = 4;
            int bx = 6;
            if (mx >= bx && mx < bx + btn_w && my >= btn_y && my < btn_y + btn_h) {
                if (history_pos > 0) {
                    history_pos--;
                    ency_load_and_render(history_stack[history_pos]);
                }
                return;
            }
            bx += btn_w + 4;
            if (mx >= bx && mx < bx + btn_w && my >= btn_y && my < btn_y + btn_h) {
                if (history_pos < history_max) {
                    history_pos++;
                    ency_load_and_render(history_stack[history_pos]);
                }
                return;
            }
            bx += btn_w + 4;
            if (mx >= bx && mx < bx + btn_w && my >= btn_y && my < btn_y + btn_h) {
                if (ency_count > 0) {
                    ency_push_history(0);
                    ency_load_and_render(0);
                }
                return;
            }
            return;
        }

        if (mx >= lsb_x && mx < lsb_x + 14 && my >= lsb_y && my < lsb_y + lsb_h) {
            if (ency_list_max_scroll > 0) {
                int t_h = (lsb_h * list_h) / (ency_list_max_scroll + list_h);
                if (t_h < 16) t_h = 16;
                int t_y = lsb_y + ((lsb_h - t_h) * ency_list_scroll) / ency_list_max_scroll;
                if (my >= t_y && my < t_y + t_h) {
                    ency_lsb_drag = 1;
                    ency_lsb_drag_y = my;
                    ency_lsb_drag_top = ency_list_scroll;
                } else if (my < t_y) {
                    ency_list_scroll -= list_h;
                    if (ency_list_scroll < 0) ency_list_scroll = 0;
                    wm_touch(ency_win);
                } else {
                    ency_list_scroll += list_h;
                    if (ency_list_scroll > ency_list_max_scroll) ency_list_scroll = ency_list_max_scroll;
                    wm_touch(ency_win);
                }
            }
            return;
        }

        if (mx >= list_x && mx < list_x + list_w && my >= list_y && my < list_y + list_h) {
            int clicked_item = (my - list_y + ency_list_scroll) / ENCY_ROW_H;
            if (clicked_item >= 0 && clicked_item < ency_count) {
                ency_sel = clicked_item;
                ency_push_history(clicked_item);
                ency_load_and_render(clicked_item);
            }
            return;
        }

        if (mx >= sb_x && mx < sb_x + 14 && my >= sb_y && my < sb_y + sb_h) {
            if (ency_max_scroll > 0) {
                int t_h = (sb_h * right_h) / (ency_max_scroll + right_h);
                if (t_h < 16) t_h = 16;
                int t_y = sb_y + ((sb_h - t_h) * ency_scroll_top) / ency_max_scroll;
                if (my >= t_y && my < t_y + t_h) {
                    ency_sb_drag = 1;
                    ency_sb_drag_y = my;
                    ency_sb_drag_top = ency_scroll_top;
                } else if (my < t_y) {
                    ency_scroll_top -= right_h;
                    if (ency_scroll_top < 0) ency_scroll_top = 0;
                    wm_touch(ency_win);
                } else {
                    ency_scroll_top += right_h;
                    if (ency_scroll_top > ency_max_scroll) ency_scroll_top = ency_max_scroll;
                    wm_touch(ency_win);
                }
            }
            return;
        }
    }
}

void encyclopedia_launch(void) {
    if (wm_window_alive(ency_win)) { wm_focus(ency_win); return; }
    ency_win = wm_create_window("StratOS Encyclopedia", 60, 40, 520, 380);
    wm_set_close_handler(ency_win, ency_close_cb);
    wm_set_content_handler(ency_win, ency_paint);
    wm_set_input_handler(ency_win, ency_input);
    
    ency_load_index();
    
    history_pos = -1;
    history_max = -1;
    
    if (ency_count > 0) {
        ency_push_history(0);
        ency_load_and_render(0);
    } else {
        ency_sel = -1;
        ency_content[0] = 0;
    }
}