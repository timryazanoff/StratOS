#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

extern volatile uint32_t pit_ticks;

static int ts_win = -1;
static int ts_mx = 0;
static int ts_my = 0;

static int ts_strlen(const char *s)
{
    int n = 0;
    while (s && s[n]) n++;
    return n;
}

static void ts_num(uint32_t v, char *buf)
{
    char tmp[12];
    int i = 0, n = 0;

    if (v == 0) {
        buf[n++] = '0';
    }
    while (v) {
        tmp[i++] = (char)('0' + v % 10);
        v /= 10;
    }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static void ts_paint(int win, int x, int y, int w, int h)
{
    char buf[24];
    uint32_t secs = pit_ticks / 100;
    int beat = (int)((pit_ticks / 10) % 10);

    (void)win;
    (void)w;
    (void)h;

    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    wm_draw_text(x + 8, y + 6, "UPTIME:", FB_BLACK);
    ts_num(secs / 60, buf);
    wm_draw_text(x + 60, y + 6, buf, FB_BLACK);
    wm_draw_text(x + 84, y + 6, "m", FB_BLACK);
    ts_num(secs % 60, buf);
    wm_draw_text(x + 96, y + 6, buf, FB_BLACK);
    wm_draw_text(x + 120, y + 6, "s", FB_BLACK);

    wm_draw_text(x + 8, y + 20, "MOUSE:", FB_BLACK);
    ts_num((uint32_t)ts_mx, buf);
    wm_draw_text(x + 60, y + 20, buf, FB_BLACK);
    ts_num((uint32_t)ts_my, buf);
    wm_draw_text(x + 96, y + 20, buf, FB_BLACK);

    wm_draw_text(x + 8, y + 40, "HEARTBEAT:", FB_BLACK);
    wm_fill_rect(x + 80, y + 40, 100, 10, FB_WHITE);
    wm_fill_rect(x + 80, y + 40, beat * 10 + 10, 10, FB_RED);

    wm_draw_text(x + 8, y + 64, "StratOS vitals.", FB_DARK_GREY);
    wm_draw_text(x + 8, y + 74, "F4 or click: refresh.", FB_DARK_GREY);
}

static void ts_input(int win, int ev, int x, int y)
{
    (void)win;
    (void)x;
    (void)y;
    if (ev == WM_EV_DOWN) {
        wm_touch(ts_win);
    }
}

/* ---------- Public welds ---------- */
void tasks_mouse(int x, int y)
{
    ts_mx = x;
    ts_my = y;
}

void tasks_tick(void)
{
    /* TROUBLESHOOT SWITCH: the per-second auto-refresh is the one
     * behavior every faulting build shared.  It stays commented
     * until this build proves clean for a full session; then remove
     * the two comment lines and nothing else.
     *
     * if (ts_win >= 0 && wm_window_alive(ts_win)) {
     *     wm_touch(ts_win);
     * }
     */
}

void tasks_key(void)
{
    if (ts_win >= 0 && wm_window_alive(ts_win)) {
        wm_touch(ts_win);
        wm_focus(ts_win);
        return;
    }
    ts_win = wm_create_window("TASKS", 50, 50, 220, 120);
    if (ts_win >= 0) {
        wm_set_content_handler(ts_win, ts_paint);
        wm_set_input_handler(ts_win, ts_input);
    }
}