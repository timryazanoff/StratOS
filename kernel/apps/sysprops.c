#include <graphics/wm.h>
#include <graphics/font.h>
#include <graphics/framebuffer.h>
#include <hal/audio.h>
#include <hal/storage.h>
#include <lib/libstrat.h>

static int sysprops_win = -1;

static void sysprops_close_cb(void) {
    sysprops_win = -1;
}

/* ==========================================
 * HELPER: Draw a labeled property with a fixed tab stop
 * ========================================== */
static void draw_prop(int x, int y, const char *label, const char *value, uint8_t label_col, uint8_t val_col) {
    wm_draw_text(x, y, label, label_col);
    /* Fixed 110px tab stop for perfect Win9x-style alignment */
    wm_draw_text(x + 110, y, value, val_col); 
}

/* ==========================================
 * THE TELEMETRY DASHBOARD PAINT ROUTINE
 * ========================================== */
static void sysprops_paint(int win, int x, int y, int w, int h) {
    (void)win;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    int cy = y + 12;
    int cx = x + 16;
    int line_h = 16;

    /* --- OS Identity --- */
    wm_draw_text(cx, cy, "System Identity", FB_BLUE);
    cy += line_h + 2;
    wm_fill_rect(x + 10, cy, w - 20, 1, FB_DARK_GREY);
    wm_fill_rect(x + 10, cy + 1, w - 20, 1, FB_WHITE);
    cy += 8;

    draw_prop(cx, cy, "Operating System:", "StratOS v0.1 (Golden Master)", FB_BLACK, FB_BLACK);
    cy += line_h;
    draw_prop(cx, cy, "Vendor:", "Neosoft Inc.", FB_BLACK, FB_BLACK);
    cy += line_h;
    draw_prop(cx, cy, "Architecture:", "x86 (32-bit Protected Mode)", FB_BLACK, FB_BLACK);
    cy += line_h + 8;

    /* --- HAL Telemetry (The Magic) --- */
    wm_draw_text(cx, cy, "Hardware Abstraction Layer (HAL)", FB_BLUE);
    cy += line_h + 2;
    wm_fill_rect(x + 10, cy, w - 20, 1, FB_DARK_GREY);
    wm_fill_rect(x + 10, cy + 1, w - 20, 1, FB_WHITE);
    cy += 8;

    /* Audio Backend */
    const char *audio_name = hal_audio_get_name();
    if (!audio_name) audio_name = "Unknown";
    draw_prop(cx, cy, "Audio Backend:", audio_name, FB_BLACK, FB_BLUE);
    cy += line_h;

    /* Primary Storage (HDD) */
    const char *hdd_name = hal_storage_get_name(HAL_DEV_HDD);
    if (!hdd_name || !hal_storage_is_active(HAL_DEV_HDD)) {
        hdd_name = "No HDD Detected";
    }
    draw_prop(cx, cy, "Primary Storage:", hdd_name, FB_BLACK, FB_BLUE);
    cy += line_h;

    /* Sector Size Math */
    char sec_buf[32];
    uint32_t sec_size = hal_storage_get_sector_size(HAL_DEV_HDD);
    if (sec_size > 0) {
        int i = 0;
        uint32_t v = sec_size;
        char tmp[12];
        int t = 0;
        while(v > 0) { tmp[t++] = '0' + (v % 10); v /= 10; }
        while(t > 0) sec_buf[i++] = tmp[--t];
        sec_buf[i++] = ' '; sec_buf[i++] = 'b'; sec_buf[i++] = 'y'; 
        sec_buf[i++] = 't'; sec_buf[i++] = 'e'; sec_buf[i++] = 's';
        sec_buf[i] = 0;
        draw_prop(cx, cy, "Sector Size:", sec_buf, FB_BLACK, FB_BLUE);
    } else {
        draw_prop(cx, cy, "Sector Size:", "N/A", FB_BLACK, FB_DARK_GREY);
    }
    cy += line_h;

    /* Optical Drive (CD-ROM) */
    const char *cd_name = hal_storage_get_name(HAL_DEV_CDROM);
    if (cd_name && hal_storage_is_active(HAL_DEV_CDROM)) {
        draw_prop(cx, cy, "Optical Drive:", cd_name, FB_BLACK, FB_BLUE);
    } else {
        draw_prop(cx, cy, "Optical Drive:", "Not Present", FB_BLACK, FB_DARK_GREY);
    }
    cy += line_h + 8;

    /* --- Display Subsystem --- */
    wm_draw_text(cx, cy, "Display Subsystem", FB_BLUE);
    cy += line_h + 2;
    wm_fill_rect(x + 10, cy, w - 20, 1, FB_DARK_GREY);
    wm_fill_rect(x + 10, cy + 1, w - 20, 1, FB_WHITE);
    cy += 8;

    draw_prop(cx, cy, "Resolution:", "640 x 480 (VESA VBE 2.0)", FB_BLACK, FB_BLACK);
    cy += line_h;
    draw_prop(cx, cy, "Color Depth:", "8-bit (216 Web-Safe Palette)", FB_BLACK, FB_BLACK);
    cy += line_h;
    draw_prop(cx, cy, "Compositor:", "Damage-Tracked Glass Engine", FB_BLACK, FB_BLACK);
}

/* ==========================================
 * LAUNCHER & ROUTER
 * ========================================== */
void sysprops_launch(void) {
    if (wm_window_alive(sysprops_win)) {
        wm_focus(sysprops_win);
        return;
    }
    sysprops_win = wm_create_window("System Properties", 140, 60, 340, 320);
    wm_set_close_handler(sysprops_win, sysprops_close_cb);
    wm_set_content_handler(sysprops_win, sysprops_paint);
}

int sysprops_handle_button(int id) {
    (void)id;
    return 0;
}