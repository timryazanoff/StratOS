#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

#define GRID_W 9
#define GRID_H 9
#define NUM_MINES 10
#define CELL_SIZE 16

#define CELL_HIDDEN   0
#define CELL_REVEALED 1
#define CELL_FLAGGED  2

static int ms_win = -1;

static uint8_t grid_mines[GRID_W * GRID_H];
static uint8_t grid_state[GRID_W * GRID_H];
static uint8_t grid_adj[GRID_W * GRID_H];

static int game_over = 0;
static int game_won = 0;
static int flag_mode = 0;

/* ---------- Linear Congruential Generator (PRNG) ---------- */
static uint32_t rng_state = 12345;

static uint32_t rng_next(void)
{
    rng_state = rng_state * 1103515245 + 12345;
    return (rng_state >> 16) & 0x7FFF;
}

/* ---------- Game Logic ---------- */
static void ms_init(void)
{
    int i, x, y, idx, mines_placed = 0;
    
    for (i = 0; i < GRID_W * GRID_H; i++) {
        grid_mines[i] = 0;
        grid_state[i] = CELL_HIDDEN;
        grid_adj[i] = 0;
    }
    
    while (mines_placed < NUM_MINES) {
        idx = rng_next() % (GRID_W * GRID_H);
        if (grid_mines[idx] == 0) {
            grid_mines[idx] = 1;
            mines_placed++;
        }
    }
    
    for (y = 0; y < GRID_H; y++) {
        for (x = 0; x < GRID_W; x++) {
            if (grid_mines[y * GRID_W + x]) continue;
            int count = 0;
            int dx, dy;
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    int nx = x + dx;
                    int ny = y + dy;
                    if (nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H) {
                        if (grid_mines[ny * GRID_W + nx]) count++;
                    }
                }
            }
            grid_adj[y * GRID_W + x] = count;
        }
    }
    
    game_over = 0;
    game_won = 0;
    flag_mode = 0;
}

static void ms_reveal(int x, int y)
{
    int idx, dx, dy;
    if (x < 0 || x >= GRID_W || y < 0 || y >= GRID_H) return;
    
    idx = y * GRID_W + x;
    if (grid_state[idx] != CELL_HIDDEN) return;
    
    grid_state[idx] = CELL_REVEALED;
    
    if (grid_mines[idx]) {
        game_over = 1;
        return;
    }
    
    if (grid_adj[idx] == 0) {
        for (dy = -1; dy <= 1; dy++) {
            for (dx = -1; dx <= 1; dx++) {
                if (dx == 0 && dy == 0) continue;
                ms_reveal(x + dx, y + dy);
            }
        }
    }
}

static void check_win(void)
{
    int i, revealed = 0;
    for (i = 0; i < GRID_W * GRID_H; i++) {
        if (grid_state[i] == CELL_REVEALED) revealed++;
    }
    if (revealed == (GRID_W * GRID_H) - NUM_MINES) {
        game_won = 1;
    }
}

/* ---------- Pixel Art Sprites ---------- */
static void draw_mine(int px, int py) {
    /* Spikes */
    wm_fill_rect(px + 7, py + 2, 2, 12, FB_BLACK);
    wm_fill_rect(px + 2, py + 7, 12, 2, FB_BLACK);
    /* Circle */
    wm_fill_rect(px + 5, py + 4, 6, 1, FB_BLACK);
    wm_fill_rect(px + 4, py + 5, 8, 1, FB_BLACK);
    wm_fill_rect(px + 3, py + 6, 10, 4, FB_BLACK);
    wm_fill_rect(px + 4, py + 10, 8, 1, FB_BLACK);
    wm_fill_rect(px + 5, py + 11, 6, 1, FB_BLACK);
    /* Highlight */
    wm_fill_rect(px + 5, py + 6, 2, 2, FB_WHITE);
}

static void draw_flag(int px, int py) {
    /* Pole */
    wm_fill_rect(px + 6, py + 3, 2, 9, FB_BLACK);
    /* Flag Triangle */
    wm_fill_rect(px + 8, py + 3, 5, 1, FB_RED);
    wm_fill_rect(px + 8, py + 4, 4, 1, FB_RED);
    wm_fill_rect(px + 8, py + 5, 3, 1, FB_RED);
    wm_fill_rect(px + 8, py + 6, 2, 1, FB_RED);
    wm_fill_rect(px + 8, py + 7, 1, 1, FB_RED);
    /* Base */
    wm_fill_rect(px + 4, py + 12, 8, 2, FB_BLACK);
}

