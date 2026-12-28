#include <api/tapioca/tapioca.h>
#include "paint.h"

/* ==========================================
 * LOCAL MATH HELPER
 * ========================================== */
static inline int local_abs(int x) {
    return (x < 0) ? -x : x;
}

/* ==========================================
 * CANVAS & GRID DEFINITIONS
 * ========================================== */
#define MAX_CANVAS_W 250
#define MAX_CANVAS_H 200
#define CELL_SIZE 4
static int canvas_ox = 10;
static int canvas_oy = 40;

static int view_w = 100;
static int view_h = 75;

#define TOOL_PENCIL 0
#define TOOL_BRUSH  1
#define TOOL_LINE   2
#define TOOL_RECT   3

/* Fallback for Resize Event if not in main TAPIoca header */
#ifndef STRAT_EV_RESIZE
#define STRAT_EV_RESIZE 99
#endif

/* ==========================================
 * STATE & BUFFERS
 * UPGRADED TO uint32_t TO PREVENT 16-BIT TRUNCATION
 * ========================================== */
static strat_win_t paint_win_id = STRAT_WIN_INVALID;
static uint32_t canvas_base[MAX_CANVAS_W * MAX_CANVAS_H];
static uint32_t canvas_temp[MAX_CANVAS_W * MAX_CANVAS_H];
static int current_tool = TOOL_PENCIL;
static int current_color = 0;
static int is_drawing = 0;
static int start_cx = 0, start_cy = 0;
static int last_cx = -1, last_cy = -1;

/* 8 Classic Colors mapped to TAPIoca 16-bit High Color */
static const uint32_t palette[8] = {
    STRAT_COLOR_BLACK, STRAT_COLOR_WHITE, STRAT_COLOR_DARK_GREY, STRAT_COLOR_LIGHT_GREY,
    STRAT_COLOR_RED, STRAT_COLOR_GREEN, STRAT_COLOR_BLUE, STRAT_COLOR_YELLOW
};

static const char *tool_names[4] = { "Pencil", "Brush", "Line", "Rect" };

/* ==========================================
 * BUFFER MANAGEMENT
 * ========================================== */
static void copy_to_temp(void) {
    for (int i = 0; i < MAX_CANVAS_W * MAX_CANVAS_H; i++) canvas_temp[i] = canvas_base[i];
}

static void commit_temp(void) {
    for (int i = 0; i < MAX_CANVAS_W * MAX_CANVAS_H; i++) canvas_base[i] = canvas_temp[i];
}

static void clear_canvas(void) {
    for (int i = 0; i < MAX_CANVAS_W * MAX_CANVAS_H; i++) {
        canvas_base[i] = STRAT_COLOR_WHITE;
        canvas_temp[i] = STRAT_COLOR_WHITE;
    }
}

/* ==========================================
 * DRAWING PRIMITIVES (Bounds-Checked)
 * ========================================== */
static void plot_cell(int cx, int cy, uint32_t col) {
    if (cx >= 0 && cx < view_w && cy >= 0 && cy < view_h) {
        canvas_temp[cy * MAX_CANVAS_W + cx] = col;
    }
}

static void draw_brush(int cx, int cy, uint32_t col) {
    plot_cell(cx, cy, col);
    plot_cell(cx + 1, cy, col);
    plot_cell(cx, cy + 1, col);
    plot_cell(cx + 1, cy + 1, col);
}

