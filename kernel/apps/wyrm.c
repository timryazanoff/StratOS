#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h> /* ADDED: For dynamic string width measurement */
#include <fs/pen.h>

extern volatile uint32_t pit_ticks;

/* ---------- Grid geometry ---------- */
#define GRID_W   26
#define GRID_H   18
#define CELL     15
#define HUD_H    22
#define FOOT_H   16
#define MAX_LEN  (GRID_W * GRID_H)

/* ---------- Game states ---------- */
#define ST_START   0
#define ST_RUNNING 1
#define ST_PAUSED  2
#define ST_OVER    3

/* ---------- Food types ---------- */
#define FOOD_NORMAL 0
#define FOOD_GOLDEN 1
#define FOOD_GHOST  2

/* ---------- Power-up timing (in snake-steps, tick-rate independent) ---------- */
#define SPECIAL_FOOD_LIFE 45   /* steps before a special food expires  */
#define GHOST_DURATION    28   /* steps of invincibility per ghost     */

/* ---------- Walls: activate from min_level onward ---------- */
typedef struct {
    int x1, y1, x2, y2;
    int min_level;
} wall_seg_t;

static const wall_seg_t wall_segs[] = {
    { 5, 5, 10, 5, 2 },
    { GRID_W - 11, GRID_H - 6, GRID_W - 6, GRID_H - 6, 2 },
    { 5, GRID_H - 10, 5, GRID_H - 6, 3 },
    { GRID_W - 6, 5, GRID_W - 6, 9, 3 },
    { 11, 3, 14, 3, 4 },
    { 11, GRID_H - 4, 14, GRID_H - 4, 4 },
};
#define WALL_SEG_COUNT (sizeof(wall_segs) / sizeof(wall_segs[0]))

/* ---------- State ---------- */
static int ww = -1;
static int state = ST_START;
static int score = 0;
static int best = 0;
static int level = 1;
static int just_new_best = 0;
static int16_t body_x[MAX_LEN];
static int16_t body_y[MAX_LEN];
static int body_len = 0;
static int dir_x = 1, dir_y = 0;
static int pend_dir_x = 1, pend_dir_y = 0;
static int food_x = 0, food_y = 0;
static int food_type = FOOD_NORMAL;
static int food_ticks_left = 0;
static int ghost_mode = 0;
static int ghost_steps_left = 0;
static uint32_t last_step = 0;
static uint32_t rng_state = 0x1234567;

