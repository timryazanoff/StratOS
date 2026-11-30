#include "iconstudio.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <fs/pen.h>

#define TOOL_PEN   0
#define TOOL_ERASE 1
#define TOOL_FILL  2

static int is_win = -1;
static void is_close_cb(void) { is_win = -1; }

static uint8_t is_canvas[32][32];
static uint8_t is_color = FB_BLACK;
static int is_tool = TOOL_PEN;
static int is_mouse_down = 0;

static int is_btn_pen = -1;
static int is_btn_erase = -1;
static int is_btn_fill = -1;
static int is_btn_clear = -1;
static int is_btn_save = -1;

/* Safe, iterative flood fill to prevent kernel stack overflow */
static void flood_fill(int start_r, int start_c, uint8_t target, uint8_t replacement) {
    int stack_r[1024];
    int stack_c[1024];
    int top = 0;
    
    if (target == replacement) return;
    
    stack_r[top] = start_r;
    stack_c[top] = start_c;
    top++;
    
    while (top > 0) {
        top--;
        int r = stack_r[top];
        int c = stack_c[top];
        
        if (r < 0 || r >= 32 || c < 0 || c >= 32) continue;
        if (is_canvas[r][c] != target) continue;
        
        is_canvas[r][c] = replacement;
        
        if (top < 1020) {
            stack_r[top] = r + 1; stack_c[top] = c; top++;
            stack_r[top] = r - 1; stack_c[top] = c; top++;
            stack_r[top] = r; stack_c[top] = c + 1; top++;
            stack_r[top] = r; stack_c[top] = c - 1; top++;
        }
    }
}

static void is_paint(int win, int x, int y, int w, int h) {
    int r, c, pal_x, pal_y, sel_r, sel_c, i, pr, pc;
    (void)win; (void)w; (void)h;
    
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_draw_text(x + 10, y + 10, "StratOS Icon Studio (32x32)", FB_BLACK);
    
    /* Canvas Background */
    wm_fill_rect(x + 10, y + 30, 256, 256, FB_WHITE);
    
    /* Draw Canvas Pixels */
    for (r = 0; r < 32; r++) {
        for (c = 0; c < 32; c++) {
            if (is_canvas[r][c] != FB_WHITE) {
                wm_fill_rect(x + 10 + c * 8, y + 30 + r * 8, 8, 8, is_canvas[r][c]);
            }
        }
    }
    
    /* Canvas Border */
    wm_fill_rect(x + 9, y + 29, 258, 1, FB_BLACK);
    wm_fill_rect(x + 9, y + 29, 1, 258, FB_BLACK);
    wm_fill_rect(x + 9, y + 286, 258, 1, FB_BLACK);
    wm_fill_rect(x + 266, y + 29, 1, 258, FB_BLACK);
    
    /* Palette (16x16 grid of 256 colors) */
    pal_x = x + 280;
    pal_y = y + 30;
    for (i = 0; i < 256; i++) {
        pr = i / 16;
        pc = i % 16;
        wm_fill_rect(pal_x + pc * 8, pal_y + pr * 8, 8, 8, (uint8_t)i);
    }
    
    /* Highlight selected color */
    sel_r = is_color / 16;
    sel_c = is_color % 16;
    wm_fill_rect(pal_x + sel_c * 8 - 1, pal_y + sel_r * 8 - 1, 10, 1, FB_WHITE);
    wm_fill_rect(pal_x + sel_c * 8 - 1, pal_y + sel_r * 8 - 1, 1, 10, FB_WHITE);
    wm_fill_rect(pal_x + sel_c * 8 - 1, pal_y + sel_r * 8 + 8, 10, 1, FB_BLACK);
    wm_fill_rect(pal_x + sel_c * 8 + 8, pal_y + sel_r * 8 - 1, 1, 10, FB_BLACK);
    
    /* Current Tool Indicator */
    wm_draw_text(x + 280, y + 160, "Tool:", FB_BLACK);
    if (is_tool == TOOL_PEN) wm_draw_text(x + 320, y + 160, "Pen", FB_BLUE);
    else if (is_tool == TOOL_ERASE) wm_draw_text(x + 320, y + 160, "Eraser", FB_BLUE);
    else if (is_tool == TOOL_FILL) wm_draw_text(x + 320, y + 160, "Fill", FB_BLUE);
}

