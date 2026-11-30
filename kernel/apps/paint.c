#include "paint.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <mm/heap.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

/* Freestanding absolute value macro */
#define ABS(x) ((x) < 0 ? -(x) : (x))

/* Local outline drawer using the public wm_fill_rect API */
static void draw_outline(int x, int y, int w, int h, uint8_t color) {
    wm_fill_rect(x, y, w, 1, color);
    wm_fill_rect(x, y + h - 1, w, 1, color);
    wm_fill_rect(x, y, 1, h, color);
    wm_fill_rect(x + w - 1, y, 1, h, color);
}

/* ==========================================
 * CANVAS & UI DIMENSIONS
 * ========================================== */
#define CANVAS_W 500
#define CANVAS_H 340
#define TOOLBAR_W 44
#define PALETTE_H 44

/* ==========================================
 * TOOLS & STATE
 * ========================================== */
typedef enum {
    TOOL_PENCIL, TOOL_ERASER, TOOL_FILL, TOOL_PICKER,
    TOOL_LINE, TOOL_RECT, TOOL_ELLIPSE, TOOL_BEZIER
} paint_tool_t;

static int paint_win = -1;
static void paint_close_cb(void) { paint_win = -1; }

static uint8_t *canvas_buf = 0;
static paint_tool_t current_tool = TOOL_PENCIL;
static uint8_t primary_color = FB_BLACK;
static uint8_t secondary_color = FB_WHITE;

/* Mouse & Shape State */
static int mouse_down = 0;
static int start_x = 0, start_y = 0;
static int last_x = 0, last_y = 0;

/* Bézier State Machine */
static int bezier_state = 0;
static int bez_p0_x, bez_p0_y, bez_p1_x, bez_p1_y;

/* 16-Color VGA Palette */
static const uint8_t paint_palette[16] = {
    FB_BLACK, FB_DARK_GREY, FB_LIGHT_GREY, FB_WHITE,
    FB_RED, FB_GREEN, FB_BLUE, FB_YELLOW,
    FB_CYAN, FB_MAGENTA, FB_BROWN, FB_LIGHT_GREEN,
    FB_LIGHT_BLUE, FB_LIGHT_CYAN, FB_LIGHT_RED, FB_LIGHT_MAGENTA
};

/* ==========================================
 * CORE GRAPHICS ALGORITHMS (Buffer Only)
 * ========================================== */
static inline void set_pixel(int x, int y, uint8_t color) {
    if (x >= 0 && x < CANVAS_W && y >= 0 && y < CANVAS_H) {
        canvas_buf[y * CANVAS_W + x] = color;
    }
}

