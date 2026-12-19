#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <lib/libstrat.h>

/* ==========================================
 * LOCAL MATH HELPER
 * Replaces stdlib.h abs() for bare-metal environment
 * ========================================== */
static inline int local_abs(int x) {
    return (x < 0) ? -x : x;
}

/* ==========================================
 * CANVAS & GRID DEFINITIONS
 * MAX buffer prevents heap fragmentation during resize
 * ========================================== */
#define MAX_CANVAS_W 250
#define MAX_CANVAS_H 200
#define CELL_SIZE 4

static int canvas_ox = 10;
static int canvas_oy = 40;

/* Dynamic Viewport (Calculated on the fly) */
static int view_w = 100;
static int view_h = 75;

#define TOOL_PENCIL 0
#define TOOL_BRUSH  1
#define TOOL_LINE   2
#define TOOL_RECT   3

/* ==========================================
 * STATE & BUFFERS
 * ========================================== */
static int paint_win = -1;
static uint8_t canvas_base[MAX_CANVAS_W * MAX_CANVAS_H];
static uint8_t canvas_temp[MAX_CANVAS_W * MAX_CANVAS_H];
static int current_tool = TOOL_PENCIL;
static int current_color = 0; /* Index into palette */
static int is_drawing = 0;
static int start_cx = 0, start_cy = 0;
static int last_cx = -1, last_cy = -1;

/* 8 Classic VGA Colors */
static const uint8_t palette[8] = {
    FB_BLACK, FB_WHITE, FB_DARK_GREY, FB_LIGHT_GREY,
    FB_RED, FB_GREEN, FB_BLUE, FB_YELLOW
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
        canvas_base[i] = FB_WHITE;
        canvas_temp[i] = FB_WHITE;
    }
}

/* ==========================================
 * DRAWING PRIMITIVES (Bounds-Checked)
 * ========================================== */
static void plot_cell(int cx, int cy, uint8_t col) {
    if (cx >= 0 && cx < view_w && cy >= 0 && cy < view_h) {
        canvas_temp[cy * MAX_CANVAS_W + cx] = col;
    }
}

static void draw_brush(int cx, int cy, uint8_t col) {
    plot_cell(cx, cy, col);
    plot_cell(cx + 1, cy, col);
    plot_cell(cx, cy + 1, col);
    plot_cell(cx + 1, cy + 1, col);
}