static void is_input(int win, int ev, int mx, int my) {
    int r, c, pc, pr;
    uint8_t new_col;
    (void)win;
    
    if (ev == WM_EV_DOWN) is_mouse_down = 1;
    if (ev == WM_EV_UP) { is_mouse_down = 0; return; }
    
    if (ev == WM_EV_MOVE || ev == WM_EV_DOWN) {
        if (is_mouse_down) {
            /* Canvas hit test */
            if (mx >= 10 && mx < 266 && my >= 30 && my < 286) {
                c = (mx - 10) / 8;
                r = (my - 30) / 8;
                if (r >= 0 && r < 32 && c >= 0 && c < 32) {
                    if (is_tool == TOOL_PEN) {
                        if (is_canvas[r][c] != is_color) {
                            is_canvas[r][c] = is_color;
                            wm_touch(is_win);
                        }
                    } else if (is_tool == TOOL_ERASE) {
                        if (is_canvas[r][c] != FB_WHITE) {
                            is_canvas[r][c] = FB_WHITE;
                            wm_touch(is_win);
                        }
                    } else if (is_tool == TOOL_FILL && ev == WM_EV_DOWN) {
                        flood_fill(r, c, is_canvas[r][c], is_color);
                        wm_touch(is_win);
                    }
                }
            }
        }
        
        /* Palette hit test (only on click) */
        if (ev == WM_EV_DOWN && mx >= 280 && mx < 408 && my >= 30 && my < 158) {
            pc = (mx - 280) / 8;
            pr = (my - 30) / 8;
            new_col = pr * 16 + pc;
            if (new_col != is_color) {
                is_color = new_col;
                wm_touch(is_win);
            }
        }
    }
}

void iconstudio_launch(void) {
    int r, c;
    if (wm_window_alive(is_win)) { wm_focus(is_win); return; }
    
    /* Clear canvas to white */
    for (r = 0; r < 32; r++) {
        for (c = 0; c < 32; c++) {
            is_canvas[r][c] = FB_WHITE;
        }
    }
    is_color = FB_BLACK;
    is_tool = TOOL_PEN;
    is_mouse_down = 0;
    
    is_win = wm_create_window("Icon Studio", 80, 40, 420, 320);
    wm_set_close_handler(is_win, is_close_cb);
    wm_set_content_handler(is_win, is_paint);
    wm_set_input_handler(is_win, is_input);
    
    /* Tools */
    is_btn_pen   = wm_add_button(is_win, 280, 180, 50, 20, "Pen");
    is_btn_erase = wm_add_button(is_win, 335, 180, 50, 20, "Erase");
    is_btn_fill  = wm_add_button(is_win, 280, 205, 50, 20, "Fill");
    is_btn_clear = wm_add_button(is_win, 335, 205, 50, 20, "Clear");
    is_btn_save  = wm_add_button(is_win, 280, 240, 105, 24, "Save ICN");
}

int iconstudio_handle_button(int id) {
    int r, c;
    if (id == is_btn_pen) { is_tool = TOOL_PEN; wm_touch(is_win); return 1; }
    if (id == is_btn_erase) { is_tool = TOOL_ERASE; wm_touch(is_win); return 1; }
    if (id == is_btn_fill) { is_tool = TOOL_FILL; wm_touch(is_win); return 1; }
    if (id == is_btn_clear) {
        for (r = 0; r < 32; r++) {
            for (c = 0; c < 32; c++) {
                is_canvas[r][c] = FB_WHITE;
            }
        }
        wm_touch(is_win);
        return 1;
    }
    if (id == is_btn_save) {
        /* Exports raw 1024 bytes of 8-bit indexed pixel data */
        pen_write_file("NEWICON.ICN", (const uint8_t*)is_canvas, 1024);
        wm_popup_adv("Icon Studio", "Saved to NEWICON.ICN!", DLG_ICON_INFO, DLG_BTN_OK, 0);
        return 1;
    }
    return 0;
}