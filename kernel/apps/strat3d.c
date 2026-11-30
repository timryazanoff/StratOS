#include "strat3d.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <lib/libstrat.h>

static int s3d_win = -1;
static void s3d_close_cb(void) { s3d_win = -1; }

static int s3d_angle_x = 0;
static int s3d_angle_y = 0;
static int s3d_mouse_down = 0;
static int s3d_last_mx = 0, s3d_last_my = 0;

/* 64-step Sine table scaled to 1024 (where 1024 = 1.0) */
static const int16_t sin32k[64] = {
    0, 3211, 6392, 9511, 12539, 15446, 18204, 20787, 23169, 25329, 27244, 28897, 30272, 31356, 32137, 32609,
    32767, 32609, 32137, 31356, 30272, 28897, 27244, 25329, 23169, 20787, 18204, 15446, 12539, 9511, 6392, 3211,
    0, -3211, -6392, -9511, -12539, -15446, -18204, -20787, -23169, -25329, -27244, -28897, -30272, -31356, -32137, -32609,
    -32768, -32609, -32137, -31356, -30272, -28897, -27244, -25329, -23169, -20787, -18204, -15446, -12539, -9511, -6392, -3211
};

/* Fast Integer Sine/Cosine (Shift right by 5 to scale from 32767 down to ~1024) */
#define SIN(a) (sin32k[(a) & 63] >> 5)
#define COS(a) (sin32k[((a) + 16) & 63] >> 5)

/* Cube Vertices (Radius 40) */
static const int cube_v[8][3] = {
    {-40, -40, -40}, { 40, -40, -40}, { 40,  40, -40}, {-40,  40, -40},
    {-40, -40,  40}, { 40, -40,  40}, { 40,  40,  40}, {-40,  40,  40}
};

/* Faces (Quads) */
static const int faces[6][4] = {
    {0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4},
    {2, 3, 7, 6}, {0, 3, 7, 4}, {1, 2, 6, 5}
};

static const uint8_t colors[6] = {
    FB_RED, FB_GREEN, FB_BLUE, FB_YELLOW, FB_CYAN, FB_MAGENTA
};

/* ==========================================
 * BULLETPROOF INTEGER SCANLINE FILLER
 * ========================================== */
static void fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t col) {
    int t, xa, xb, y;
    
    if (y0 > y1) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y0 > y2) { t = x0; x0 = x2; x2 = t; t = y0; y0 = y2; y2 = t; }
    if (y1 > y2) { t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }

    if (y0 == y2) return;

    int dx1 = x1 - x0, dy1 = y1 - y0;
    int dx2 = x2 - x0, dy2 = y2 - y0;
    int dx3 = x2 - x1, dy3 = y2 - y1;

    for (y = y0; y <= y2; y++) {
        if (y < y1) {
            xa = x0 + (dy1 ? (dx1 * (y - y0)) / dy1 : 0);
            xb = x0 + (dy2 ? (dx2 * (y - y0)) / dy2 : 0);
        } else {
            xa = x1 + (dy3 ? (dx3 * (y - y1)) / dy3 : 0);
            xb = x0 + (dy2 ? (dx2 * (y - y0)) / dy2 : 0);
        }
        if (xa > xb) { t = xa; xa = xb; xb = t; }
        wm_fill_rect(xa, y, xb - xa + 1, 1, col);
    }
}

/* ==========================================
 * PAINT ROUTINE (Strictly Passive)
 * ========================================== */
