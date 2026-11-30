#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include "control.h"

/* ========== Persistent desktop settings ========== */
static uint8_t desk_col = 3;
static int watermark_on = 1;
static int saver_on = 1;
static int saver_timeout = 60;
static int sfx_on = 1;

static void (*idle_reset_fn)(void) = 0;

/* ========== Control Panel window ========== */
static int cp_win = -1;
static int cpbtn_tile = -1, cpbtn_casc = -1;
static int cp_wm_chk = -1, cp_sv_chk = -1, cp_snd_chk = -1, cp_sv_slider = -1;

/* ---------- Accessors ---------- */
uint8_t ctl_desk_col(void)     { return desk_col; }
int     ctl_watermark(void)    { return watermark_on; }
int     ctl_saver_on(void)     { return saver_on; }
int     ctl_saver_timeout(void){ return saver_timeout; }
int     ctl_sfx_on(void)       { return sfx_on; }

/* ---------- Persistence ---------- */
static void persist_settings(void)
{
    uint8_t cfg[5];
    cfg[0] = desk_col;
    cfg[1] = (uint8_t)watermark_on;
    cfg[2] = (uint8_t)saver_on;
    cfg[3] = (uint8_t)saver_timeout;
    cfg[4] = (uint8_t)sfx_on;
    pen_write_file("DESKTOP.CFG", cfg, 5);
}

void ctl_settings_load(void)
{
    uint8_t cfg[8];
    int n = pen_read_file("DESKTOP.CFG", cfg, sizeof(cfg));

    if (n >= 4) {
        desk_col = cfg[0];
        watermark_on = cfg[1] ? 1 : 0;
        saver_on = cfg[2] ? 1 : 0;
        saver_timeout = cfg[3];
        if (n >= 5) sfx_on = cfg[4] ? 1 : 0;
        if (desk_col > 15) desk_col = 3;
        if (saver_timeout < 10 || saver_timeout > 120) saver_timeout = 60;
        wm_set_desktop_color(desk_col);
        wm_set_watermark(watermark_on);
    }
}

/* ---------- Painting ---------- */
static void ctl_num(uint32_t v, char *buf)
{
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static void cp_paint(int win, int x, int y, int w, int h)
{
    int i;
    char buf[8];

    (void)win;
    (void)w;
    (void)h;

    wm_draw_text(x + 8, y + 6, "DESKTOP:", FB_BLACK);
    for (i = 0; i < 16; i++) {
        int sx = x + 8 + (i % 8) * 16;
        int sy = y + 18 + (i / 8) * 16;
        wm_fill_rect(sx, sy, 12, 12, (uint8_t)i);
        wm_fill_rect(sx, sy, 12, 1, FB_BLACK);
        wm_fill_rect(sx, sy + 11, 12, 1, FB_BLACK);
        wm_fill_rect(sx, sy, 1, 12, FB_BLACK);
        wm_fill_rect(sx + 11, sy, 1, 12, FB_BLACK);
    }
    ctl_num((uint32_t)saver_timeout, buf);
    wm_draw_text(x + 116, y + 96, buf, FB_BLACK);
    wm_draw_text(x + 8, y + 112, "SAVER TIMEOUT SECONDS", FB_DARK_GREY);
}

static void cp_input(int win, int ev, int x, int y)
{
    (void)win;
    if (ev != WM_EV_DOWN) return;
    if (y >= 18 && y < 50) {
        int row = (y - 18) / 16;
        int col = (x - 8) / 16;
        if (col >= 0 && col < 8 && (x - 8) % 16 < 12) {
            desk_col = (uint8_t)(row * 8 + col);
            wm_set_desktop_color(desk_col);
            persist_settings();
        }
    }
}

static void cp_widget_handler(int wid, int value)
{
    if (wid == cp_wm_chk) {
        watermark_on = value;
        wm_set_watermark(value);
        persist_settings();
    } else if (wid == cp_sv_chk) {
        saver_on = value;
        if (!value && idle_reset_fn) idle_reset_fn();
        persist_settings();
    } else if (wid == cp_snd_chk) {
        sfx_on = value;
        persist_settings();
    } else if (wid == cp_sv_slider) {
        saver_timeout = value + 10;
        wm_touch(cp_win);
        persist_settings();
    }
}

/* ---------- Public welds ---------- */
void control_init(void (*idle_reset)(void))
{
    idle_reset_fn = idle_reset;
}

void control_launch(void)
{
    if (wm_window_alive(cp_win)) { wm_focus(cp_win); return; }
    cp_win = wm_create_window("CONTROL", 90, 120, 220, 200);
    wm_set_content_handler(cp_win, cp_paint);
    wm_set_input_handler(cp_win, cp_input);
    cp_wm_chk = wm_add_checkbox(cp_win, 8, 56, "WATERMARK", WM_ANCHOR_TL, cp_widget_handler);
    cp_sv_chk = wm_add_checkbox(cp_win, 8, 74, "SAVER", WM_ANCHOR_TL, cp_widget_handler);
    cp_snd_chk = wm_add_checkbox(cp_win, 8, 92, "SOUNDS", WM_ANCHOR_TL, cp_widget_handler);
    cp_sv_slider = wm_add_slider(cp_win, 8, 110, 100, 110, WM_ANCHOR_TL, cp_widget_handler);
    cpbtn_tile = wm_add_button(cp_win, 8, 138, 50, 20, "TILE");
    cpbtn_casc = wm_add_button(cp_win, 66, 138, 50, 20, "CASC");
    wm_widget_set_checked(cp_wm_chk, watermark_on);
    wm_widget_set_checked(cp_sv_chk, saver_on);
    wm_widget_set_checked(cp_snd_chk, sfx_on);
    wm_widget_set_value(cp_sv_slider, saver_timeout - 10);
}

int control_button_hit(int id)
{
    if (id == cpbtn_tile) { wm_tile(); return 1; }
    if (id == cpbtn_casc) { wm_cascade(); return 1; }
    return 0;
}