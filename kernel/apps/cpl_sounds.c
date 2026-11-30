#include "cpl_sounds.h"
#include <drivers/opl3.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

static int snd_win = -1;
static void snd_close_cb(void) { snd_win = -1; }

extern void settings_update_sfx(int on);
extern int settings_get_sfx(void);
extern const char* audio_get_hw_name();

static int snd_chk_sfx = -1;
static int btn_test_fm = -1;

static void snd_widget_handler(int wid, int value) {
    if (wid == snd_chk_sfx) {
        settings_update_sfx(value);
    }
}

static void snd_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* Title & Separator */
    wm_draw_text(x + 8, y + 8, "System Audio Configuration", FB_BLACK);
    wm_fill_rect(x + 8, y + 20, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, y + 21, w - 16, 1, FB_WHITE);
    
    /* Hardware Telemetry (Pushed down to avoid checkbox overlap) */
    wm_draw_text(x + 10, y + 60, "Detected Audio Hardware:", FB_BLACK);
    wm_draw_text(x + 10, y + 74, audio_get_hw_name(), FB_BLUE);
}

/* ==========================================
 * The Button Handler (Called by main.c)
 * Probes the silicon and reports Pass/Fail
 * ========================================== */
int cpl_sounds_handle_button(int id) {
    if (id == btn_test_fm) {
        /* Ping the OPL3 Timer 1 trick to see if the chip is actually there */
        if (opl3_detect() == 0) {
            opl3_init();
            opl3_test_chime();
            wm_popup_adv("FM Synthesizer", "OPL3 chip detected! Test chime played successfully.", DLG_ICON_INFO, DLG_BTN_OK, 0);
        } else {
            wm_popup_adv("FM Synthesizer", "OPL3 chip not found. FM synthesis is unavailable.", DLG_ICON_ERR, DLG_BTN_OK, 0);
        }
        return 1; /* Handled */
    }
    return 0; /* Not our button */
}

void cpl_sounds_launch(void) {
    if (wm_window_alive(snd_win)) { wm_focus(snd_win); return; }
    
    /* Increased height to 150 for proper breathing room */
    snd_win = wm_create_window("Sounds", 160, 90, 220, 150);
    wm_set_close_handler(snd_win, snd_close_cb);
    wm_set_content_handler(snd_win, snd_paint);
    
    /* Checkbox moved up slightly to sit right under the separator */
    snd_chk_sfx = wm_add_checkbox(snd_win, 10, 30, "Enable System Sounds", WM_ANCHOR_TL, snd_widget_handler);
    wm_widget_set_checked(snd_chk_sfx, settings_get_sfx());
    
    /* Button pushed to the bottom */
    btn_test_fm = wm_add_button(snd_win, 10, 105, 120, 20, "Test FM Synth");
}