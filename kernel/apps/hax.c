#include "hax.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

#define HAX_MAX_SIZE 32768
#define HAX_ROW_H    10
#define HAX_CHAR_W   6

static int hax_win = -1;
static uint8_t hax_data[HAX_MAX_SIZE];
static int hax_size = 0;
static char hax_fname[13];
static int hax_scroll = 0;
static int hax_sel = -1;
static int hax_dirty = 0;

static int hax_btn_save = -1;
static int hax_btn_hex[16];
static int hax_vscroll = -1;

static void draw_hex32(int x, int y, uint32_t v, uint8_t col) {
    char buf[9];
    const char *hex = "0123456789ABCDEF";
    int i;
    for (i = 7; i >= 0; i--) {
        buf[i] = hex[v & 0x0F];
        v >>= 4;
    }
    buf[8] = 0;
    wm_draw_text(x, y, buf, col);
}

static void hax_widget_handler(int wid, int value) {
    if (wid == hax_vscroll) {
        hax_scroll = value;
        wm_touch(hax_win);
    }
}

static void hax_paint(int win, int x, int y, int w, int h) {
    int start_row = hax_scroll;
    int grid_x = x;
    int grid_y = y + 24;          /* Below top toolbar */
    int grid_w = w - 24;          /* Leave 24px on the right for scrollbar */
    int grid_h = h - 52;          /* 420 - 24 (top) - 28 (bottom) = 368 */
    int vis_rows = (grid_h - 14) / HAX_ROW_H; /* 354 / 10 = 35 rows */
    
    const char *hex_chars = "0123456789ABCDEF";
    char hex_buf[4];
    int r, c;
    (void)win;

    /* 1. Main Background (Standard OS Grey) */
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    /* 2. Top Toolbar */
    wm_draw_text(x + 60, y + 8, hax_fname, FB_BLACK);
    if (hax_dirty) {
        wm_draw_text(x + 160, y + 8, "[MODIFIED]", FB_RED);
    }

    /* 3. Grid Background (White) & Border */
    wm_fill_rect(grid_x, grid_y, grid_w, grid_h, FB_WHITE);
    wm_fill_rect(grid_x, grid_y, grid_w, 1, FB_BLACK);
    wm_fill_rect(grid_x, grid_y + grid_h - 1, grid_w, 1, FB_BLACK);
    wm_fill_rect(grid_x, grid_y, 1, grid_h, FB_BLACK);
    wm_fill_rect(grid_x + grid_w - 1, grid_y, 1, grid_h, FB_BLACK);

    /* 4. Grid Headers */
    wm_fill_rect(grid_x + 1, grid_y + 1, grid_w - 2, 12, FB_LIGHT_GREY);
    wm_draw_text(grid_x + 4, grid_y + 3, "Offset", FB_DARK_GREY);
    wm_draw_text(grid_x + 56, grid_y + 3, "00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F", FB_DARK_GREY);
    wm_draw_text(grid_x + 356, grid_y + 3, "ASCII", FB_DARK_GREY);

    /* 5. Grid Rows */
    for (r = 0; r < vis_rows; r++) {
        int row_idx = start_row + r;
        int ry, byte_idx, hx, ax;
        uint8_t val, text_col;
        char ascii, asc_str[2];
        
        if (row_idx * 16 >= hax_size) break;
        ry = grid_y + 14 + r * HAX_ROW_H;
        
        draw_hex32(grid_x + 4, ry, row_idx * 16, FB_DARK_GREY);
        
        for (c = 0; c < 16; c++) {
            byte_idx = row_idx * 16 + c;
            if (byte_idx >= hax_size) break;
            val = hax_data[byte_idx];
            hx = grid_x + 56 + c * (HAX_CHAR_W * 3);
            ax = grid_x + 356 + c * HAX_CHAR_W;
            text_col = FB_BLACK;
            
            if (byte_idx == hax_sel) {
                wm_fill_rect(hx - 1, ry - 1, HAX_CHAR_W * 2 + 2, HAX_ROW_H, FB_BLUE);
                wm_fill_rect(ax - 1, ry - 1, HAX_CHAR_W + 2, HAX_ROW_H, FB_BLUE);
                text_col = FB_WHITE;
            }
            
            hex_buf[0] = hex_chars[val >> 4];
            hex_buf[1] = hex_chars[val & 0x0F];
            hex_buf[2] = 0;
            wm_draw_text(hx, ry, hex_buf, text_col);
            
            ascii = (val >= 32 && val < 127) ? val : '.';
            asc_str[0] = ascii; asc_str[1] = 0;
            wm_draw_text(ax, ry, asc_str, text_col);
        }
    }

    /* 6. Bottom Hex Pad Area */
    int pad_y = y + h - 28;
    wm_fill_rect(x, pad_y, w, 28, FB_DARK_GREY);
    wm_fill_rect(x, pad_y, w, 1, FB_WHITE);
    wm_draw_text(x + 8, pad_y + 8, "Edit Byte:", FB_LIGHT_GREEN);
}

