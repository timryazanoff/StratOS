#include "mediaplayer.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <fs/pen.h>
#include <fs/vfs.h>
#include <lib/libstrat.h>

/* Fallback declarations in case sb16.h hasn't been updated yet */
extern uint8_t sb16_get_amplitude(void);
extern void sb16_play_wav(const char* filename);
extern void sb16_stop(void);

#define MP_MAX_TRACKS 32
#define EQ_BARS 12
#define BAR_WIDTH 8
#define BAR_GAP 4

static int mp_win = -1;
static void mp_close_cb(void) { mp_win = -1; }

static char mp_tracks[MP_MAX_TRACKS][13];
static int mp_track_count = 0;
static int mp_current_track = -1;
static int mp_playing = 0; 

static char mp_display_text[64];
static int mp_marquee_x = 150;

static uint8_t eq_current[EQ_BARS];
static uint32_t vis_seed = 0xDEADBEEF;

static int mp_btn_play = -1;
static int mp_btn_stop = -1;
static int mp_btn_prev = -1;
static int mp_btn_next = -1;
static int mp_list = -1;

static void mp_update_display(const char* status) {
    if (mp_current_track >= 0 && mp_current_track < mp_track_count) {
        strat_strncpy(mp_display_text, mp_tracks[mp_current_track], 64);
        int len = strat_strlen(mp_display_text);
        strat_strncpy(mp_display_text + len, " - ", 64 - len);
        len = strat_strlen(mp_display_text);
        strat_strncpy(mp_display_text + len, status, 64 - len);
    } else {
        strat_strncpy(mp_display_text, status, 64);
    }
    mp_marquee_x = 150; 
}

static void mp_widget_handler(int wid, int value) {
    if (wid == mp_list) {
        mp_current_track = value;
        mp_update_display("Ready");
    }
}

static void mp_paint(int win, int x, int y, int w, int h) {
    (void)win;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* Marquee Display Area */
    wm_fill_rect(x + 4, y + 4, w - 8, 16, FB_BLACK);
    int text_w = strat_strlen(mp_display_text) * 6;
    int draw_x = x + 4 + mp_marquee_x;
    
    if (draw_x < x + 4 - text_w) {
        mp_marquee_x = w - 8; 
        draw_x = x + 4 + mp_marquee_x;
    }
    wm_draw_text(draw_x, y + 8, mp_display_text, FB_LIGHT_GREEN);
    mp_marquee_x -= 2; 
    
    /* Equalizer Area */
    int eq_start_x = x + 10;
    int eq_bottom_y = y + 60;
    int max_h = 20;
    
    wm_fill_rect(x + 4, y + 24, w - 8, 24, FB_BLACK);
    
    for (int i = 0; i < EQ_BARS; i++) {
        int bar_h = (eq_current[i] * max_h) / 255;
        int bar_x = eq_start_x + i * (BAR_WIDTH + BAR_GAP);
        int bar_y = eq_bottom_y - bar_h;
        
        int curr_h = bar_h;
        int curr_y = bar_y;
        while (curr_h > 0) {
            uint8_t color = FB_LIGHT_GREEN;
            if (curr_y < eq_bottom_y - (max_h * 2 / 3)) color = FB_RED;
            else if (curr_y < eq_bottom_y - (max_h * 1 / 3)) color = FB_YELLOW;
            
            wm_fill_rect(bar_x, curr_y, BAR_WIDTH, 1, color);
            curr_y++; curr_h--;
        }
    }
}

void mediaplayer_tick(void) {
    if (!wm_window_alive(mp_win)) return;
    
    /* REAL-TIME AUDIO VISUALIZER ENGINE */
    if (mp_playing) {
        uint8_t amp = sb16_get_amplitude();
        for (int i = 0; i < EQ_BARS; i++) {
            int weight = 255 - (i * 15);
            if (weight < 40) weight = 40;
            int target = (amp * weight) / 255;
            
            vis_seed = vis_seed * 1103515245 + 12345;
            int variance = ((vis_seed >> 16) % 30) - 15;
            target += variance;
            
            if (target < 0) target = 0;
            if (target > 255) target = 255;
            
            if (target > eq_current[i]) {
                eq_current[i] = target;
            } else {
                if (eq_current[i] > 8) eq_current[i] -= 8;
                else eq_current[i] = 0;
            }
        }
    } else {
        for (int i = 0; i < EQ_BARS; i++) {
            if (eq_current[i] > 8) eq_current[i] -= 8;
            else eq_current[i] = 0;
        }
    }
    
    wm_touch(mp_win);
}