static void draw_smiley(int sx, int sy, int state) {
    /* 3D Bevel Out */
    wm_fill_rect(sx, sy, 24, 24, FB_LIGHT_GREY);
    wm_fill_rect(sx, sy, 24, 1, FB_WHITE);
    wm_fill_rect(sx, sy, 1, 24, FB_WHITE);
    wm_fill_rect(sx + 23, sy, 1, 24, FB_DARK_GREY);
    wm_fill_rect(sx, sy + 23, 24, 1, FB_DARK_GREY);
    
    /* Yellow Face */
    wm_fill_rect(sx + 4, sy + 4, 16, 16, FB_YELLOW);
    
    if (state == 1) { /* Dead (X X) */
        fb_put_pixel(sx + 6, sy + 7, FB_BLACK); fb_put_pixel(sx + 7, sy + 8, FB_BLACK); fb_put_pixel(sx + 8, sy + 9, FB_BLACK);
        fb_put_pixel(sx + 8, sy + 7, FB_BLACK); fb_put_pixel(sx + 7, sy + 8, FB_BLACK); fb_put_pixel(sx + 6, sy + 9, FB_BLACK);
        fb_put_pixel(sx + 15, sy + 7, FB_BLACK); fb_put_pixel(sx + 16, sy + 8, FB_BLACK); fb_put_pixel(sx + 17, sy + 9, FB_BLACK);
        fb_put_pixel(sx + 17, sy + 7, FB_BLACK); fb_put_pixel(sx + 16, sy + 8, FB_BLACK); fb_put_pixel(sx + 15, sy + 9, FB_BLACK);
        wm_fill_rect(sx + 7, sy + 14, 10, 2, FB_BLACK);
    } else if (state == 2) { /* Cool (Sunglasses) */
        wm_fill_rect(sx + 5, sy + 7, 4, 3, FB_BLACK);
        wm_fill_rect(sx + 14, sy + 7, 4, 3, FB_BLACK);
        wm_fill_rect(sx + 9, sy + 8, 5, 1, FB_BLACK);
        wm_fill_rect(sx + 7, sy + 14, 10, 1, FB_BLACK);
        wm_fill_rect(sx + 8, sy + 15, 8, 1, FB_BLACK);
    } else { /* Normal Smile */
        wm_fill_rect(sx + 6, sy + 7, 2, 3, FB_BLACK);
        wm_fill_rect(sx + 15, sy + 7, 2, 3, FB_BLACK);
        wm_fill_rect(sx + 7, sy + 13, 2, 1, FB_BLACK);
        wm_fill_rect(sx + 15, sy + 13, 2, 1, FB_BLACK);
        wm_fill_rect(sx + 8, sy + 14, 8, 1, FB_BLACK);
        wm_fill_rect(sx + 9, sy + 15, 6, 1, FB_BLACK);
    }
}

static void draw_led(int lx, int ly, int val) {
    char buf[4];
    if (val < 0) val = 0;
    if (val > 999) val = 999;
    buf[0] = '0' + (val / 100);
    buf[1] = '0' + ((val / 10) % 10);
    buf[2] = '0' + (val % 10);
    buf[3] = 0;
    
    /* 3D Inset Bevel */
    wm_fill_rect(lx, ly, 34, 20, FB_BLACK);
    wm_fill_rect(lx, ly, 34, 1, FB_DARK_GREY);
    wm_fill_rect(lx, ly, 1, 20, FB_DARK_GREY);
    wm_fill_rect(lx + 33, ly, 1, 20, FB_WHITE);
    wm_fill_rect(lx, ly + 19, 34, 1, FB_WHITE);
    
    /* Red Text */
    wm_draw_text(lx + 5, ly + 6, buf, FB_LIGHT_RED);
}

/* ---------- UI Painter ---------- */
static const uint8_t num_colors[9] = {
    FB_BLACK, FB_BLUE, FB_GREEN, FB_RED, FB_DARK_GREY, 
    FB_BROWN, FB_CYAN, FB_BLACK, FB_LIGHT_GREY
};