/* Bresenham's Line Algorithm */
static void draw_line(int x0, int y0, int x1, int y1, uint32_t col) {
    int dx = local_abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -local_abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    for (;;) {
        plot_cell(x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Rectangle Outline */
static void draw_rect_outline(int x0, int y0, int x1, int y1, uint32_t col) {
    int minx = x0 < x1 ? x0 : x1, maxx = x0 > x1 ? x0 : x1;
    int miny = y0 < y1 ? y0 : y1, maxy = y0 > y1 ? y0 : y1;
    for (int x = minx; x <= maxx; x++) {
        plot_cell(x, miny, col);
        plot_cell(x, maxy, col);
    }
    for (int y = miny; y <= maxy; y++) {
        plot_cell(minx, y, col);
        plot_cell(maxx, y, col);
    }
}

/* ==========================================
 * UI PAINTING
 * ========================================== */
static void paint_paint(strat_win_t win, int x, int y, int w, int h) {
    (void)win;
    int i, cx, cy;
    
    strat_gui_fill_rect(x, y, w, h, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, y, w, 35, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(x, y + 35, w, 1, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(x, y + 36, w, 1, STRAT_COLOR_WHITE);

    for (i = 0; i < 4; i++) {
        int bx = x + 10 + (i * 55);
        int by = y + 8;
        int bw = 50, bh = 20;
        uint32_t face = (i == current_tool) ? STRAT_COLOR_DARK_GREY : STRAT_COLOR_LIGHT_GREY;
        uint32_t text_col = (i == current_tool) ? STRAT_COLOR_WHITE : STRAT_COLOR_BLACK;
        
        strat_gui_fill_rect(bx, by, bw, bh, face);
        if (i != current_tool) {
            strat_gui_fill_rect(bx, by, bw, 1, STRAT_COLOR_WHITE);
            strat_gui_fill_rect(bx, by, 1, bh, STRAT_COLOR_WHITE);
            strat_gui_fill_rect(bx, by + bh - 1, bw, 1, STRAT_COLOR_BLACK);
            strat_gui_fill_rect(bx + bw - 1, by, 1, bh, STRAT_COLOR_BLACK);
        } else {
            strat_gui_fill_rect(bx, by, bw, 1, STRAT_COLOR_BLACK);
            strat_gui_fill_rect(bx, by, 1, bh, STRAT_COLOR_BLACK);
            strat_gui_fill_rect(bx, by + bh - 1, bw, 1, STRAT_COLOR_WHITE);
            strat_gui_fill_rect(bx + bw - 1, by, 1, bh, STRAT_COLOR_WHITE);
        }
        strat_gui_draw_text(bx + 8, by + 6, tool_names[i], text_col);
    }

    int clx = x + 240, cly = y + 8, clw = 45, clh = 20;
    strat_gui_fill_rect(clx, cly, clw, clh, STRAT_COLOR_LIGHT_GREY);
    strat_gui_fill_rect(clx, cly, clw, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(clx, cly, 1, clh, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(clx, cly + clh - 1, clw, 1, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(clx + clw - 1, cly, 1, clh, STRAT_COLOR_BLACK);
    strat_gui_draw_text(clx + 8, cly + 6, "Clear", STRAT_COLOR_BLACK);

    for (i = 0; i < 8; i++) {
        int sx = x + 300 + (i * 14);
        int sy = y + 8;
        strat_gui_fill_rect(sx, sy, 12, 12, palette[i]);
        if (i == current_color) {
            strat_gui_fill_rect(sx - 1, sy - 1, 14, 1, STRAT_COLOR_BLACK);
            strat_gui_fill_rect(sx - 1, sy - 1, 1, 14, STRAT_COLOR_BLACK);
            strat_gui_fill_rect(sx - 1, sy + 12, 14, 1, STRAT_COLOR_BLACK);
            strat_gui_fill_rect(sx + 12, sy - 1, 1, 14, STRAT_COLOR_BLACK);
        } else {
            strat_gui_fill_rect(sx, sy, 12, 1, STRAT_COLOR_DARK_GREY);
            strat_gui_fill_rect(sx, sy, 1, 12, STRAT_COLOR_DARK_GREY);
            strat_gui_fill_rect(sx, sy + 11, 12, 1, STRAT_COLOR_WHITE);
            strat_gui_fill_rect(sx + 11, sy, 1, 12, STRAT_COLOR_WHITE);
        }
    }

    int avail_w = w - (canvas_ox * 2);
    int avail_h = h - canvas_oy - 10;
    if (avail_w < CELL_SIZE) avail_w = CELL_SIZE;
    if (avail_h < CELL_SIZE) avail_h = CELL_SIZE;
    view_w = avail_w / CELL_SIZE;
    view_h = avail_h / CELL_SIZE;
    if (view_w > MAX_CANVAS_W) view_w = MAX_CANVAS_W;
    if (view_h > MAX_CANVAS_H) view_h = MAX_CANVAS_H;

    int cvw = view_w * CELL_SIZE;
    int cvh = view_h * CELL_SIZE;
    int cvx = x + canvas_ox;
    int cvy = y + canvas_oy;

    strat_gui_fill_rect(cvx - 2, cvy - 2, cvw + 4, cvh + 4, STRAT_COLOR_DARK_GREY);
    strat_gui_fill_rect(cvx - 1, cvy - 1, cvw + 2, 1, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(cvx - 1, cvy - 1, 1, cvh + 2, STRAT_COLOR_BLACK);
    strat_gui_fill_rect(cvx - 1, cvy + cvh, cvw + 2, 1, STRAT_COLOR_WHITE);
    strat_gui_fill_rect(cvx + cvw, cvy - 1, 1, cvh + 2, STRAT_COLOR_WHITE);

    for (cy = 0; cy < view_h; cy++) {
        for (cx = 0; cx < view_w; cx++) {
            uint32_t col = canvas_temp[cy * MAX_CANVAS_W + cx];
            strat_gui_fill_rect(cvx + (cx * CELL_SIZE), cvy + (cy * CELL_SIZE), CELL_SIZE, CELL_SIZE, col);
        }
    }
}

/* ==========================================
 * INPUT ROUTING
 * ========================================== */
static void paint_input(strat_win_t win, int ev, int mx, int my) {
    (void)win;
    if (ev == STRAT_EV_RESIZE) {
        strat_gui_refresh(paint_win_id);
        return;
    }

    int cx = (mx - canvas_ox) / CELL_SIZE;
    int cy = (my - canvas_oy) / CELL_SIZE;
    int in_canvas = (mx >= canvas_ox && mx < canvas_ox + view_w * CELL_SIZE &&
                     my >= canvas_oy && my < canvas_oy + view_h * CELL_SIZE);

    if (ev == STRAT_EV_DOWN) {
        if (my >= 8 && my <= 28) {
            for (int i = 0; i < 4; i++) {
                int bx = 10 + (i * 55);
                if (mx >= bx && mx < bx + 50) {
                    current_tool = i;
                    strat_gui_refresh(paint_win_id);
                    return;
                }
            }
            if (mx >= 240 && mx < 285) {
                clear_canvas();
                strat_gui_refresh(paint_win_id);
                return;
            }
            for (int i = 0; i < 8; i++) {
                int sx = 300 + (i * 14);
                if (mx >= sx && mx < sx + 12) {
                    current_color = i;
                    strat_gui_refresh(paint_win_id);
                    return;
                }
            }
        }

        if (in_canvas) {
            is_drawing = 1;
            start_cx = cx; start_cy = cy;
            last_cx = cx; last_cy = cy;
            copy_to_temp();
            if (current_tool == TOOL_PENCIL) plot_cell(cx, cy, palette[current_color]);
            else if (current_tool == TOOL_BRUSH) draw_brush(cx, cy, palette[current_color]);
            strat_gui_refresh(paint_win_id);
        }
    }
    else if (ev == STRAT_EV_MOVE) {
        if (is_drawing && in_canvas) {
            if (cx == last_cx && cy == last_cy) return;
            if (current_tool == TOOL_PENCIL) {
                plot_cell(cx, cy, palette[current_color]);
            }
            else if (current_tool == TOOL_BRUSH) {
                draw_brush(cx, cy, palette[current_color]);
            }
            else if (current_tool == TOOL_LINE) {
                copy_to_temp();
                draw_line(start_cx, start_cy, cx, cy, palette[current_color]);
            }
            else if (current_tool == TOOL_RECT) {
                copy_to_temp();
                draw_rect_outline(start_cx, start_cy, cx, cy, palette[current_color]);
            }
            last_cx = cx; last_cy = cy;
            strat_gui_refresh(paint_win_id);
        }
    }
    else if (ev == STRAT_EV_UP) {
        if (is_drawing) {
            is_drawing = 0;
            commit_temp();
            strat_gui_refresh(paint_win_id);
        }
    }
}

/* ==========================================
 * LAUNCHER & LIFECYCLE
 * ========================================== */
static void paint_close_cb(void) {
    paint_win_id = STRAT_WIN_INVALID;
}

strat_win_t paint_win(void) { return paint_win_id; }

void paint_launch(void) {
    if (strat_gui_window_alive(paint_win_id)) {
        strat_gui_focus_window(paint_win_id);
        return;
    }
    clear_canvas();
    paint_win_id = strat_gui_create_window("StratPaint", 420, 380);
    strat_gui_set_close_handler(paint_win_id, paint_close_cb);
    strat_gui_set_content_handler(paint_win_id, paint_paint);
    strat_gui_set_input_handler(paint_win_id, paint_input);
    strat_gui_set_min_size(paint_win_id, 300, 200);
}