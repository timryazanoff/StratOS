#include "volmixer.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <lib/libstrat.h>

extern int g_audio_hw_id;
extern void sb16_set_master_volume(uint8_t percent);
extern void ac97_set_master_volume(uint8_t percent);

static int mixer_win = -1;
static int mixer_drag = 0;
static int mixer_vol = 80; /* Default 80% */

static void mixer_close_cb(void) { mixer_win = -1; }

static void apply_hardware_volume(int percent) {
    if (g_audio_hw_id == 1) sb16_set_master_volume(percent);
    else if (g_audio_hw_id == 2) ac97_set_master_volume(percent);
}

static void mixer_paint(int win, int x, int y, int w, int h) {
    (void)win;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* Manual 3D Bevel */
    wm_fill_rect(x, y, w, 1, FB_WHITE);
    wm_fill_rect(x, y, 1, h, FB_WHITE);
    wm_fill_rect(x, y + h - 1, w, 1, FB_BLACK);
    wm_fill_rect(x + w - 1, y, 1, h, FB_BLACK);

    /* Track */
    int track_x = x + w / 2 - 1;
    int track_y = y + 10;
    int track_h = h - 30;
    wm_fill_rect(track_x, track_y, 2, track_h, FB_DARK_GREY);
    wm_fill_rect(track_x + 1, track_y, 1, track_h, FB_BLACK);

    /* Thumb */
    int thumb_w = 16;
    int thumb_h = 8;
    int thumb_x = x + w / 2 - thumb_w / 2;
    int thumb_y = track_y + track_h - (track_h * mixer_vol / 100) - thumb_h / 2;

    wm_fill_rect(thumb_x, thumb_y, thumb_w, thumb_h, FB_LIGHT_GREY);
    wm_fill_rect(thumb_x, thumb_y, thumb_w, 1, FB_WHITE);
    wm_fill_rect(thumb_x, thumb_y, 1, thumb_h, FB_WHITE);
    wm_fill_rect(thumb_x, thumb_y + thumb_h - 1, thumb_w, 1, FB_BLACK);
    wm_fill_rect(thumb_x + thumb_w - 1, thumb_y, 1, thumb_h, FB_BLACK);

    /* Percentage Text */
    char buf[8];
    int p = 0;
    if (mixer_vol == 100) { buf[p++]='1'; buf[p++]='0'; buf[p++]='0'; }
    else if (mixer_vol >= 10) { buf[p++]='0'+mixer_vol/10; buf[p++]='0'+mixer_vol%10; }
    else { buf[p++]='0'+mixer_vol; }
    buf[p++]='%'; buf[p]=0;
    wm_draw_text(x + w/2 - 10, y + h - 14, buf, FB_BLACK);
}

static void mixer_input(int win, int ev, int mx, int my) {
    (void)win;
    int h = 150; 
    int track_y = 10;
    int track_h = h - 30;

    if (ev == WM_EV_DOWN) {
        mixer_drag = 1;
    } else if (ev == WM_EV_UP) {
        mixer_drag = 0;
    } else if (ev == WM_EV_MOVE && mixer_drag) {
        int rel_y = my - track_y;
        if (rel_y < 0) rel_y = 0;
        if (rel_y > track_h) rel_y = track_h;

        int new_vol = 100 - (rel_y * 100 / track_h);
        if (new_vol != mixer_vol) {
            mixer_vol = new_vol;
            apply_hardware_volume(mixer_vol);
            wm_touch(mixer_win);
        }
    }
}

void vol_mixer_toggle(int anchor_x, int anchor_y) {
    if (wm_window_alive(mixer_win)) {
        wm_close(mixer_win);
        mixer_win = -1;
        return;
    }

    int w = 40, h = 150;
    int wx = anchor_x - w / 2;
    int wy = anchor_y - h - 5; /* Spawn above the taskbar */

    if (wx < 0) wx = 0;
    if (wy < 0) wy = 0;

    mixer_win = wm_create_window("Volume", wx, wy, w, h);
    wm_set_chrome(mixer_win, 0, 0); /* Borderless */
    wm_set_close_handler(mixer_win, mixer_close_cb);
    wm_set_content_handler(mixer_win, mixer_paint);
    wm_set_input_handler(mixer_win, mixer_input);
}