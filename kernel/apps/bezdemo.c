#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

static int bd_win = -1;

/* 4 Control points and their velocities */
static int px[4], py[4];
static int vx[4], vy[4];

/* Fixed-point math (16.16 format) */
typedef int32_t fixed_t;
#define FIXED_SHIFT 16
#define FIXED_ONE   (1 << FIXED_SHIFT)

static int win_w = 300;
static int win_h = 200;

static void init_points(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        px[i] = (i * win_w) / 3;
        py[i] = (i % 2 == 0) ? 20 : win_h - 20;
        vx[i] = (i % 2 == 0) ? 2 : -2;
        vy[i] = (i % 3 == 0) ? 3 : -1;
    }
}

/* Bounce the control points off the window boundaries */
static void update_physics(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        px[i] += vx[i];
        py[i] += vy[i];

        if (px[i] <= 0 || px[i] >= win_w - 1) {
            vx[i] = -vx[i];
            px[i] += vx[i];
        }
        if (py[i] <= 0 || py[i] >= win_h - 1) {
            vy[i] = -vy[i];
            py[i] += vy[i];
        }
    }
}

/* Bresenham's Line Algorithm to connect the curve points */
static void draw_line(int x0, int y0, int x1, int y1, uint8_t color)
{
    int dx = x1 - x0;
    int dy = y1 - y0;
    int sx = (dx > 0) ? 1 : -1;
    int sy = (dy > 0) ? 1 : -1;
    int err, e2;

    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;

    err = dx - dy;

    while (1) {
        fb_put_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

void bezdemo_tick(void)
{
    if (wm_window_alive(bd_win)) {
        update_physics();
        wm_touch(bd_win);
    }
}

static void bd_paint(int win, int x, int y, int w, int h)
{
    int i;
    int steps = 64; /* Number of line segments to draw the curve */
    int prev_x = -1, prev_y = -1;

    (void)win;

    /* Clear the window background to black for maximum contrast */
    wm_fill_rect(x, y, w, h, FB_BLACK);

    /* Draw the control polygon (faint grey lines) */
    for (i = 0; i < 3; i++) {
        draw_line(x + px[i], y + py[i], x + px[i+1], y + py[i+1], FB_DARK_GREY);
    }

    /* 
     * Evaluate the Cubic Bézier Curve using Fixed-Point Math.
     * B(t) = (1-t)^3*P0 + 3*(1-t)^2*t*P1 + 3*(1-t)*t^2*P2 + t^3*P3
     */
    for (i = 0; i <= steps; i++) {
        fixed_t t = (i * FIXED_ONE) / steps;
        fixed_t u = FIXED_ONE - t;

        /* Calculate powers of t and u */
        fixed_t u2 = (u * u) >> FIXED_SHIFT;
        fixed_t u3 = (u2 * u) >> FIXED_SHIFT;
        fixed_t t2 = (t * t) >> FIXED_SHIFT;
        fixed_t t3 = (t2 * t) >> FIXED_SHIFT;

        /* Calculate the weights */
        fixed_t w0 = u3;
        fixed_t w1 = 3 * ((u2 * t) >> FIXED_SHIFT);
        fixed_t w2 = 3 * ((u * t2) >> FIXED_SHIFT);
        fixed_t w3 = t3;

        /* Apply weights to control points */
        fixed_t fx = w0 * px[0] + w1 * px[1] + w2 * px[2] + w3 * px[3];
        fixed_t fy = w0 * py[0] + w1 * py[1] + w2 * py[2] + w3 * py[3];

        int curr_x = (int)(fx >> FIXED_SHIFT);
        int curr_y = (int)(fy >> FIXED_SHIFT);

        if (prev_x != -1) {
            /* Map the step index to the 6x6x6 VESA Color Cube */
            uint8_t r = (i * 5) / steps;
            uint8_t g = ((steps - i) * 5) / steps;
            uint8_t b = 3;
            uint8_t color = 16 + (36 * r) + (6 * g) + b;

            draw_line(x + prev_x, y + prev_y, x + curr_x, y + curr_y, color);
        }
        prev_x = curr_x;
        prev_y = curr_y;
    }

    /* Draw the control points as small white squares */
    for (i = 0; i < 4; i++) {
        wm_fill_rect(x + px[i] - 2, y + py[i] - 2, 5, 5, FB_WHITE);
    }
}

void bezdemo_launch(void)
{
    if (wm_window_alive(bd_win)) {
        wm_focus(bd_win);
        return;
    }
    
    init_points();
    
    bd_win = wm_create_window("BezDemo", 120, 100, win_w + 16, win_h + WM_TITLE_HEIGHT + 16);
    wm_set_content_handler(bd_win, bd_paint);
    wm_touch(bd_win);
}