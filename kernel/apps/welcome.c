#include "welcome.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <fs/vfs.h>
#include <lib/libstrat.h>

extern void writepad_launch(void);
extern void taskmanager_launch(void);
extern void encyclopedia_launch(void);

static int welcome_win = -1;
static void welcome_close_cb(void) { welcome_win = -1; }

static int btn_files = -1;
static int btn_write = -1;
static int btn_ency = -1;
static int btn_task = -1;
static int btn_close = -1;
static int chk_show = -1;

static int dont_show = 0;

static void load_welcome_pref(void) {
    uint8_t buf[1];
    if (vfs_read_file("SYSTEM/WELCOME.CFG", buf, 1) == 1) {
        dont_show = buf[0];
    }
}

static void save_welcome_pref(void) {
    uint8_t buf[1] = { (uint8_t)dont_show };
    pen_write_file("SYSTEM/WELCOME.CFG", buf, 1);
}

static void welcome_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* Top Banner */
    wm_fill_rect(x, y, w, 60, FB_WHITE);
    wm_fill_rect(x, y + 59, w, 1, FB_DARK_GREY);
    wm_fill_rect(x, y + 60, w, 1, FB_WHITE);
    
    wm_draw_text(x + 15, y + 15, "Welcome to StratOS 0.1", FB_BLUE);
    wm_draw_text(x + 15, y + 30, "Beyond the stratOSphere.", FB_DARK_GREY);
    wm_draw_text(x + 15, y + 45, "Select an interactive tour to begin:", FB_BLACK);
    
    /* Notice Box */
    int notice_y = y + 200;
    int notice_h = 34;
    wm_fill_rect(x + 10, notice_y, w - 20, notice_h, FB_WHITE);
    wm_fill_rect(x + 10, notice_y, w - 20, 1, FB_DARK_GREY);
    wm_fill_rect(x + 10, notice_y, 1, notice_h, FB_DARK_GREY);
    wm_fill_rect(x + 10, notice_y + notice_h - 1, w - 20, 1, FB_WHITE);
    wm_fill_rect(x + w - 11, notice_y, 1, notice_h, FB_WHITE);
    
    wm_draw_text(x + 18, notice_y + 8, "NOTE: This is a pre-release version.", FB_RED);
    wm_draw_text(x + 18, notice_y + 20, "You're using StratOS! :-)", FB_DARK_GREY);
}

static void create_welcome_ui(void) {
    welcome_win = wm_create_window("Welcome to StratOS", 120, 70, 340, 320);
    wm_set_close_handler(welcome_win, welcome_close_cb);
    wm_set_content_handler(welcome_win, welcome_paint);
    
    /* Interactive Tour Buttons (Slightly taller for a modern feel) */
    btn_files = wm_add_button(welcome_win, 15, 75, 145, 28, "Browse Files...");
    btn_write = wm_add_button(welcome_win, 175, 75, 145, 28, "Write a Document");
    btn_ency  = wm_add_button(welcome_win, 15, 115, 145, 28, "Read Encyclopedia");
    btn_task  = wm_add_button(welcome_win, 175, 115, 145, 28, "Monitor System");
    
    /* Checkbox */
    chk_show = wm_add_checkbox(welcome_win, 15, 180, "Don't show on startup", WM_ANCHOR_TL, 0);
    if (dont_show) wm_widget_set_checked(chk_show, 1);
    
    /* Close Button */
    btn_close = wm_add_button(welcome_win, 235, 275, 85, 24, "Close");
}

void welcome_launch(void) {
    load_welcome_pref();
    if (dont_show) return; /* Respect user preference on boot */
    if (wm_window_alive(welcome_win)) { wm_focus(welcome_win); return; }
    create_welcome_ui();
}

void welcome_force_launch(void) {
    if (wm_window_alive(welcome_win)) { wm_focus(welcome_win); return; }
    create_welcome_ui();
}

int welcome_handle_button(int id) {
    if (id == btn_files) {
        wm_menu_set_open(1); /* Opens Start Menu to guide them to Files */
        wm_close(welcome_win);
        return 1;
    }
    if (id == btn_write) {
        writepad_launch();
        wm_close(welcome_win);
        return 1;
    }
    if (id == btn_ency) {
        encyclopedia_launch();
        wm_close(welcome_win);
        return 1;
    }
    if (id == btn_task) {
        taskmanager_launch();
        wm_close(welcome_win);
        return 1;
    }
    if (id == btn_close) {
        if (chk_show >= 0 && wm_widget_checked(chk_show)) {
            dont_show = 1;
            save_welcome_pref();
        } else {
            dont_show = 0;
            save_welcome_pref();
        }
        wm_close(welcome_win);
        return 1;
    }
    return 0;
}