/* Bresenham's Line Algorithm */
static void draw_line(int x0, int y0, int x1, int y1, uint8_t col) {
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
static void draw_rect_outline(int x0, int y0, int x1, int y1, uint8_t col) {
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
static void paint_paint(int win, int x, int y, int w, int h) {
    (void)win;
    int i, cx, cy;
    
    /* 1. Clear the window background */
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* 2. Toolbar Background & Separator */
    wm_fill_rect(x, y, w, 35, FB_LIGHT_GREY);
    wm_fill_rect(x, y + 35, w, 1, FB_DARK_GREY);
    wm_fill_rect(x, y + 36, w, 1, FB_WHITE);
    
    /* 3. Tool Buttons */
    for (i = 0; i < 4; i++) {
        int bx = x + 10 + (i * 55);
        int by = y + 8;
        int bw = 50, bh = 20;
        uint8_t face = (i == current_tool) ? FB_DARK_GREY : FB_LIGHT_GREY;
        uint8_t text_col = (i == current_tool) ? FB_WHITE : FB_BLACK;
        wm_fill_rect(bx, by, bw, bh, face);
        if (i != current_tool) {
            wm_fill_rect(bx, by, bw, 1, FB_WHITE);
            wm_fill_rect(bx, by, 1, bh, FB_WHITE);
            wm_fill_rect(bx, by + bh - 1, bw, 1, FB_BLACK);
            wm_fill_rect(bx + bw - 1, by, 1, bh, FB_BLACK);
        } else {
            wm_fill_rect(bx, by, bw, 1, FB_BLACK);
            wm_fill_rect(bx, by, 1, bh, FB_BLACK);
            wm_fill_rect(bx, by + bh - 1, bw, 1, FB_WHITE);
            wm_fill_rect(bx + bw - 1, by, 1, bh, FB_WHITE);
        }
        wm_draw_text(bx + 8, by + 6, tool_names[i], text_col);
    }
    
    /* 4. Clear Button */
    int clx = x + 240, cly = y + 8, clw = 45, clh = 20;
    wm_fill_rect(clx, cly, clw, clh, FB_LIGHT_GREY);
    wm_fill_rect(clx, cly, clw, 1, FB_WHITE);
    wm_fill_rect(clx, cly, 1, clh, FB_WHITE);
    wm_fill_rect(clx, cly + clh - 1, clw, 1, FB_BLACK);
    wm_fill_rect(clx + clw - 1, cly, 1, clh, FB_BLACK);
    wm_draw_text(clx + 8, cly + 6, "Clear", FB_BLACK);
    
    /* 5. Color Swatches */
    for (i = 0; i < 8; i++) {
        int sx = x + 300 + (i * 14);
        int sy = y + 8;
        wm_fill_rect(sx, sy, 12, 12, palette[i]);
        if (i == current_color) {
            wm_fill_rect(sx - 1, sy - 1, 14, 1, FB_BLACK);
            wm_fill_rect(sx - 1, sy - 1, 1, 14, FB_BLACK);
            wm_fill_rect(sx - 1, sy + 12, 14, 1, FB_BLACK);
            wm_fill_rect(sx + 12, sy - 1, 1, 14, FB_BLACK);
        } else {
            wm_fill_rect(sx, sy, 12, 1, FB_DARK_GREY);
            wm_fill_rect(sx, sy, 1, 12, FB_DARK_GREY);
            wm_fill_rect(sx, sy + 11, 12, 1, FB_WHITE);
            wm_fill_rect(sx + 11, sy, 1, 12, FB_WHITE);
        }
    }
    
    /* ==========================================
     * LIVE REFLOW: DYNAMIC CANVAS SIZING
     * ========================================== */
    int avail_w = w - (canvas_ox * 2);
    int avail_h = h - canvas_oy - 10; /* 10px bottom padding */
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

    /* 6. Canvas Sunken Bevel */
    wm_fill_rect(cvx - 2, cvy - 2, cvw + 4, cvh + 4, FB_DARK_GREY);
    wm_fill_rect(cvx - 1, cvy - 1, cvw + 2, 1, FB_BLACK);
    wm_fill_rect(cvx - 1, cvy - 1, 1, cvh + 2, FB_BLACK);
    wm_fill_rect(cvx - 1, cvy + cvh, cvw + 2, 1, FB_WHITE);
    wm_fill_rect(cvx + cvw, cvy - 1, 1, cvh + 2, FB_WHITE);
    
    /* 7. Blit the Canvas Buffer to the Screen */
    for (cy = 0; cy < view_h; cy++) {
        for (cx = 0; cx < view_w; cx++) {
            uint8_t col = canvas_temp[cy * MAX_CANVAS_W + cx];
            wm_fill_rect(cvx + (cx * CELL_SIZE), cvy + (cy * CELL_SIZE), CELL_SIZE, CELL_SIZE, col);
        }
    }
}

/* ==========================================
 * INPUT ROUTING
 * ========================================== */
static void paint_input(int win, int ev, int mx, int my) {
    (void)win;
    
    if (ev == 99) { /* WM_EV_RESIZE */
        /* Handled dynamically in paint_paint, just force a redraw */
        wm_touch(paint_win);
        return; 
    }
    
    int cx = (mx - canvas_ox) / CELL_SIZE;
    int cy = (my - canvas_oy) / CELL_SIZE;
    
    int in_canvas = (mx >= canvas_ox && mx < canvas_ox + view_w * CELL_SIZE &&
                     my >= canvas_oy && my < canvas_oy + view_h * CELL_SIZE);

    if (ev == WM_EV_DOWN) {
        /* Toolbar: Tools */
        if (my >= 8 && my <= 28) {
            for (int i = 0; i < 4; i++) {
                int bx = 10 + (i * 55);
                if (mx >= bx && mx < bx + 50) {
                    current_tool = i;
                    wm_touch(paint_win);
                    return;
                }
            }
            /* Toolbar: Clear */
            if (mx >= 240 && mx < 285) {
                clear_canvas();
                wm_touch(paint_win);
                return;
            }
            /* Toolbar: Colors */
            for (int i = 0; i < 8; i++) {
                int sx = 300 + (i * 14);
                if (mx >= sx && mx < sx + 12) {
                    current_color = i;
                    wm_touch(paint_win);
                    return;
                }
            }
        }
        
        /* Canvas Click */
        if (in_canvas) {
            is_drawing = 1;
            start_cx = cx; start_cy = cy;
            last_cx = cx; last_cy = cy;
            copy_to_temp();
            if (current_tool == TOOL_PENCIL) plot_cell(cx, cy, palette[current_color]);
            else if (current_tool == TOOL_BRUSH) draw_brush(cx, cy, palette[current_color]);
            wm_touch(paint_win);
        }
    }
    else if (ev == WM_EV_MOVE) {
        if (is_drawing && in_canvas) {
            if (cx == last_cx && cy == last_cy) return; /* No change */
            if (current_tool == TOOL_PENCIL) {
                plot_cell(cx, cy, palette[current_color]);
            }
            else if (current_tool == TOOL_BRUSH) {
                draw_brush(cx, cy, palette[current_color]);
            }
            else if (current_tool == TOOL_LINE) {
                copy_to_temp(); /* Reset to base to erase old preview line */
                draw_line(start_cx, start_cy, cx, cy, palette[current_color]);
            }
            else if (current_tool == TOOL_RECT) {
                copy_to_temp(); /* Reset to base to erase old preview rect */
                draw_rect_outline(start_cx, start_cy, cx, cy, palette[current_color]);
            }
            last_cx = cx; last_cy = cy;
            wm_touch(paint_win);
        }
    }
    else if (ev == WM_EV_UP) {
        if (is_drawing) {
            is_drawing = 0;
            commit_temp(); /* Make the preview permanent */
            wm_touch(paint_win);
        }
    }
}

/* ==========================================
 * LAUNCHER & LIFECYCLE
 * ========================================== */
static void paint_close_cb(void) {
    paint_win = -1;
}

void paint_launch(void) {
    if (wm_window_alive(paint_win)) {
        wm_focus(paint_win);
        return;
    }
    clear_canvas();
    paint_win = wm_create_window("StratPaint", 80, 40, 420, 380);
    wm_set_close_handler(paint_win, paint_close_cb);
    wm_set_content_handler(paint_win, paint_paint);
    wm_set_input_handler(paint_win, paint_input);
    wm_set_min_size(paint_win, 300, 200); /* Allow shrinking but protect the toolbar */
}