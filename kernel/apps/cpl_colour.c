#include "cpl_colour.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

static int col_win = -1;
static void col_close_cb(void) { col_win = -1; }

/* Secure API to main.c */
extern void settings_update_desk_col(uint8_t c);
extern uint8_t settings_get_desk_col(void);

static void col_paint(int win, int x, int y, int w, int h) {
    int i, r, c_idx;
    uint8_t current = settings_get_desk_col();
    (void)win; (void)w; (void)h;

    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_draw_text(x + 8, y + 6, "Desktop Colour (256):", FB_BLACK);

    /* 16x16 Grid of 14x14 pixel swatches */
    for (i = 0; i < 256; i++) {
        r = i / 16; 
        c_idx = i % 16;
        int sx = x + 8 + c_idx * 14;
        int sy = y + 24 + r * 14;

        wm_fill_rect(sx, sy, 12, 12, (uint8_t)i);

        if (i == current) {
            /* Thick Win9x selection box */
            wm_fill_rect(sx - 2, sy - 2, 16, 2, FB_WHITE);
            wm_fill_rect(sx - 2, sy - 2, 2, 16, FB_WHITE);
            wm_fill_rect(sx - 2, sy + 12, 16, 2, FB_BLACK);
            wm_fill_rect(sx + 12, sy - 2, 2, 16, FB_BLACK);
        } else {
            /* Subtle inset bevel for unselected swatches */
            wm_fill_rect(sx, sy, 12, 1, FB_DARK_GREY);
            wm_fill_rect(sx, sy, 1, 12, FB_DARK_GREY);
            wm_fill_rect(sx + 11, sy, 1, 12, FB_DARK_GREY);
            wm_fill_rect(sx, sy + 11, 12, 1, FB_DARK_GREY);
        }
    }
}

static void col_input(int win, int ev, int mx, int my) {
    (void)win;
    if (ev != WM_EV_DOWN) return;

    /* Hit test the 16x16 grid */
    if (mx >= 8 && mx < 8 + 16 * 14 && my >= 24 && my < 24 + 16 * 14) {
        int c_idx = (mx - 8) / 14;
        int r = (my - 24) / 14;
        if ((mx - 8) % 14 < 12 && (my - 24) % 14 < 12) {
            uint8_t new_col = (uint8_t)(r * 16 + c_idx);
            settings_update_desk_col(new_col);
            wm_touch(col_win);
        }
    }
}

void cpl_colour_launch(void) {
    if (wm_window_alive(col_win)) { wm_focus(col_win); return; }
    col_win = wm_create_window("Colours", 150, 80, 240, 270);
    wm_set_close_handler(col_win, col_close_cb);
    wm_set_content_handler(col_win, col_paint);
    wm_set_input_handler(col_win, col_input);
}