#include "cpl_sounds.h"
#include <drivers/opl3.h>
#include <drivers/opl3_seq.h>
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
    if (id == btn_test_fm) { /* Replace with your actual button ID variable */
    /* 1. Check if the OPL3 chip is present on the ISA/PCI bus */
    if (opl3_detect() == 0) {
        opl3_seq_init();
        
        /* 2. Play a quick C-Major chord (MIDI notes 60, 64, 67) */
        opl3_seq_note_on(60, 127);
        opl3_seq_note_on(64, 127);
        opl3_seq_note_on(67, 127);
        
        /* 3. Simple delay loop to let the chord ring out */
        for (volatile uint32_t i = 0; i < 50000000; i++) {}
        
        /* 4. Release the keys */
        opl3_seq_note_off(60);
        opl3_seq_note_off(64);
        opl3_seq_note_off(67);
        } else {
            /* Fallback dialog if the hypervisor/hardware lacks OPL3 */
            wm_popup_adv("FM Synth", "OPL3 chip not detected.", DLG_ICON_WARN, DLG_BTN_OK, 0);
        }
        return 1; /* CRITICAL: Tell the main.c router we handled it! */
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
    snd_chk_sfx = wm_add_checkbox(snd_win, 10, 50, "Enable System Sounds", WM_ANCHOR_TL, snd_widget_handler);
    wm_widget_set_checked(snd_chk_sfx, settings_get_sfx());
    
    /* Button pushed to the bottom */
    btn_test_fm = wm_add_button(snd_win, 10, 105, 120, 20, "Test FM Synth");
}