#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include "../apps/piano.h"

static const uint16_t pfreq[61] = {
     65,  69,  73,  78,  82,  87,  92,  98, 104, 110, 117, 123,
    131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247,
    262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
    523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988,
   1047,1109,1175,1245,1319,1397,1480,1568,1661,1760,1865,1976,
   2093
};

static const char *note_nm[12] = {
    "C", "C#", "D", "D#", "E", "F",
    "F#", "G", "G#", "A", "A#", "B"
};

static int pm_win = -1;
static int pm_note = -1;
static int pm_src = 0;
static int pm_mouse_down = 0;
static int white_note[36];

static piano_on_fn  spk_on = 0;
static piano_off_fn spk_off = 0;

void piano_init(piano_on_fn on, piano_off_fn off)
{
    spk_on = on;
    spk_off = off;
}

int piano_win(void)
{
    return pm_win;
}

static int is_black(int n)
{
    int m = n % 12;
    return (m == 1 || m == 3 || m == 6 || m == 8 || m == 10);
}

static void note_name(int n, char *buf)
{
    const char *s = note_nm[n % 12];
    int i = 0;
    while (s[i]) { buf[i] = s[i]; i++; }
    buf[i++] = (char)('2' + n / 12);
    buf[i] = 0;
}

static void piano_on(int n, int src)
{
    if (n < 0 || n > 60) return;
    if (pm_note == n && pm_src == src) return;
    pm_note = n;
    pm_src = src;
    if (spk_on) spk_on(pfreq[n]);
    wm_touch(pm_win);
}

static void piano_off_src(int src)
{
    if (pm_src != src) return;
    if (spk_off) spk_off();
    pm_note = -1;
    pm_src = 0;
    wm_touch(pm_win);
}

void piano_kb_on(int note)
{
    piano_on(note, 2);
}

void piano_kb_off(void)
{
    piano_off_src(2);
}

void piano_mute(void)
{
    if (pm_note >= 0) {
        if (spk_off) spk_off();
        pm_note = -1;
        pm_src = 0;
    }
}

void piano_safety(void)
{
    if (pm_note >= 0 && !wm_window_alive(pm_win)) {
        piano_mute();
    }
}

static int piano_key_at(int x, int y)
{
    int n, widx = 0, bx;

    if (y >= 20 && y < 74) {
        for (n = 0; n < 61; n++) {
            if (!is_black(n)) { widx++; continue; }
            bx = 8 + widx * 10 - 3;
            if (x >= bx && x < bx + 6) return n;
        }
    }
    if (y >= 20 && y < 110) {
        int w = (x - 8) / 10;
        if (w < 0) w = 0;
        if (w > 35) w = 35;
        return white_note[w];
    }
    return -1;
}

static void piano_paint(int win, int x, int y, int w, int h)
{
    int n, widx = 0, bx;
    char buf[8];

    (void)win;
    (void)h;

    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_draw_text(x + 6, y + 4, "SPEAKER PIANO", FB_BLACK);
    if (pm_note >= 0) {
        note_name(pm_note, buf);
        wm_draw_text(x + w - 40, y + 4, buf, FB_BLUE);
    } else {
        wm_draw_text(x + w - 40, y + 4, "---", FB_DARK_GREY);
    }

    for (n = 0; n < 61; n++) {
        int kx;
        int pressed;
        if (is_black(n)) continue;
        white_note[widx] = n;
        kx = x + 8 + widx * 10;
        pressed = (pm_note == n);
        wm_fill_rect(kx, y + 20, 10, 90, pressed ? FB_LIGHT_GREY : FB_WHITE);
        wm_fill_rect(kx, y + 20, 1, 90, FB_DARK_GREY);
        wm_fill_rect(kx + 9, y + 20, 1, 90, FB_BLACK);
        wm_fill_rect(kx, y + 109, 10, 1, FB_BLACK);
        if (pressed) wm_fill_rect(kx + 1, y + 20, 8, 3, FB_DARK_GREY);
        widx++;
    }

    widx = 0;
    for (n = 0; n < 61; n++) {
        int pressed;
        if (!is_black(n)) { widx++; continue; }
        bx = x + 8 + widx * 10 - 3;
        pressed = (pm_note == n);
        wm_fill_rect(bx, y + 20, 6, 54, pressed ? FB_DARK_GREY : FB_BLACK);
        if (!pressed) wm_fill_rect(bx, y + 20, 1, 54, FB_DARK_GREY);
        wm_fill_rect(bx, y + 73, 6, 1, FB_BLACK);
    }

    wm_draw_text(x + 8, y + 116, "Mouse holds keys; z-row C3, q-row C4; F2 hides", FB_DARK_GREY);
}

static void piano_input(int win, int ev, int x, int y)
{
    int n;

    (void)win;

    if (ev == WM_EV_DOWN) {
        pm_mouse_down = 1;
        n = piano_key_at(x, y);
        if (n >= 0) piano_on(n, 1);
    } else if (ev == WM_EV_MOVE) {
        if (!pm_mouse_down) return;
        n = piano_key_at(x, y);
        if (n >= 0) piano_on(n, 1);
        else piano_off_src(1);
    } else if (ev == WM_EV_UP) {
        pm_mouse_down = 0;
        piano_off_src(1);
    }
}

void piano_launch(void)
{
    int n, widx = 0;

    if (wm_window_alive(pm_win)) {
        wm_focus(pm_win);
        return;
    }
    for (n = 0; n < 61; n++) {
        if (!is_black(n)) { white_note[widx++] = n; }
    }
    pm_win = wm_create_window("PIANO", 120, 300, 380, 150);
    wm_set_content_handler(pm_win, piano_paint);
    wm_set_input_handler(pm_win, piano_input);
}