static void draw_line_buf(int x0, int y0, int x1, int y1, uint8_t color) {
    int dx = ABS(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -ABS(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    while (1) {
        set_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_ellipse_buf(int cx, int cy, int rx, int ry, uint8_t color) {
    int x = 0, y = ry;
    int rx2 = rx * rx, ry2 = ry * ry;
    int p1 = ry2 - (rx2 * ry) + (rx2 / 4);
    int dx = 2 * ry2 * x, dy = 2 * rx2 * y;
    while (dx < dy) {
        set_pixel(cx + x, cy + y, color); set_pixel(cx - x, cy + y, color);
        set_pixel(cx + x, cy - y, color); set_pixel(cx - x, cy - y, color);
        if (p1 < 0) { x++; dx += 2 * ry2; p1 += dx + ry2; }
        else { x++; y--; dx += 2 * ry2; dy -= 2 * rx2; p1 += dx - dy + ry2; }
    }
    int p2 = ry2 * (x * 2 + 1) * (x * 2 + 1) / 4 + rx2 * (y - 1) * (y - 1) - rx2 * ry2;
    while (y >= 0) {
        set_pixel(cx + x, cy + y, color); set_pixel(cx - x, cy + y, color);
        set_pixel(cx + x, cy - y, color); set_pixel(cx - x, cy - y, color);
        if (p2 > 0) { y--; dy -= 2 * rx2; p2 += rx2 - dy; }
        else { y--; x++; dx += 2 * ry2; dy -= 2 * rx2; p2 += dx - dy + rx2; }
    }
}

static void draw_bezier_buf(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t color) {
    int steps = 100, prev_x = x0, prev_y = y0;
    for (int i = 1; i <= steps; i++) {
        int t = (i * 1024) / steps, u = 1024 - t;
        int px = (u * u * x0 + 2 * u * t * x1 + t * t * x2) >> 20;
        int py = (u * u * y0 + 2 * u * t * y1 + t * t * y2) >> 20;
        draw_line_buf(prev_x, prev_y, px, py, color);
        prev_x = px; prev_y = py;
    }
}

static void flood_fill(int x, int y, uint8_t new_c) {
    uint8_t target = canvas_buf[y * CANVAS_W + x];
    if (target == new_c) return;
    int stack_x[2048], stack_y[2048], sp = 0;
    stack_x[sp] = x; stack_y[sp] = y; sp++;
    while (sp > 0) {
        sp--;
        int cx = stack_x[sp], cy = stack_y[sp];
        if (cx < 0 || cx >= CANVAS_W || cy < 0 || cy >= CANVAS_H) continue;
        if (canvas_buf[cy * CANVAS_W + cx] != target) continue;
        int left = cx;
        while (left > 0 && canvas_buf[cy * CANVAS_W + left - 1] == target) left--;
        int right = cx;
        while (right < CANVAS_W - 1 && canvas_buf[cy * CANVAS_W + right + 1] == target) right++;
        for (int i = left; i <= right; i++) canvas_buf[cy * CANVAS_W + i] = new_c;
        if (cy > 0) {
            for (int i = left; i <= right; i++) {
                if (canvas_buf[(cy - 1) * CANVAS_W + i] == target) {
                    if (sp < 2048) { stack_x[sp] = i; stack_y[sp] = cy - 1; sp++; }
                    while(i <= right && canvas_buf[(cy - 1) * CANVAS_W + i] == target) i++;
                }
            }
        }
        if (cy < CANVAS_H - 1) {
            for (int i = left; i <= right; i++) {
                if (canvas_buf[(cy + 1) * CANVAS_W + i] == target) {
                    if (sp < 2048) { stack_x[sp] = i; stack_y[sp] = cy + 1; sp++; }
                    while(i <= right && canvas_buf[(cy + 1) * CANVAS_W + i] == target) i++;
                }
            }
        }
    }
}

/* ==========================================
 * UI DRAWING PRIMITIVES
 * ========================================== */
static void draw_tool_icon(int tx, int ty, int tool, int selected) {
    uint8_t bg = selected ? FB_WHITE : FB_LIGHT_GREY;
    uint8_t border = selected ? FB_BLACK : FB_DARK_GREY;
    wm_fill_rect(tx, ty, 20, 20, bg);
    draw_outline(tx, ty, 20, 20, border);
    
    if (tool == TOOL_PENCIL) draw_line_buf(tx+4, ty+15, tx+15, ty+4, FB_BLACK);
    else if (tool == TOOL_ERASER) wm_fill_rect(tx+6, ty+8, 10, 6, FB_DARK_GREY);
    else if (tool == TOOL_FILL) wm_fill_rect(tx+8, ty+6, 4, 10, FB_BLUE);
    else if (tool == TOOL_PICKER) { draw_line_buf(tx+5, ty+15, tx+10, ty+10, FB_BLACK); draw_line_buf(tx+10, ty+10, tx+15, ty+5, FB_RED); }
    else if (tool == TOOL_LINE) draw_line_buf(tx+4, ty+15, tx+15, ty+4, FB_BLACK);
    else if (tool == TOOL_RECT) { wm_fill_rect(tx+5, ty+5, 10, 10, FB_WHITE); draw_outline(tx+5, ty+5, 10, 10, FB_BLACK); }
    else if (tool == TOOL_ELLIPSE) draw_ellipse_buf(tx+10, ty+10, 6, 4, FB_BLACK);
    else if (tool == TOOL_BEZIER) { draw_line_buf(tx+4, ty+15, tx+10, ty+4, FB_DARK_GREY); draw_line_buf(tx+10, ty+4, tx+16, ty+15, FB_DARK_GREY); draw_bezier_buf(tx+4, ty+15, tx+10, ty+4, tx+16, ty+15, FB_BLACK); }
}

/* ==========================================
 * FILE MENU & BMP EXPORT
 * ========================================== */
#pragma pack(push, 1)
typedef struct { uint16_t type; uint32_t size; uint16_t r1, r2; uint32_t offset; } BMPFileHeader;
typedef struct { uint32_t size; int32_t w, h; uint16_t planes, bpp; uint32_t comp, img_size; int32_t x_ppm, y_ppm; uint32_t c_used, c_imp; } BMPInfoHeader;
#pragma pack(pop)

static void save_bmp(const char *filename) {
    uint32_t row_size = (CANVAS_W * 3 + 3) & ~3;
    uint32_t img_size = row_size * CANVAS_H;
    uint8_t *buf = kmalloc(sizeof(BMPFileHeader) + sizeof(BMPInfoHeader) + img_size);
    if (!buf) return;
    BMPFileHeader *fh = (BMPFileHeader *)buf;
    fh->type = 0x4D42; fh->size = 54 + img_size; fh->offset = 54;
    BMPInfoHeader *ih = (BMPInfoHeader *)(buf + 14);
    ih->size = 40; ih->w = CANVAS_W; ih->h = CANVAS_H; ih->planes = 1; ih->bpp = 24; ih->img_size = img_size;
    uint8_t rgb_map[16][3] = {
        {0,0,0}, {128,128,128}, {192,192,192}, {255,255,255},
        {128,0,0}, {0,128,0}, {0,0,128}, {128,128,0},
        {0,128,128}, {128,0,128}, {128,64,0}, {0,255,0},
        {0,0,255}, {0,255,255}, {255,0,0}, {255,0,255}
    };
    uint8_t *pixels = buf + 54;
    for (int y = 0; y < CANVAS_H; y++) {
        for (int x = 0; x < CANVAS_W; x++) {
            uint8_t c = canvas_buf[(CANVAS_H - 1 - y) * CANVAS_W + x];
            int idx = 0;
            for(int i=0; i<16; i++) if(paint_palette[i] == c) { idx = i; break; }
            pixels[y * row_size + x * 3 + 0] = rgb_map[idx][2];
            pixels[y * row_size + x * 3 + 1] = rgb_map[idx][1];
            pixels[y * row_size + x * 3 + 2] = rgb_map[idx][0];
        }
    }
    pen_write_file(filename, buf, 54 + img_size);
    kfree(buf);
}

static const char *paint_menu_items[] = { "New Canvas", "Save as BMP" };
static void paint_menu_cb(int item) {
    if (item == 0) {
        for (int i = 0; i < CANVAS_W * CANVAS_H; i++) canvas_buf[i] = FB_WHITE;
        wm_touch(paint_win);
    } else if (item == 1) {
        save_bmp("ARTWORK.BMP");
        wm_popup_adv("Paint", "Saved to ARTWORK.BMP", DLG_ICON_INFO, DLG_BTN_OK, 0);
    }
}

/* ==========================================
 * MAIN PAINT CALLBACKS
 * ========================================== */
static void paint_paint(int win, int x, int y, int w, int h) {
    (void)win;
    
    /* 1. Base Background */
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    /* 2. Toolbar (Left) */
    wm_fill_rect(x, y, TOOLBAR_W, h - PALETTE_H, FB_LIGHT_GREY);
    wm_fill_rect(x + TOOLBAR_W - 1, y, 1, h - PALETTE_H, FB_DARK_GREY);
    for (int i = 0; i < 8; i++) {
        int tx = x + 4 + (i % 2) * 22;
        int ty = y + 8 + (i / 2) * 24;
        draw_tool_icon(tx, ty, i, i == current_tool);
    }

    /* 3. Palette (Bottom) */
    int pal_y = y + h - PALETTE_H;
    wm_fill_rect(x, pal_y, w, PALETTE_H, FB_LIGHT_GREY);
    wm_fill_rect(x, pal_y, w, 1, FB_DARK_GREY);
    
    /* Primary/Secondary indicators */
    wm_fill_rect(x + 6, pal_y + 8, 24, 24, primary_color);
    draw_outline(x + 6, pal_y + 8, 24, 24, FB_BLACK);
    wm_fill_rect(x + 18, pal_y + 16, 24, 24, secondary_color);
    draw_outline(x + 18, pal_y + 16, 24, 24, FB_DARK_GREY);

    /* Palette Swatches */
    int swatch_x = x + TOOLBAR_W + 10;
    for (int i = 0; i < 16; i++) {
        int cx = swatch_x + (i % 8) * 18;
        int cy = pal_y + 6 + (i / 8) * 18;
        wm_fill_rect(cx, cy, 16, 16, paint_palette[i]);
        draw_outline(cx, cy, 16, 16, FB_DARK_GREY);
    }

    /* 4. Canvas Area (Center) */
    int canvas_x = x + TOOLBAR_W;
    int canvas_y = y;
    
    /* Sunken Bevel for Canvas */
    wm_fill_rect(canvas_x, canvas_y, CANVAS_W + 4, CANVAS_H + 4, FB_DARK_GREY);
    wm_fill_rect(canvas_x + 1, canvas_y + 1, CANVAS_W + 2, CANVAS_H + 2, FB_WHITE);
    
    /* Clear the canvas area to white to eliminate eraser/smearing artifacts */
    wm_fill_rect(canvas_x + 2, canvas_y + 2, CANVAS_W, CANVAS_H, FB_WHITE);

    /* Blit Canvas Buffer (Optimized: Skip white pixels) */
    for (int j = 0; j < CANVAS_H; j++) {
        for (int i = 0; i < CANVAS_W; i++) {
            uint8_t c = canvas_buf[j * CANVAS_W + i];
            if (c != FB_WHITE) {
                wm_fill_rect(canvas_x + 2 + i, canvas_y + 2 + j, 1, 1, c);
            }
        }
    }
}

static void paint_input(int win, int ev, int mx, int my) {
    (void)win;
    
    /* Client area dimensions */
    int client_h = CANVAS_H + PALETTE_H;
    
    /* Canvas offset relative to client area */
    int canvas_off_x = TOOLBAR_W + 2;
    int canvas_off_y = 2;

    if (ev == WM_EV_DOWN) {
        /* 1. Toolbar Click */
        if (mx < TOOLBAR_W && my >= 8 && my < client_h - PALETTE_H) {
            int tool = ((my - 8) / 24) * 2 + ((mx - 4) / 22);
            if (tool >= 0 && tool < 8) { 
                current_tool = tool; 
                bezier_state = 0; 
                wm_touch(paint_win); 
            }
            return;
        }

        /* 2. Palette Click */
        if (my >= client_h - PALETTE_H) {
            int swatch_x = TOOLBAR_W + 10;
            if (mx >= swatch_x && mx < swatch_x + 144) {
                int idx = ((my - (client_h - PALETTE_H) - 6) / 18) * 8 + ((mx - swatch_x) / 18);
                if (idx >= 0 && idx < 16) { 
                    primary_color = paint_palette[idx]; 
                    wm_touch(paint_win); 
                }
            }
            return;
        }

        /* 3. Canvas Click */
        int px = mx - canvas_off_x;
        int py = my - canvas_off_y;
        if (px >= 0 && px < CANVAS_W && py >= 0 && py < CANVAS_H) {
            mouse_down = 1;
            start_x = px; start_y = py;
            last_x = px; last_y = py;

            if (current_tool == TOOL_PENCIL || current_tool == TOOL_ERASER) {
                set_pixel(px, py, current_tool == TOOL_ERASER ? FB_WHITE : primary_color);
                wm_touch(paint_win);
            } else if (current_tool == TOOL_FILL) {
                flood_fill(px, py, primary_color);
                wm_touch(paint_win);
            } else if (current_tool == TOOL_PICKER) {
                primary_color = canvas_buf[py * CANVAS_W + px];
                wm_touch(paint_win);
            } else if (current_tool == TOOL_BEZIER) {
                if (bezier_state == 0) { bez_p0_x = px; bez_p0_y = py; bezier_state = 1; }
                else if (bezier_state == 1) { bez_p1_x = px; bez_p1_y = py; bezier_state = 2; }
                else if (bezier_state == 2) {
                    draw_bezier_buf(bez_p0_x, bez_p0_y, bez_p1_x, bez_p1_y, px, py, primary_color);
                    bezier_state = 0;
                    wm_touch(paint_win);
                }
            }
        }
    } 
    else if (ev == WM_EV_MOVE && mouse_down) {
        int px = mx - canvas_off_x;
        int py = my - canvas_off_y;
        if (px < 0) px = 0; if (px >= CANVAS_W) px = CANVAS_W - 1;
        if (py < 0) py = 0; if (py >= CANVAS_H) py = CANVAS_H - 1;

        if (current_tool == TOOL_PENCIL || current_tool == TOOL_ERASER) {
            draw_line_buf(last_x, last_y, px, py, current_tool == TOOL_ERASER ? FB_WHITE : primary_color);
            last_x = px; last_y = py;
            wm_touch(paint_win);
        }
        /* Shape tools (Line/Rect/Ellipse) do nothing on drag. 
           They commit to the buffer only on WM_EV_UP. */
    } 
    else if (ev == WM_EV_UP) {
        if (mouse_down) {
            int px = mx - canvas_off_x;
            int py = my - canvas_off_y;
            if (px < 0) px = 0; if (px >= CANVAS_W) px = CANVAS_W - 1;
            if (py < 0) py = 0; if (py >= CANVAS_H) py = CANVAS_H - 1;

            if (current_tool == TOOL_LINE) {
                draw_line_buf(start_x, start_y, px, py, primary_color);
            } else if (current_tool == TOOL_RECT) {
                draw_line_buf(start_x, start_y, px, start_y, primary_color);
                draw_line_buf(px, start_y, px, py, primary_color);
                draw_line_buf(px, py, start_x, py, primary_color);
                draw_line_buf(start_x, py, start_x, start_y, primary_color);
            } else if (current_tool == TOOL_ELLIPSE) {
                int rx = ABS(px - start_x) / 2;
                int ry = ABS(py - start_y) / 2;
                int cx_e = start_x + (px - start_x) / 2;
                int cy_e = start_y + (py - start_y) / 2;
                draw_ellipse_buf(cx_e, cy_e, rx, ry, primary_color);
            }
            wm_touch(paint_win);
        }
        mouse_down = 0;
    }
}

/* ==========================================
 * LAUNCHER
 * ========================================== */
void paint_launch(void) {
    if (wm_window_alive(paint_win)) { wm_focus(paint_win); return; }
    
    if (!canvas_buf) {
        canvas_buf = kmalloc(CANVAS_W * CANVAS_H);
        for (int i = 0; i < CANVAS_W * CANVAS_H; i++) canvas_buf[i] = FB_WHITE;
    }

    /* Window size includes client area + borders + title bar */
    paint_win = wm_create_window("StratOS Paint", 50, 50, CANVAS_W + TOOLBAR_W + 8, CANVAS_H + PALETTE_H + 32);
    wm_set_close_handler(paint_win, paint_close_cb);
    wm_set_content_handler(paint_win, paint_paint);
    wm_set_input_handler(paint_win, paint_input);
    wm_set_min_size(paint_win, CANVAS_W + TOOLBAR_W + 8, CANVAS_H + PALETTE_H + 32);
}