void mediaplayer_launch(const char *filename) {
    if (mp_track_count == 0) {
        char all_names[32][13]; 
        uint8_t attrs[32];
        char dummy_lfn[32][64];
        int total = pen_dir(all_names, dummy_lfn, attrs, 32);
        for (int i = 0; i < total && mp_track_count < MP_MAX_TRACKS; i++) {
            int l = 0; while (all_names[i][l]) l++;
            if (l > 4 && all_names[i][l-4]=='.' && 
                (all_names[i][l-3]=='W'||all_names[i][l-3]=='w') &&
                (all_names[i][l-2]=='A'||all_names[i][l-2]=='a') &&
                (all_names[i][l-1]=='V'||all_names[i][l-1]=='v')) {
                strat_strncpy(mp_tracks[mp_track_count], all_names[i], 13);
                mp_track_count++;
            }
        }
    }

    if (wm_window_alive(mp_win)) { 
        wm_focus(mp_win); 
        if (filename && filename[0]) {
            for (int i = 0; i < mp_track_count; i++) {
                if (strat_strcmp(mp_tracks[i], filename) == 0) {
                    mp_current_track = i;
                    mp_playing = 1;
                    sb16_play_wav(filename);
                    mp_update_display("Playing");
                    break;
                }
            }
        }
        return; 
    }
    
    mp_win = wm_create_window("StratOS Amp", 150, 100, 240, 220);
    wm_set_close_handler(mp_win, mp_close_cb);
    wm_set_content_handler(mp_win, mp_paint);
    
    mp_btn_prev = wm_add_button(mp_win, 10, 70, 40, 20, "|<<");
    mp_btn_play = wm_add_button(mp_win, 55, 70, 40, 20, "Play");
    mp_btn_stop = wm_add_button(mp_win, 100, 70, 40, 20, "Stop");
    mp_btn_next = wm_add_button(mp_win, 145, 70, 40, 20, ">>|");
    
    mp_list = wm_add_listbox(mp_win, 10, 95, 220, 115, WM_ANCHOR_TL, mp_widget_handler);
    for (int i = 0; i < mp_track_count; i++) {
        wm_listbox_set(mp_list, i, mp_tracks[i]);
    }
    wm_listbox_set_count(mp_list, mp_track_count);
    
    if (filename && filename[0]) {
        for (int i = 0; i < mp_track_count; i++) {
            if (strat_strcmp(mp_tracks[i], filename) == 0) {
                mp_current_track = i;
                mp_playing = 1;
                sb16_play_wav(filename);
                mp_update_display("Playing");
                break;
            }
        }
    } else {
        mp_update_display("Stopped");
    }
}

int mediaplayer_handle_button(int id) {
    if (!wm_window_alive(mp_win)) return 0;
    
    if (id == mp_btn_play) {
        if (mp_current_track >= 0 && mp_current_track < mp_track_count) {
            mp_playing = 1;
            sb16_play_wav(mp_tracks[mp_current_track]);
            mp_update_display("Playing");
        }
        return 1;
    }
    if (id == mp_btn_stop) {
        mp_playing = 0;
        sb16_stop();
        mp_update_display("Stopped");
        return 1;
    }
    if (id == mp_btn_prev) {
        if (mp_current_track > 0) {
            mp_current_track--;
            if (mp_playing) {
                sb16_play_wav(mp_tracks[mp_current_track]);
                mp_update_display("Playing");
            } else {
                mp_update_display("Ready");
            }
        }
        return 1;
    }
    if (id == mp_btn_next) {
        if (mp_current_track < mp_track_count - 1) {
            mp_current_track++;
            if (mp_playing) {
                sb16_play_wav(mp_tracks[mp_current_track]);
                mp_update_display("Playing");
            } else {
                mp_update_display("Ready");
            }
        }
        return 1;
    }
    return 0;
}