static void ms_paint(int win, int x, int y, int w, int h)
{
    int cx, cy, px, py, idx;
    char buf[2];
    int flags = 0;
    int smiley_state = 0;
    
    (void)win; (void)w; (void)h;
    
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    for (idx = 0; idx < GRID_W * GRID_H; idx++) {
        if (grid_state[idx] == CELL_FLAGGED) flags++;
    }
    
    if (game_over) smiley_state = 1;
    else if (game_won) smiley_state = 2;
    
    /* Top Bar Inset */
    wm_fill_rect(x + 4, y + 4, w - 8, 26, FB_LIGHT_GREY);
    wm_fill_rect(x + 4, y + 4, w - 8, 1, FB_DARK_GREY);
    wm_fill_rect(x + 4, y + 4, 1, 26, FB_DARK_GREY);
    wm_fill_rect(x + w - 5, y + 4, 1, 26, FB_WHITE);
    wm_fill_rect(x + 4, y + 29, w - 8, 1, FB_WHITE);
    
    draw_led(x + 8, y + 7, NUM_MINES - flags);
    draw_smiley(x + w/2 - 12, y + 5, smiley_state);
    draw_led(x + w - 42, y + 7, flags);
    
    /* Grid Area Inset */
    wm_fill_rect(x + 4, y + 34, w - 8, GRID_H * CELL_SIZE + 8, FB_LIGHT_GREY);
    wm_fill_rect(x + 4, y + 34, w - 8, 1, FB_DARK_GREY);
    wm_fill_rect(x + 4, y + 34, 1, GRID_H * CELL_SIZE + 8, FB_DARK_GREY);
    wm_fill_rect(x + w - 5, y + 34, 1, GRID_H * CELL_SIZE + 8, FB_WHITE);
    wm_fill_rect(x + 4, y + 34 + GRID_H * CELL_SIZE + 7, w - 8, 1, FB_WHITE);

    for (cy = 0; cy < GRID_H; cy++) {
        for (cx = 0; cx < GRID_W; cx++) {
            idx = cy * GRID_W + cx;
            px = x + 8 + cx * CELL_SIZE;
            py = y + 38 + cy * CELL_SIZE;
            
            if (grid_state[idx] == CELL_HIDDEN || grid_state[idx] == CELL_FLAGGED) {
                wm_fill_rect(px, py, CELL_SIZE, CELL_SIZE, FB_LIGHT_GREY);
                wm_fill_rect(px, py, CELL_SIZE, 1, FB_WHITE);
                wm_fill_rect(px, py, 1, CELL_SIZE, FB_WHITE);
                wm_fill_rect(px + CELL_SIZE - 1, py, 1, CELL_SIZE, FB_DARK_GREY);
                wm_fill_rect(px, py + CELL_SIZE - 1, CELL_SIZE, 1, FB_DARK_GREY);
                
                if (grid_state[idx] == CELL_FLAGGED) {
                    draw_flag(px, py);
                }
            } else {
                wm_fill_rect(px, py, CELL_SIZE, CELL_SIZE, FB_LIGHT_GREY);
                wm_fill_rect(px, py, CELL_SIZE, 1, FB_DARK_GREY);
                wm_fill_rect(px, py, 1, CELL_SIZE, FB_DARK_GREY);
                
                if (grid_mines[idx]) {
                    wm_fill_rect(px + 2, py + 2, CELL_SIZE - 4, CELL_SIZE - 4, FB_RED);
                    draw_mine(px, py);
                } else if (grid_adj[idx] > 0) {
                    buf[0] = '0' + grid_adj[idx];
                    buf[1] = 0;
                    wm_draw_text(px + 4, py + 4, buf, num_colors[grid_adj[idx]]);
                }
            }
        }
    }
}

/* ---------- Input Handler ---------- */
static void ms_input(int win, int ev, int mx, int my)
{
    int cx, cy, idx;
    (void)win;
    
    if (ev != WM_EV_DOWN) return;
    
    /* Smiley button click */
    if (mx >= 68 && mx < 92 && my >= 5 && my < 29) {
        ms_init();
        wm_touch(ms_win);
        return;
    }
    
    if (game_over || game_won) return;
    
    if (my < 38) return; 
    
    cx = (mx - 8) / CELL_SIZE;
    cy = (my - 38) / CELL_SIZE;
    
    if (cx < 0 || cx >= GRID_W || cy < 0 || cy >= GRID_H) return;
    
    idx = cy * GRID_W + cx;
    
    if (flag_mode) {
        if (grid_state[idx] == CELL_HIDDEN) grid_state[idx] = CELL_FLAGGED;
        else if (grid_state[idx] == CELL_FLAGGED) grid_state[idx] = CELL_HIDDEN;
    } else {
        if (grid_state[idx] == CELL_HIDDEN) {
            ms_reveal(cx, cy);
            check_win();
        }
    }
    wm_touch(ms_win);
}

void minesweeper_key(char kc)
{
    if (kc == 'r' || kc == 'R') {
        ms_init();
        wm_touch(ms_win);
    } else if (kc == 'f' || kc == 'F') {
        flag_mode = !flag_mode;
        wm_touch(ms_win);
    }
}

int minesweeper_win(void)
{
    return ms_win;
}

void minesweeper_launch(void)
{
    if (wm_window_alive(ms_win)) {
        wm_focus(ms_win);
        return;
    }
    
    ms_init();
    
    ms_win = wm_create_window("MINESWEEPER", 200, 100, 160, 190);
    wm_set_content_handler(ms_win, ms_paint);
    wm_set_input_handler(ms_win, ms_input);
    wm_touch(ms_win);
}