static void hax_input(int win, int ev, int mx, int my) {
    int grid_top = 24 + 14;     /* 38px from top of client area */
    int grid_bottom = 420 - 28; /* 392px from top of client area */
    int row, row_idx, col, byte_idx;
    int hex_start_x = 56;
    int ascii_start_x = 356;
    (void)win;
    
    if (ev != WM_EV_DOWN) return;
    if (my < grid_top || my >= grid_bottom) return;

    row = (my - grid_top) / HAX_ROW_H;
    if (row < 0) return;
    
    row_idx = hax_scroll + row;
    col = -1;
    
    if (mx >= hex_start_x && mx < hex_start_x + 16 * 18) {
        col = (mx - hex_start_x) / 18;
    } else if (mx >= ascii_start_x && mx < ascii_start_x + 16 * 6) {
        col = (mx - ascii_start_x) / 6;
    }
    
    if (col >= 0 && col < 16) {
        byte_idx = row_idx * 16 + col;
        if (byte_idx < hax_size) {
            hax_sel = byte_idx;
            wm_touch(hax_win);
        }
    }
}

void hax_launch(const char *filename) {
    int total_rows, vis_rows, max_scroll;
    int i;
    char lbl[2];
    
    if (wm_window_alive(hax_win)) { wm_focus(hax_win); return; }
    
    hax_size = pen_read_file(filename, hax_data, HAX_MAX_SIZE);
    if (hax_size < 0) hax_size = 0;
    strat_strncpy(hax_fname, filename, sizeof(hax_fname));
    hax_scroll = 0;
    hax_sel = -1;
    hax_dirty = 0;
    
    hax_win = wm_create_window("Hax!", 60, 30, 520, 420);
    wm_set_content_handler(hax_win, hax_paint);
    wm_set_input_handler(hax_win, hax_input);
    
    hax_btn_save = wm_add_button(hax_win, 4, 2, 50, 20, "Save");
    
    /* Hex Pad (Anchored to Bottom-Left) */
    lbl[1] = 0;
    for (i = 0; i < 16; i++) {
        lbl[0] = "0123456789ABCDEF"[i];
        hax_btn_hex[i] = wm_add_button_anchor(hax_win, 70 + i * 26, 4, 24, 20, lbl, WM_ANCHOR_BL);
    }
    
    /* Scrollbar (Anchored to Top-Right) */
    total_rows = (hax_size + 15) / 16;
    vis_rows = 35; /* Matches the 354px available height / 10px row height */
    max_scroll = total_rows - vis_rows;
    if (max_scroll < 0) max_scroll = 0;
    
    /* x=4 from right edge, y=24 from top, height=368 */
    hax_vscroll = wm_add_vscroll(hax_win, 4, 24, 368, max_scroll, WM_ANCHOR_TR, hax_widget_handler);
    
    wm_touch(hax_win);
}

int hax_handle_button(int id) {
    int i;
    if (id == hax_btn_save) {
        if (hax_dirty && hax_size > 0) {
            pen_write_file(hax_fname, hax_data, hax_size);
            hax_dirty = 0;
            wm_touch(hax_win);
        }
        return 1;
    }
    for (i = 0; i < 16; i++) {
        if (id == hax_btn_hex[i] && hax_sel >= 0 && hax_sel < hax_size) {
            hax_data[hax_sel] = (uint8_t)i;
            hax_dirty = 1;
            wm_touch(hax_win);
            return 1;
        }
    }
    return 0;
}