static void s3d_paint(int win, int x, int y, int w, int h) {
    int i, j, f, v0, v1, v2, v3;
    int sx[8], sy[8], sz[8];
    int order[6], z_sum[6];
    int cx = x + w / 2;
    int cy = y + h / 2;

    wm_fill_rect(x, y, w, h, FB_BLACK);

    /* Transform Vertices */
    for (i = 0; i < 8; i++) {
        int vx = cube_v[i][0], vy = cube_v[i][1], vz = cube_v[i][2];
        
        /* Rotate Y */
        int x1 = (vx * COS(s3d_angle_y) - vz * SIN(s3d_angle_y)) >> 10;
        int z1 = (vx * SIN(s3d_angle_y) + vz * COS(s3d_angle_y)) >> 10;
        
        /* Rotate X */
        int y1 = (vy * COS(s3d_angle_x) - z1 * SIN(s3d_angle_x)) >> 10;
        int z2 = (vy * SIN(s3d_angle_x) + z1 * COS(s3d_angle_x)) >> 10;

        sz[i] = z2;
        int z_off = z2 + 200; /* Camera distance */
        if (z_off < 20) z_off = 20; /* Hard clamp to prevent division by zero */
        
        sx[i] = (x1 * 200) / z_off + cx;
        sy[i] = (y1 * 200) / z_off + cy;
    }

    /* Painter's Algorithm Setup */
    for (i = 0; i < 6; i++) {
        order[i] = i;
        z_sum[i] = sz[faces[i][0]] + sz[faces[i][1]] + sz[faces[i][2]] + sz[faces[i][3]];
    }

    /* Bubble Sort Faces (Back to Front) */
    for (i = 0; i < 5; i++) {
        for (j = 0; j < 5 - i; j++) {
            if (z_sum[order[j]] < z_sum[order[j+1]]) {
                int t = order[j]; order[j] = order[j+1]; order[j+1] = t;
            }
        }
    }

    /* Draw Faces */
    for (i = 0; i < 6; i++) {
        f = order[i];
        v0 = faces[f][0]; v1 = faces[f][1]; v2 = faces[f][2]; v3 = faces[f][3];
        
        /* Backface Culling (2D Cross Product) */
        int dx1 = sx[v1] - sx[v0], dy1 = sy[v1] - sy[v0];
        int dx2 = sx[v2] - sx[v0], dy2 = sy[v2] - sy[v0];
        
        if (dx1 * dy2 - dy1 * dx2 < 0) {
            fill_tri(sx[v0], sy[v0], sx[v1], sy[v1], sx[v2], sy[v2], colors[f]);
            fill_tri(sx[v0], sy[v0], sx[v2], sy[v2], sx[v3], sy[v3], colors[f]);
        }
    }
}

/* ==========================================
 * MOUSE INTERACTION
 * ========================================== */
static void s3d_input(int win, int ev, int x, int y) {
    (void)win;
    if (ev == WM_EV_DOWN) {
        s3d_mouse_down = 1; 
        s3d_last_mx = x; s3d_last_my = y;
    } else if (ev == WM_EV_MOVE && s3d_mouse_down) {
        s3d_angle_y += (x - s3d_last_mx);
        s3d_angle_x += (y - s3d_last_my);
        s3d_last_mx = x; s3d_last_my = y;
        wm_touch(s3d_win); /* Mark dirty ONLY on user interaction */
    } else if (ev == WM_EV_UP) {
        s3d_mouse_down = 0;
    }
}

/* ==========================================
 * ANIMATION TICK (Called from main.c)
 * ========================================== */
void strat3d_tick(void) {
    if (s3d_win < 0 || !wm_window_alive(s3d_win)) return;
    
    /* Auto-rotate gently only when the user isn't dragging */
    if (!s3d_mouse_down) {
        s3d_angle_x += 1;
        s3d_angle_y += 2;
        wm_touch(s3d_win); /* Mark dirty exactly once per frame */
    }
}

void strat3d_launch(void) {
    if (wm_window_alive(s3d_win)) { wm_focus(s3d_win); return; }
    s3d_win = wm_create_window("Strat3D Engine", 150, 100, 250, 250);
    wm_set_close_handler(s3d_win, s3d_close_cb);
    wm_set_content_handler(s3d_win, s3d_paint);
    wm_set_input_handler(s3d_win, s3d_input);
    wm_set_min_size(s3d_win, 150, 150);
}