/* ---------- Small helpers ---------- */
static uint32_t rng_next(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void itoa_simple(int v, char *buf)
{
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) { buf[0] = '0'; buf[1] = 0; return; }
    if (v < 0) { buf[n++] = '-'; v = -v; }
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static int is_wall(int cx, int cy)
{
    int i;
    for (i = 0; i < (int)WALL_SEG_COUNT; i++) {
        if (wall_segs[i].min_level > level) continue;
        if (cx >= wall_segs[i].x1 && cx <= wall_segs[i].x2 &&
            cy >= wall_segs[i].y1 && cy <= wall_segs[i].y2) {
            return 1;
        }
    }
    return 0;
}

static int on_body(int cx, int cy)
{
    int i;
    for (i = 0; i < body_len; i++) {
        if (body_x[i] == cx && body_y[i] == cy) return 1;
    }
    return 0;
}

/* ---------- Food spawning ---------- */
static void place_food_position(void)
{
    int tries = 0;
    do {
        food_x = (int)(rng_next() % GRID_W);
        food_y = (int)(rng_next() % GRID_H);
        tries++;
    } while ((on_body(food_x, food_y) || is_wall(food_x, food_y)) && tries < 1000);
}

static void respawn_food(void)
{
    uint32_t r;
    place_food_position();
    r = rng_next() % 100;
    if (r < 10) {
        food_type = FOOD_GHOST;
        food_ticks_left = SPECIAL_FOOD_LIFE;
    } else if (r < 28) {
        food_type = FOOD_GOLDEN;
        food_ticks_left = SPECIAL_FOOD_LIFE;
    } else {
        food_type = FOOD_NORMAL;
        food_ticks_left = 0;
    }
}

/* ---------- High score persistence ---------- */
static void load_best(void)
{
    uint8_t buf[4];
    int n = pen_read_file("WYRM.CFG", buf, 4);
    if (n == 4) {
        best = (int)(buf[0] | (buf[1] << 8) | (buf[2] << 16) | ((uint32_t)buf[3] << 24));
    }
}

static void save_best(void)
{
    uint8_t buf[4];
    buf[0] = (uint8_t)(best & 0xFF);
    buf[1] = (uint8_t)((best >> 8) & 0xFF);
    buf[2] = (uint8_t)((best >> 16) & 0xFF);
    buf[3] = (uint8_t)((best >> 24) & 0xFF);
    pen_write_file("WYRM.CFG", buf, 4);
}

/* ---------- Game setup / teardown ---------- */
static void reset_game(void)
{
    body_len = 3;
    body_x[0] = GRID_W / 2;     body_y[0] = GRID_H / 2;
    body_x[1] = GRID_W / 2 - 1; body_y[1] = GRID_H / 2;
    body_x[2] = GRID_W / 2 - 2; body_y[2] = GRID_H / 2;
    dir_x = 1; dir_y = 0;
    pend_dir_x = 1; pend_dir_y = 0;
    score = 0;
    level = 1;
    ghost_mode = 0;
    ghost_steps_left = 0;
    just_new_best = 0;
    rng_state = pit_ticks ? pit_ticks : 0x1234567;
    if (rng_state == 0) rng_state = 0x1234567;

    place_food_position();
    food_type = FOOD_NORMAL;
    food_ticks_left = 0;
    last_step = pit_ticks;
}

static void end_game(void)
{
    state = ST_OVER;
    if (score > best) {
        best = score;
        just_new_best = 1;
        save_best();
    }
    wm_touch(ww);
}

/* ---------- Drawing helpers ---------- */
static void draw_eyes(int hx, int hy)
{
    int e = 2;
    int o1x, o1y, o2x, o2y;
    if (dir_x == 1) {
        o1x = hx + CELL - 4; o1y = hy + 3;
        o2x = hx + CELL - 4; o2y = hy + CELL - 5;
    } else if (dir_x == -1) {
        o1x = hx + 2; o1y = hy + 3;
        o2x = hx + 2; o2y = hy + CELL - 5;
    } else if (dir_y == -1) {
        o1x = hx + 3; o1y = hy + 2;
        o2x = hx + CELL - 5; o2y = hy + 2;
    } else {
        o1x = hx + 3; o1y = hy + CELL - 4;
        o2x = hx + CELL - 5; o2y = hy + CELL - 4;
    }
    wm_fill_rect(o1x, o1y, e, e, FB_BLACK);
    wm_fill_rect(o2x, o2y, e, e, FB_BLACK);
}

static void draw_food(int px, int py)
{
    uint8_t col;
    int inset = 2;

    if (food_ticks_left > 0 && food_ticks_left <= 12) {
        if ((pit_ticks / 8) % 2 == 0) return;
    }

    if (food_type != FOOD_NORMAL && (pit_ticks / 10) % 2 == 0) inset = 1;

    if (food_type == FOOD_GOLDEN) col = FB_YELLOW;
    else if (food_type == FOOD_GHOST) col = FB_LIGHT_CYAN;
    else col = FB_RED;

    wm_fill_rect(px + food_x * CELL + inset, py + food_y * CELL + inset,
                 CELL - 2 * inset, CELL - 2 * inset, col);
}

/* ---------- Paint ---------- */
static void wyrm_paint(int win, int x, int y, int w, int h)
{
    int px, py, fy, i;
    char buf[32];
    int cx;
    uint8_t head_col, body_col;
    (void)win; (void)h;

    wm_fill_rect(x, y, w, h, FB_BLACK);

    px = x + (w - GRID_W * CELL) / 2;
    py = y + HUD_H;
    fy = py + GRID_H * CELL + 4;
    cx = px + (GRID_W * CELL) / 2;

    /* DYNAMIC HUD ALIGNMENT */
    const char *score_lbl = "SCORE";
    itoa_simple(score, buf);
    int score_lbl_w = font_string_width(score_lbl, font_get_default());
    wm_draw_text(x + 8, y + 6, score_lbl, FB_LIGHT_GREY);
    wm_draw_text(x + 8 + score_lbl_w + 4, y + 6, buf, FB_WHITE);

    const char *lvl_lbl = "LVL";
    itoa_simple(level, buf);
    int lvl_lbl_w = font_string_width(lvl_lbl, font_get_default());
    int lvl_val_w = font_string_width(buf, font_get_default());
    int lvl_total_w = lvl_lbl_w + 4 + lvl_val_w;
    wm_draw_text(cx - lvl_total_w / 2, y + 6, lvl_lbl, FB_LIGHT_GREY);
    wm_draw_text(cx - lvl_total_w / 2 + lvl_lbl_w + 4, y + 6, buf, FB_WHITE);

    const char *best_lbl = "BEST";
    itoa_simple(best, buf);
    int best_lbl_w = font_string_width(best_lbl, font_get_default());
    int best_val_w = font_string_width(buf, font_get_default());
    int best_total_w = best_lbl_w + 4 + best_val_w;
    wm_draw_text(x + w - 8 - best_total_w, y + 6, best_lbl, FB_LIGHT_GREY);
    wm_draw_text(x + w - 8 - best_val_w, y + 6, buf, FB_YELLOW);

    /* Playfield border + background */
    wm_fill_rect(px - 2, py - 2, GRID_W * CELL + 4, GRID_H * CELL + 4, FB_DARK_GREY);
    wm_fill_rect(px, py, GRID_W * CELL, GRID_H * CELL, FB_BLACK);

    /* Walls */
    for (i = 0; i < (int)WALL_SEG_COUNT; i++) {
        uint8_t wcol;
        if (wall_segs[i].min_level > level) continue;
        wcol = ghost_mode ? FB_DARK_GREY : FB_LIGHT_GREY;
        wm_fill_rect(px + wall_segs[i].x1 * CELL,
                     py + wall_segs[i].y1 * CELL,
                     (wall_segs[i].x2 - wall_segs[i].x1 + 1) * CELL,
                     (wall_segs[i].y2 - wall_segs[i].y1 + 1) * CELL,
                     wcol);
    }

    draw_food(px, py);

    head_col = ghost_mode ? FB_LIGHT_CYAN : FB_LIGHT_GREEN;
    body_col = ghost_mode ? FB_CYAN : FB_GREEN;
    for (i = body_len - 1; i >= 0; i--) {
        uint8_t col = (i == 0) ? head_col : body_col;
        wm_fill_rect(px + body_x[i] * CELL + 1, py + body_y[i] * CELL + 1,
                     CELL - 2, CELL - 2, col);
    }
    draw_eyes(px + body_x[0] * CELL, py + body_y[0] * CELL);

    /* Status footer */
    if (ghost_mode) {
        const char *g_lbl = "GHOST";
        wm_draw_text(px, fy, g_lbl, FB_LIGHT_CYAN);
        itoa_simple(ghost_steps_left, buf);
        wm_draw_text(px + font_string_width(g_lbl, font_get_default()) + 6, fy, buf, FB_LIGHT_CYAN);
    } else if (food_type == FOOD_GOLDEN) {
        wm_draw_text(px, fy, "GOLDEN APPLE! +5", FB_YELLOW);
    } else if (food_type == FOOD_GHOST) {
        wm_draw_text(px, fy, "GHOST FRUIT! EAT IT!", FB_LIGHT_CYAN);
    }

    /* DYNAMIC OVERLAY ALIGNMENT */
    if (state == ST_START) {
        const char *t1 = "THE STRATOS WYRM";
        const char *t2 = "PRESS SPACE TO START";
        wm_draw_text(cx - font_string_width(t1, font_get_default()) / 2, py + GRID_H * CELL / 2 - 14, t1, FB_YELLOW);
        wm_draw_text(cx - font_string_width(t2, font_get_default()) / 2, py + GRID_H * CELL / 2 + 4, t2, FB_WHITE);
    } else if (state == ST_PAUSED) {
        const char *t1 = "PAUSED";
        wm_draw_text(cx - font_string_width(t1, font_get_default()) / 2, py + GRID_H * CELL / 2, t1, FB_YELLOW);
    } else if (state == ST_OVER) {
        const char *t1 = "GAME OVER";
        wm_draw_text(cx - font_string_width(t1, font_get_default()) / 2, py + GRID_H * CELL / 2 - 24, t1, FB_RED);
        if (just_new_best) {
            const char *t2 = "NEW BEST!";
            wm_draw_text(cx - font_string_width(t2, font_get_default()) / 2, py + GRID_H * CELL / 2 - 8, t2, FB_YELLOW);
        } else {
            itoa_simple(score, buf);
            const char *t2 = "SCORE";
            int s_lbl_w = font_string_width(t2, font_get_default());
            int s_val_w = font_string_width(buf, font_get_default());
            int s_total = s_lbl_w + 6 + s_val_w;
            int s_start = cx - s_total / 2;
            wm_draw_text(s_start, py + GRID_H * CELL / 2 - 8, t2, FB_LIGHT_GREY);
            wm_draw_text(s_start + s_lbl_w + 6, py + GRID_H * CELL / 2 - 8, buf, FB_WHITE);
        }
        const char *t3 = "SPACE TO PLAY AGAIN";
        wm_draw_text(cx - font_string_width(t3, font_get_default()) / 2, py + GRID_H * CELL / 2 + 10, t3, FB_LIGHT_GREY);
    }
}

/* ---------- Input (click = start / restart) ---------- */
static void wyrm_input(int win, int ev, int x, int y)
{
    (void)win; (void)x; (void)y;
    if (ev != WM_EV_DOWN) return;
    if (state == ST_START || state == ST_OVER) {
        reset_game();
        state = ST_RUNNING;
        wm_touch(ww);
    }
}

/* ---------- Public welds ---------- */
void wyrm_launch(void)
{
    if (wm_window_alive(ww)) { wm_focus(ww); return; }
    load_best();
    reset_game();
    state = ST_START;
    ww = wm_create_window("WYRM", 150, 80,
                          GRID_W * CELL + 20,
                          HUD_H + GRID_H * CELL + FOOT_H + 48);
    wm_set_content_handler(ww, wyrm_paint);
    wm_set_input_handler(ww, wyrm_input);
    wm_touch(ww);
}

int wyrm_win(void) { return ww; }

void wyrm_key(char kc)
{
    if (ww < 0 || !wm_window_alive(ww)) return;
    if (kc == ' ') {
        if (state == ST_START || state == ST_OVER) {
            reset_game();
            state = ST_RUNNING;
            wm_touch(ww);
        } else if (state == ST_RUNNING) {
            state = ST_PAUSED;
            wm_touch(ww);
        } else if (state == ST_PAUSED) {
            state = ST_RUNNING;
            last_step = pit_ticks;
            wm_touch(ww);
        }
        return;
    }
    if (state != ST_RUNNING) return;
    if (kc == 0x10)      { pend_dir_x = -1; pend_dir_y = 0; }
    else if (kc == 0x11) { pend_dir_x = 1;  pend_dir_y = 0; }
    else if (kc == 0x12) { pend_dir_x = 0;  pend_dir_y = -1; }
    else if (kc == 0x13) { pend_dir_x = 0;  pend_dir_y = 1; }
}

void wyrm_tick(void)
{
    int nx, ny, i, eating, check_len, step;
    if (ww < 0 || !wm_window_alive(ww)) return;
    if (state != ST_RUNNING) return;

    step = 13 - level;
    if (step < 5) step = 5;
    if ((uint32_t)(pit_ticks - last_step) < (uint32_t)step) return;
    last_step = pit_ticks;

    if (food_ticks_left > 0) {
        food_ticks_left--;
        if (food_ticks_left == 0) respawn_food();
    }
    if (ghost_steps_left > 0) {
        ghost_steps_left--;
        if (ghost_steps_left == 0) ghost_mode = 0;
    }

    if (!(pend_dir_x == -dir_x && pend_dir_y == -dir_y)) {
        dir_x = pend_dir_x;
        dir_y = pend_dir_y;
    }

    nx = body_x[0] + dir_x;
    ny = body_y[0] + dir_y;

    if (ghost_mode) {
        if (nx < 0) nx = GRID_W - 1;
        if (nx >= GRID_W) nx = 0;
        if (ny < 0) ny = GRID_H - 1;
        if (ny >= GRID_H) ny = 0;
    } else {
        if (nx < 0 || nx >= GRID_W || ny < 0 || ny >= GRID_H) { end_game(); return; }
        if (is_wall(nx, ny)) { end_game(); return; }
    }

    eating = (nx == food_x && ny == food_y);

    if (!ghost_mode) {
        check_len = eating ? body_len : body_len - 1;
        for (i = 0; i < check_len; i++) {
            if (body_x[i] == nx && body_y[i] == ny) { end_game(); return; }
        }
    }

    if (eating) {
        if (food_type == FOOD_GOLDEN) {
            score += 5;
        } else if (food_type == FOOD_GHOST) {
            score += 2;
            ghost_mode = 1;
            ghost_steps_left = GHOST_DURATION;
        } else {
            score += 1;
        }
        if (body_len < MAX_LEN) {
            for (i = body_len; i > 0; i--) { body_x[i] = body_x[i-1]; body_y[i] = body_y[i-1]; }
            body_len++;
        } else {
            for (i = body_len - 1; i > 0; i--) { body_x[i] = body_x[i-1]; body_y[i] = body_y[i-1]; }
        }
        level = score / 5 + 1;
        respawn_food();
    } else {
        for (i = body_len - 1; i > 0; i--) { body_x[i] = body_x[i-1]; body_y[i] = body_y[i-1]; }
    }

    body_x[0] = nx;
    body_y[0] = ny;
    wm_touch(ww);
}