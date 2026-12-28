/* ==========================================================
 * StratOS Window Manager (wm.c)
 * Architecturally reorganized for retail-grade maintainability.
 * Ghost-Click Exorcism & Animation Removal applied.
 * ========================================================== */

#include <graphics/wm.h>
#include <graphics/wm_bus.h>
#include <graphics/framebuffer.h>
#include <graphics/canvas.h>
#include <graphics/font5x7.h>
#include <graphics/font.h>
#include <graphics/icon.h>
#include <graphics/ssfn.h>
#include <fs/pen.h>
#include <fs/vfs.h>
#include <lib/libstrat.h>
#include <drivers/mouse.h>
#include <hal/audio.h>
#include <graphics/theme.h>
#include <lib/png.h>
#include <mm/heap.h>

/* ==========================================
 * STRAT16 HIGH COLOR FALLBACK
 * If the macros are missing from the header, 
 * define them locally so the WM can compile.
 * ========================================== */
#ifndef STRAT16_BLACK
#define RGB565(r, g, b) (uint16_t)( \
    (((uint16_t)(r) & 0xF8) << 8) | \
    (((uint16_t)(g) & 0xFC) << 3) | \
    ((uint16_t)(b) >> 3) )

#define STRAT16_BLACK       RGB565(0,   0,   0)
#define STRAT16_WHITE       RGB565(255, 255, 255)
#define STRAT16_LIGHT_GREY  RGB565(192, 192, 192)
#define STRAT16_DARK_GREY   RGB565(128, 128, 128)
#define STRAT16_GREY        RGB565(160, 160, 160)
#define STRAT16_BLUE        RGB565(0,   0,   255)
#define STRAT16_LIGHT_BLUE  RGB565(0,   120, 215) /* Win98 Titlebar */
#define STRAT16_RED         RGB565(255, 0,   0)
#define STRAT16_GREEN       RGB565(0,   255, 0)
#endif

/* ==========================================================
 * [1] CONSTANTS & MACROS
 * ========================================================== */
#define WM_CLOSE_SIZE   10
#define WM_FRAME_PAD    2
#define WM_MIN_W        80
#define WM_MIN_H        60
#define WM_GRIP         12
#define WM_EV_RESIZE 99
#define BTN_PAD_X       10
#define BTN_PAD_Y       5
#define BTN_MIN_W       48
#define BTN_MIN_H       20
#define MENU_PAD_X      12
#define MENU_MIN_W      130
#define CTX_MAX         8
#define CTX_COLS        24
#define CTX_PAD_X       10
#define CTX_MIN_W       80
#define PM_MAX_ITEMS    12
#define PM_COLS         24
#define PM_PAD_X        10
#define PM_MIN_W        72
#define PM_SEP_H        5
#define WRAP_MAX        12
#define WRAP_COLS       96
#define DLG_MSG_MAX     192
#define DLG_PAD         14
#define DLG_MIN_W       220
#define DLG_MAX_W       460
#define DLG_ICON_W      24
#define DLG_ICON_GAP    12
#define DLG_BTN_GAP     10
#define PANEL_PAD       16
#define RUN_MIN_W       260
#define RUN_MAX_W       460
#define RUN_FIELD_H     18

/* Taskbar */
#define TB_START_X      4
#define TB_TAB_GAP      2
#define TB_TAB_PAD      7
#define TB_TAB_MIN_W    28
#define TB_TAB_MAX_W    168
#define TB_TAB_H        18
#define TB_EDGE_GAP     4
#define TB_MUTE_W       22

#define NUM_ICONS 4

/* ==========================================================
 * [2] TYPES & STRUCTURES
 * ========================================================== */
typedef struct {
    int used, minimized, snapped;
    int sx, sy, sw, sh;
    int x, y, w, h;
    char title[24];
    int chrome_top, chrome_bottom;
    int min_w, min_h;
} wm_window_t;

typedef struct {
    int used, win;
    int x, y, w, h;
    int anchor;
    char label[24];
} wm_button_t;

typedef struct {
    int used, win, kind;
    int x, y, w, h;
    int anchor;
    int checked;
    int value, vmax;
    int group;
    int count, sel, top;
    char items[WM_LIST_MAX][24];
    char label[24];
    wm_widget_fn handler;
} wm_widget_t;

typedef struct {
    int x, y, w, h;
    char lines[WRAP_MAX][WRAP_COLS];
    int nlines, line_h;
    int icon_x, icon_y, icon_allow;
    int text_x, text_y;
    int btn_count, btn_h;
    int btn_x[3], btn_w[3], btn_y;
    const char *btn_label[3];
} dlg_layout_t;

typedef struct {
    int x, y, w, h;
    int line_h, text_y;
    int btn_x, btn_y, btn_w, btn_h;
    int field_x, field_y, field_w, field_h;
    int drop_x, drop_y, drop_w, drop_h; /* NEW: Dropdown button geometry */
} panel_t;

typedef struct {
    int count;
    int x[WM_MAX_WINDOWS];
    int w[WM_MAX_WINDOWS];
    int left, right, total;
} tb_layout_t;

typedef struct {
    const char *label;
    int action_id;
    int is_submenu;
} menu_entry_t;

/* ==========================================================
 * [3] FORWARD DECLARATIONS
 * ========================================================== */
/* About Dialog Banner (Implemented in about.c) */
extern void about_draw_banner(int x, int y);
#define BANNER_W 280
#define BANNER_H 60
static uint8_t inb(uint16_t port);
static void outb(uint16_t port, uint8_t val);
static void damage_reset(void);
static void damage_add_rect(int x, int y, int w, int h);
static void damage_add_window(const wm_window_t *w);
static void damage_whole_screen(void);
static void damage_taskbar(void);
static void damage_menu_areas(void);
static void damage_focus_pair(int old_id, int new_id);
static int  clip_rect(int *x, int *y, int *w, int *h);
static void draw_rect_clipped(int x, int y, int w, int h, uint32_t color);
static void draw_outline_clipped(int x, int y, int w, int h, uint32_t color);
static void draw_pixel_clipped(int x, int y, uint32_t color);
static void draw_glyph_clipped(int x, int y, char c, int scale, uint32_t color);
static void draw_string_clipped(int x, int y, const char *s, int scale, uint32_t color);
static void button_size(const char *label, int *w, int *h);
static int  wrap_text(const char *s, int max_w, char out[WRAP_MAX][WRAP_COLS]);
static int  menu_item_h(void);
static int  check_row_h(void);
static int  slider_row_h(void);
static uint32_t pack_rgb(uint8_t r, uint8_t g, uint8_t b);
static void draw_ssfn_string_at(int x, int y, const char *s, uint8_t ci, int baseline);
static uint8_t cmos_read(uint8_t reg);
static uint8_t bcd(uint8_t v);
static void rtc_read(int *hh, int *mm, int *ss);
static void clock_string(char *buf);
static void tb_start_rect(int *x, int *y, int *w, int *h);
static void tb_showdesk_rect(int *x, int *y, int *w, int *h);
static void tb_clock_rect(int *x, int *y, int *w, int *h);
static void tb_mute_rect(int *x, int *y, int *w, int *h);
static void tb_indicators_rect(int *x, int *y, int *w, int *h);
static void tb_layout(tb_layout_t *L);
static int  tb_index_of_id(const tb_layout_t *L, int id);
static void tb_fit_text(const char *src, int maxw, char *dst, int dstcap);
static void tb_damage_tab(const tb_layout_t *L, int id);
static void paint_taskbar_clipped(void);
static void paint_icons_clipped(void);
static void draw_rubberband(void);
static void menu_metrics(int *x, int *y, int *w, int *h);
static void submenu_metrics(int *x, int *y, int *w, int *h);
static void draw_menu(void);
static void dlg_layout(dlg_layout_t *L);
static void draw_dlg_icon(int ix, int iy);
static void draw_dialog(void);
static void draw_balloon(void);
static void draw_tooltip(void);
static void about_layout(panel_t *P);
static void draw_about(void);
static void help_layout(panel_t *P);
static void draw_help(void);
static void run_layout(panel_t *P);
static void draw_run(void);
static void ctx_metrics(int *x, int *y, int *w, int *h);
static void draw_ctx(void);
static void pm_measure(void);
static int  pm_index_at(int mx, int my);
static void draw_popup_menu(void);
static void button_rect(const wm_button_t *b, const wm_window_t *w, int *ax, int *ay);
static void widget_rect(const wm_widget_t *g, const wm_window_t *w, int *ax, int *ay);
static void minbox_rect(const wm_window_t *w, int *x, int *y);
static void maxbox_rect(const wm_window_t *w, int *x, int *y);
static void closebox_rect(const wm_window_t *w, int *x, int *y);
static void client_rect_of(const wm_window_t *w, int *cx, int *cy, int *cw, int *ch);
static void draw_widget(int wid);
static void list_scroll_to(wm_widget_t *g, int y, int ay);
static int  widget_alloc(int win, int kind, int x, int y, int w, int h, int anchor, wm_widget_fn handler);
static void draw_button(int bid);
static void draw_caption_boxes(const wm_window_t *w, int focused);
static void draw_window(int id);

/* ==========================================================
 * [4] GLOBAL STATE
 * ========================================================== */
static wm_window_t windows[WM_MAX_WINDOWS];
static wm_button_t buttons[WM_MAX_BUTTONS];
static wm_widget_t widgets[WM_MAX_WIDGETS];
static wm_content_fn content_handlers[WM_MAX_WINDOWS];
static wm_input_fn input_handlers[WM_MAX_WINDOWS];
static wm_close_cb_t close_handlers[WM_MAX_WINDOWS];
static int win_cursor[WM_MAX_WINDOWS];
static int zorder[WM_MAX_WINDOWS];
static int zcount = 0;
static int focused_id = -1;
static int pressed_btn = -1;
static void (*button_handler)(int) = 0;
static void (*sfx_handler)(int) = 0;
static int last_sec = -1;
static int drag_widget = -1;
static int drag_mode = 0;
static int menu_open = 0;
static int menu_hover = -1;
static int submenu_open = 0;
static int submenu_hover = -1;
static int icon_selected[NUM_ICONS] = {0};
static int in_redraw = 0;
static int tb_hover_id = -1;
static int g_mouse_x = 0;
static int g_mouse_y = 0;

/* Window Ghost Outline Engine State */
static int ghost_active = 0;
static int ghost_x = 0, ghost_y = 0, ghost_w = 0, ghost_h = 0;

/* ==========================================
 * HOURGLASS CURSOR ENGINE
 * ========================================== */
static int g_wm_busy = 0;

/* 16x16 1-bit mask for the classic Hourglass */
static const uint16_t hourglass_mask[16] = {
    0xFFFF, 0xFFFF, 0xC003, 0x6006, 
    0x300C, 0x1818, 0x0C30, 0x0660, 
    0x0660, 0x0C30, 0x1818, 0x300C, 
    0x6006, 0xC003, 0xFFFF, 0xFFFF
};

void wm_set_busy(int busy) {
    if (g_wm_busy != busy) {
        g_wm_busy = busy;
        /* Damage the area around the last known mouse position to force a redraw */
        damage_add_rect(g_mouse_x - 16, g_mouse_y - 16, 48, 48);
        wm_redraw();
    }
}

static void wm_draw_hourglass(int cx, int cy) {
    int y, x;
    for (y = 0; y < 16; y++) {
        uint16_t row = hourglass_mask[y];
        for (x = 0; x < 16; x++) {
            if (row & (0x8000 >> x)) {
                /* Draw black outline */
                wm_fill_rect(cx + x, cy + y, 1, 1, FB_BLACK);
            } else {
                /* Draw pale yellow glass interior */
                wm_fill_rect(cx + x, cy + y, 1, 1, 231); /* 231 = Win9x Pale Yellow */
            }
        }
    }
}

/* ==========================================
 * WINDOW DROP SHADOW RENDERER
 * Draws a soft, multi-layered shadow behind a window
 * ========================================== */
void wm_draw_drop_shadow(int x, int y, int w, int h) {
    /* We draw 4 layers of black shadows, fading outwards */
    struct { int offset; uint8_t alpha; } layers[] = {
        { 1, 64 },  /* Tight, dark shadow */
        { 2, 32 },  /* Mid shadow */
        { 4, 16 },  /* Soft outer glow */
        { 6, 8 }    /* Ambient bleed */
    };

    for (int i = 0; i < 4; i++) {
        int off = layers[i].offset;
        uint8_t alpha = layers[i].alpha;
        
        /* Right Edge Shadow */
        for (int dy = off; dy < h + off; dy++) {
            for (int dx = 0; dx < off; dx++) {
                fb_blend_pixel(x + w + dx, y + dy, 0, 0, 0, alpha);
            }
        }
        
        /* Bottom Edge Shadow */
        for (int dy = 0; dy < off; dy++) {
            for (int dx = off; dx < w + off; dx++) {
                fb_blend_pixel(x + dx, y + h + dy, 0, 0, 0, alpha);
            }
        }
        
        /* Bottom-Right Corner Shadow */
        for (int dy = 0; dy < off; dy++) {
            for (int dx = 0; dx < off; dx++) {
                fb_blend_pixel(x + w + dx, y + h + dy, 0, 0, 0, alpha);
            }
        }
    }
}
/* ==========================================
 * TOOLTIP ENGINE
 * ========================================== */
#define TOOLTIP_DELAY_MS 500
static int tooltip_active = 0;
static int tooltip_target = -1; 
static uint32_t tooltip_hover_start_ms = 0;
static int tooltip_x = 0, tooltip_y = 0;
static char tooltip_text[64];

static menu_entry_t root_menu[] = {
    {"Programs", -1, 1}, {"Control Panel", 1, 0}, {"Help", 11, 0},
    {"About StratOS", 12, 0}, {"Shut Down...", 13, 0}
};
#define ROOT_MENU_ITEMS 5

static menu_entry_t programs_menu[] = {
    {"File Manager", 0, 0}, {"Notepad", 2, 0}, {"Paint", 3, 0}, {"Calculator", 4, 0}, {"Task Manager", 5, 0},
    {"Media Player", 6, 0}, {"Wyrm", 7, 0}, {"Minesweeper", 8, 0}, {"BezDemo", 9, 0}, {"Icon Studio", 10, 0},
    {"Strat3D", 14, 0}, {"StratOS Encyclopedia", 15, 0}, {"WritePad", 16, 0}, {"Welcome Tour", 17, 0}
};
#define PROGRAMS_MENU_ITEMS 14

static uint8_t desktop_color = CANVAS_BG;
static int watermark_on = 1;
static int icon_x[NUM_ICONS] = { 8, 8, 8, 8 };
static int icon_y[NUM_ICONS] = { 24, 88, 152, 216 };
static const char *icon_labels[NUM_ICONS] = { "File Manager", "Paint", "Terminal", "Viewer" };
static const char *icon_files[NUM_ICONS] = { "FILEMAN.ICN", "PAINT.ICN", "TERM.ICN", "VIEWER.ICN" };
static icon_t desktop_icons[NUM_ICONS];
static uint8_t icon_buf[NUM_ICONS][4096];

static int dlg_active = 0;
static char dlg_title[24];
static char dlg_msg[DLG_MSG_MAX];
static wm_dlg_icon_t dlg_icon = DLG_ICON_NONE;
static wm_dlg_buttons_t dlg_buttons = DLG_BTN_OK;
static wm_dlg_callback_t dlg_cb = 0;
static void (*dlg_on_ok)(void) = 0;

static int about_open = 0, help_open = 0, run_open = 0;
static char run_text[64];
static char run_title[24];

static int ctx_open = 0, ctx_x = 0, ctx_y = 0, ctx_count = 0;
static char ctx_items[CTX_MAX][CTX_COLS];

static int pm_open = 0, pm_x = 0, pm_y = 0, pm_w = 0, pm_h = 0;
static int pm_count = 0, pm_sep = -1, pm_hover = -1;
static char pm_items[PM_MAX_ITEMS][PM_COLS];
static wm_menu_cb_t pm_cb = 0;

static int taskbar_muted = 0;

/* ==========================================
 * BALLOON NOTIFICATION ENGINE
 * ========================================== */
static int balloon_active = 0;
static char balloon_title[32];
static char balloon_msg[96];
static int balloon_x, balloon_y, balloon_w, balloon_h;
static int balloon_close_x, balloon_close_y;
static uint32_t balloon_expire_ms = 0;
extern volatile uint32_t pit_ticks;

static const char *about_lines[6] = {
    "The greatest operating system ever created.",
    "StratOS. Beyond the stratOSphere.",
    "Copyright (C) 2026, 2027 Neosoft Inc.",
    "",
    "You're beyond the stratOSphere!",
    "Happy New Year!"
};
#define ABOUT_LINES 6
#define ABOUT_VER "StratOS v0.1.1"

static const char *help_lines[14] = {
    "Alt-Tab            Cycle window focus", "Alt-F4             Close focused window", "Ctrl-D             Show desktop / restore",
    "Alt-R              Run command box", "Alt-Space          Window system menu", "Ctrl-C/X/V         Copy, Cut, and Paste",
    "Arrows, Home, End  Move text cursor", "Escape             Close box, menu, help", "F1                 Toggle this guide",
    "Double-click       Open file or launch app", "Right-click        Context menus", "Alt-drag           Move window from body",
    "Drag to edge       Snap half or maximize", "HELPMAN app        Full topic manual"
};
#define HELP_LINES 14


/* ==========================================================
 * [5] CORE UTILITIES (I/O, Math, Strings, RTC, SSFN)
 * ========================================================== */
static uint8_t inb(uint16_t port) {
    uint8_t val;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

int wm_text_width(const char *s) {
    return font_string_width(s ? s : "", font_get_default());
}

static void button_size(const char *label, int *w, int *h) {
    const font_t *f = font_get_default();
    int tw = font_string_width(label ? label : "", f);
    int ww = tw + BTN_PAD_X * 2;
    int hh = (int)f->height + BTN_PAD_Y * 2;
    if (ww < BTN_MIN_W) ww = BTN_MIN_W;
    if (hh < BTN_MIN_H) hh = BTN_MIN_H;
    if (w) *w = ww;
    if (h) *h = hh;
}

void wm_button_size(const char *label, int *w, int *h) { button_size(label, w, h); }

static int menu_item_h(void) {
    int h = (int)font_get_default()->height + 8;
    return (h < 16) ? 16 : h;
}

static int check_row_h(void) {
    int h = (int)font_get_default()->height + 2;
    return (h < 12) ? 12 : h;
}

static int slider_row_h(void) {
    int h = (int)font_get_default()->height + 4;
    return (h < 12) ? 12 : h;
}

static int wrap_text(const char *s, int max_w, char out[WRAP_MAX][WRAP_COLS]) {
    const font_t *f = font_get_default();
    int ln = 0, i, tl;
    char ch[2];
    for (i = 0; i < WRAP_MAX; i++) out[i][0] = 0;
    if (!s) s = "";
    if (max_w < 32) max_w = 32;
    ch[1] = 0;
    while (*s && ln < WRAP_MAX) {
        int len = 0, w = 0, last_space = -1, consumed = 0;
        while (s[consumed] && s[consumed] != '\n' && len < WRAP_COLS - 1) {
            int cwv;
            ch[0] = s[consumed];
            cwv = font_char_width(ch[0], f);
            if (w + cwv > max_w && len > 0) break;
            out[ln][len++] = ch[0];
            w += cwv;
            if (ch[0] == ' ') last_space = len - 1;
            consumed++;
        }
        out[ln][len] = 0;
        if (s[consumed] == '\n') {
            consumed++;
        } else if (s[consumed] && last_space >= 0 && len > 0) {
            consumed = last_space + 1;
            out[ln][last_space] = 0;
        }
        tl = 0; while (out[ln][tl]) tl++;
        while (tl > 0 && out[ln][tl - 1] == ' ') out[ln][--tl] = 0;
        ln++;
        s += consumed;
        while (*s == ' ') s++;
    }
    if (ln == 0) ln = 1;
    if (ln > WRAP_MAX) ln = WRAP_MAX;
    return ln;
}

static uint8_t cmos_read(uint8_t reg) { outb(0x70, reg); return inb(0x71); }
static uint8_t bcd(uint8_t v) { return (uint8_t)((v & 0x0F) + ((v >> 4) * 10)); }

static void rtc_read(int *hh, int *mm, int *ss) {
    uint8_t sec = cmos_read(0x00), min = cmos_read(0x02);
    uint8_t hour = cmos_read(0x04), st = cmos_read(0x0B);
    int pm = 0;
    if (hour & 0x80) { pm = 1; hour &= 0x7F; }
    if (!(st & 0x04)) { sec = bcd(sec); min = bcd(min); hour = bcd(hour); }
    if (!(st & 0x02)) {
        if (pm) hour = (uint8_t)((hour % 12) + 12);
        else if (hour == 12) hour = 0;
    }
    *hh = hour; *mm = min; *ss = sec;
}

static void clock_string(char *buf) {
    int hh, mm, ss;
    rtc_read(&hh, &mm, &ss);
    buf[0] = (char)('0' + hh / 10); buf[1] = (char)('0' + hh % 10); buf[2] = ':';
    buf[3] = (char)('0' + mm / 10); buf[4] = (char)('0' + mm % 10); buf[5] = 0;
}

/* SSFN Engine */
static ssfn_t ssfn_ctx;
static int ssfn_loaded = 0;
static int ssfn_base_size = 12;
static int ssfn_last_err = 0;
static uint32_t ssfn_temp_buf[1024 * 40];

static uint32_t pack_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

int wm_load_ssfn_font(const uint8_t *font_data) {
    int i, r;
    uint8_t *p;
    if (ssfn_loaded) { ssfn_free(&ssfn_ctx); ssfn_loaded = 0; }
    p = (uint8_t *)&ssfn_ctx;
    for (i = 0; i < (int)sizeof(ssfn_t); i++) p[i] = 0;
    r = ssfn_load(&ssfn_ctx, font_data);
    ssfn_last_err = r;
    if (r == 0) {
        ssfn_select(&ssfn_ctx, SSFN_FAMILY_ANY, "", SSFN_STYLE_REGULAR, ssfn_base_size);
        ssfn_loaded = 1;
        return 0;
    }
    return -1;
}

int wm_ssfn_last_error(void) { return ssfn_last_err; }

void wm_select_ssfn_size(int size) {
    if (size < 6) size = 6;
    ssfn_base_size = size;
    if (ssfn_loaded) ssfn_select(&ssfn_ctx, SSFN_FAMILY_ANY, "", SSFN_STYLE_REGULAR, size);
}

static void draw_ssfn_string_at(int x, int y, const char *s, uint8_t ci, int baseline) {
    int i, row, col, str_w = 0, str_h = 0, left = 0, top = 0, render_w;
    const char *ptr;
    ssfn_buf_t dst;
    uint32_t fg32;
    if (!ssfn_loaded) { draw_string_clipped(x, y, s, 1, ci); return; }
    if (ci == FB_WHITE) fg32 = 0xFFFFFFFFu;
    else if (ci == FB_BLACK) fg32 = 0xFF000000u;
    else fg32 = 0xFFC0C0C0u;
    dst.ptr = (uint8_t *)ssfn_temp_buf;
    dst.w = 1024; dst.h = 40; dst.p = 1024 * 4;
    dst.x = 0; dst.y = baseline; dst.fg = fg32;
    for (i = 0; i < 1024 * 40; i++) ssfn_temp_buf[i] = 0;
    ptr = s;
    while (*ptr) {
        int consumed = ssfn_render(&ssfn_ctx, &dst, ptr);
        if (consumed <= 0) break;
        ptr += consumed;
    }
    ssfn_bbox(&ssfn_ctx, s, &str_w, &str_h, &left, &top);
    render_w = (str_w > 1024) ? 1024 : str_w;
    if (render_w <= 0) render_w = 1024;
    for (row = 0; row < 40; row++) {
        for (col = 0; col < render_w; col++) {
            uint32_t px = ssfn_temp_buf[row * 1024 + col];
            uint8_t alpha = (px >> 24) & 0xFF;
            if (alpha > 8) { /* Lower threshold to catch soft edges */
                /* Simple Alpha Blend: dst = (src * alpha + dst * (255 - alpha)) / 255 */
                /* Since we are in 8-bit VGA, we approximate by scaling the source color intensity */
                uint8_t src_r = (uint8_t)((px >> 16) & 0xFF);
                uint8_t src_g = (uint8_t)((px >> 8) & 0xFF);
                uint8_t src_b = (uint8_t)(px & 0xFF);
                
                uint8_t blended_r = (uint16_t)src_r * alpha / 255;
                uint8_t blended_g = (uint16_t)src_g * alpha / 255;
                uint8_t blended_b = (uint16_t)src_b * alpha / 255;
                uint32_t final_col = pack_rgb(blended_r, blended_g, blended_b);
                draw_pixel_clipped(x + col, y + row, final_col);
            }
        }
    }
}

void wm_draw_ssfn_string(int x, int y, const char *s, uint8_t ci) {
    int bl = ssfn_base_size - 2;
    if (bl < 4) bl = 4;
    draw_ssfn_string_at(x, y, s, ci, bl);
}

void wm_draw_ssfn_string_sized(int x, int y, const char *s, uint8_t ci, int size) {
    int bl = size - 2;
    if (!ssfn_loaded) { draw_string_clipped(x, y, s, 1, ci); return; }
    if (bl < 4) bl = 4;
    ssfn_select(&ssfn_ctx, SSFN_FAMILY_ANY, "", SSFN_STYLE_REGULAR, size);
    draw_ssfn_string_at(x, y, s, ci, bl);
    ssfn_select(&ssfn_ctx, SSFN_FAMILY_ANY, "", SSFN_STYLE_REGULAR, ssfn_base_size);
}

/* ==========================================================
 * [6] DAMAGE TRACKING & CLIPPING PRIMITIVES
 * ========================================================== */
static int dmg_x0, dmg_y0, dmg_x1, dmg_y1, dmg_active = 0;
static int clip_x0, clip_y0, clip_x1, clip_y1, clip_active = 0;

static void damage_reset(void) { dmg_active = 0; }

static void damage_add_rect(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    if (!dmg_active) {
        dmg_x0 = x; dmg_y0 = y; dmg_x1 = x + w; dmg_y1 = y + h;
        dmg_active = 1; return;
    }
    if (x < dmg_x0) dmg_x0 = x;
    if (y < dmg_y0) dmg_y0 = y;
    if (x + w > dmg_x1) dmg_x1 = x + w;
    if (y + h > dmg_y1) dmg_y1 = y + h;
}

static void damage_add_window(const wm_window_t *w) {
    damage_add_rect(w->x - 1, w->y - 1, w->w + 2, w->h + 2);
}

static void damage_whole_screen(void) {
    dmg_x0 = 0; dmg_y0 = 0; dmg_x1 = FB_WIDTH; dmg_y1 = FB_HEIGHT; dmg_active = 1;
}

void wm_damage_screen(int x, int y, int w, int h) { damage_add_rect(x, y, w, h); }

static void damage_taskbar(void) {
    damage_add_rect(0, FB_HEIGHT - WM_TASKBAR_HEIGHT, FB_WIDTH, WM_TASKBAR_HEIGHT);
}

static void damage_menu_areas(void) {
    int mx, my, mw, mh, sx, sy, sw, sh;
    menu_metrics(&mx, &my, &mw, &mh);
    damage_add_rect(mx - 2, my - 2, mw + 4, mh + 4);
    submenu_metrics(&sx, &sy, &sw, &sh);
    damage_add_rect(sx - 2, sy - 2, sw + 4, sh + 4);
}

static void damage_focus_pair(int old_id, int new_id) {
    if (old_id == new_id) return;
    if (old_id >= 0 && old_id < WM_MAX_WINDOWS && windows[old_id].used)
        damage_add_window(&windows[old_id]);
    if (new_id >= 0 && new_id < WM_MAX_WINDOWS && windows[new_id].used)
        damage_add_window(&windows[new_id]);
}

static int clip_rect(int *x, int *y, int *w, int *h) {
    int cx0 = *x, cy0 = *y, cx1 = *x + *w, cy1 = *y + *h;
    if (*w <= 0 || *h <= 0) return 0;
    if (!dmg_active) return 0;
    if (cx0 < dmg_x0) cx0 = dmg_x0;
    if (cy0 < dmg_y0) cy0 = dmg_y0;
    if (cx1 > dmg_x1) cx1 = dmg_x1;
    if (cy1 > dmg_y1) cy1 = dmg_y1;
    if (clip_active) {
        if (cx0 < clip_x0) cx0 = clip_x0;
        if (cy0 < clip_y0) cy0 = clip_y0;
        if (cx1 > clip_x1) cx1 = clip_x1;
        if (cy1 > clip_y1) cy1 = clip_y1;
    }
    if (cx0 >= cx1 || cy0 >= cy1) return 0;
    *x = cx0; *y = cy0; *w = cx1 - cx0; *h = cy1 - cy0;
    return 1;
}

static void draw_rect_clipped(int x, int y, int w, int h, uint32_t color) {
    if (clip_rect(&x, &y, &w, &h)) fb_draw_rect(x, y, w, h, color);
}

static void draw_outline_clipped(int x, int y, int w, int h, uint32_t color) {
    draw_rect_clipped(x, y, w, 1, color);
    draw_rect_clipped(x, y + h - 1, w, 1, color);
    draw_rect_clipped(x, y, 1, h, color);
    draw_rect_clipped(x + w - 1, y, 1, h, color);
}

static void draw_pixel_clipped(int x, int y, uint32_t color) {
    int px = x, py = y, pw = 1, ph = 1;
    if (clip_rect(&px, &py, &pw, &ph)) fb_put_pixel(x, y, color);
}

static void draw_glyph_clipped(int x, int y, char c, int scale, uint32_t color) {
    const font_t *f = font_get_default();
    int gw, gh, cx0, cy0, cx1, cy1, row, col;
    if (scale < 1) scale = 1;
    gw = (int)f->width * scale;
    gh = (int)f->height * scale;
    if (!dmg_active) return;
    cx0 = x; cy0 = y; cx1 = x + gw; cy1 = y + gh;
    if (cx0 < dmg_x0) cx0 = dmg_x0;
    if (cy0 < dmg_y0) cy0 = dmg_y0;
    if (cx1 > dmg_x1) cx1 = dmg_x1;
    if (cy1 > dmg_y1) cy1 = dmg_y1;
    if (clip_active) {
        if (cx0 < clip_x0) cx0 = clip_x0;
        if (cy0 < clip_y0) cy0 = clip_y0;
        if (cx1 > clip_x1) cx1 = clip_x1;
        if (cy1 > clip_y1) cy1 = clip_y1;
    }
    if (cx0 >= cx1 || cy0 >= cy1) return;
    if (cx0 == x && cy0 == y && cx1 == x + gw && cy1 == y + gh) {
        font5x7_draw_char(x, y, c, scale, (uint8_t)color); /* Cast for legacy font */
        return;
    }
    for (row = cy0; row < cy1; row++) {
        for (col = cx0; col < cx1; col++) {
            if (font5x7_pixel(c, (col - x) / scale, (row - y) / scale))
                fb_put_pixel(col, row, color);
        }
    }
}

static void draw_string_clipped(int x, int y, const char *s, int scale, uint32_t color) {
    const font_t *f = font_get_default();
    if (!s) return;
    if (scale < 1) scale = 1;
    while (*s) {
        draw_glyph_clipped(x, y, *s, scale, color);
        x += font_char_width(*s, f) * scale;
        s++;
    }
}

void wm_fill_rect(int x, int y, int w, int h, uint32_t color) { 
    draw_rect_clipped(x, y, w, h, color); 
}

void wm_draw_text(int x, int y, const char *s, uint32_t color) { 
    draw_string_clipped(x, y, s, 1, color); 
}

/* ==========================================================
 * [7] GEOMETRY & HIT-TESTING (GHOST-CLICK EXORCISM)
 * ========================================================== */
static void client_rect_of(const wm_window_t *w, int *cx, int *cy, int *cw, int *ch) {
    int x0 = w->x + WM_FRAME_PAD;
    int y0 = w->y + WM_TITLE_HEIGHT + WM_FRAME_PAD + w->chrome_top;
    int x1 = w->x + w->w - WM_FRAME_PAD;
    int y1 = w->y + w->h - WM_FRAME_PAD - w->chrome_bottom;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    *cx = x0; *cy = y0; *cw = x1 - x0; *ch = y1 - y0;
}

void wm_get_client_rect(int win, int *x, int *y, int *w, int *h) {
    int cx, cy, cw, ch;
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) {
        if (x) *x = 0; if (y) *y = 0; if (w) *w = 0; if (h) *h = 0;
        return;
    }
    client_rect_of(&windows[win], &cx, &cy, &cw, &ch);
    if (x) *x = cx; if (y) *y = cy; if (w) *w = cw; if (h) *h = ch;
}

static void button_rect(const wm_button_t *b, const wm_window_t *w, int *ax, int *ay) {
    *ax = w->x + b->x; *ay = w->y + b->y;
    if (b->anchor == WM_ANCHOR_TR || b->anchor == WM_ANCHOR_BR) *ax = w->x + w->w - b->x - b->w;
    if (b->anchor == WM_ANCHOR_BL || b->anchor == WM_ANCHOR_BR) *ay = w->y + w->h - b->y - b->h;
    if (*ay < w->y + WM_TITLE_HEIGHT) *ay = w->y + WM_TITLE_HEIGHT;
}

static void widget_rect(const wm_widget_t *g, const wm_window_t *w, int *ax, int *ay) {
    *ax = w->x + g->x; *ay = w->y + g->y;
    if (g->anchor == WM_ANCHOR_TR || g->anchor == WM_ANCHOR_BR) *ax = w->x + w->w - g->x - g->w;
    if (g->anchor == WM_ANCHOR_BL || g->anchor == WM_ANCHOR_BR) *ay = w->y + w->h - g->y - g->h;
    if (*ay < w->y + WM_TITLE_HEIGHT) *ay = w->y + WM_TITLE_HEIGHT;
}

static void minbox_rect(const wm_window_t *w, int *x, int *y)   { *x = w->x + w->w - WM_CLOSE_SIZE - 27; *y = w->y + 2; }
static void maxbox_rect(const wm_window_t *w, int *x, int *y)   { *x = w->x + w->w - WM_CLOSE_SIZE - 15; *y = w->y + 2; }
static void closebox_rect(const wm_window_t *w, int *x, int *y) { *x = w->x + w->w - WM_CLOSE_SIZE - 3;  *y = w->y + 2; }

int wm_window_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h) return zorder[i];
    }
    return -1;
}

int wm_titlebar_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        if (y < w->y + WM_TITLE_HEIGHT) return zorder[i];
        return -1; /* EXORCISM */
    }
    return -1;
}

int wm_closebox_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        int cx, cy;
        closebox_rect(w, &cx, &cy);
        if (x >= cx && x < cx + WM_CLOSE_SIZE && y >= cy && y < cy + WM_CLOSE_SIZE) return zorder[i];
        return -1; /* EXORCISM */
    }
    return -1;
}

int wm_minbox_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        int mx, my;
        minbox_rect(w, &mx, &my);
        if (x >= mx && x < mx + WM_CLOSE_SIZE && y >= my && y < my + WM_CLOSE_SIZE) return zorder[i];
        return -1; /* EXORCISM */
    }
    return -1;
}

int wm_maxbox_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        int mx, my;
        maxbox_rect(w, &mx, &my);
        if (x >= mx && x < mx + WM_CLOSE_SIZE && y >= my && y < my + WM_CLOSE_SIZE) return zorder[i];
        return -1; /* EXORCISM */
    }
    return -1;
}

int wm_resize_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        int gx = w->x + w->w - WM_GRIP, gy = w->y + w->h - WM_GRIP;
        if (x >= gx && y >= gy) return zorder[i];
        return -1; /* EXORCISM */
    }
    return -1;
}

int wm_body_at(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        const wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        int bx, by, bw, bh;
        client_rect_of(w, &bx, &by, &bw, &bh);
        if (bw <= 0 || bh <= 0) return -1;
        if (x >= bx && x < bx + bw && y >= by && y < by + bh) return zorder[i];
        return -1; /* EXORCISM */
    }
    return -1;
}

int wm_consume_body_click(int x, int y) {
    int i;
    for (i = zcount - 1; i >= 0; i--) {
        int wid = zorder[i];
        const wm_window_t *w = &windows[wid];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        int bx, by, bw, bh;
        client_rect_of(w, &bx, &by, &bw, &bh);
        if (bw <= 0 || bh <= 0) return -1;
        if (x >= bx && x < bx + bw && y >= by && y < by + bh) {
            int was_focused = (wid == focused_id);
            wm_focus(wid);
            if (!was_focused) return 1; 
            return 0; 
        }
        return -1; /* EXORCISM */
    }
    return -1; 
}

void wm_set_window_cursor(int win, int kind) {
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    win_cursor[win] = kind;
}

int wm_cursor_kind_at(int x, int y) {
    int i, j;
    if (wm_start_click(x, y) || wm_taskbar_at(x, y) >= 0 || wm_mute_at(x, y)) return MOUSE_HAND;
    if (menu_open || dlg_active || run_open || about_open || ctx_open || help_open || pm_open)
        return MOUSE_ARROW;
    for (i = zcount - 1; i >= 0; i--) {
        int wid = zorder[i];
        const wm_window_t *w = &windows[wid];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue;
        for (j = 0; j < WM_MAX_BUTTONS; j++) {
            int ax, ay;
            if (!buttons[j].used || buttons[j].win != wid) continue;
            button_rect(&buttons[j], w, &ax, &ay);
            if (x >= ax && x < ax + buttons[j].w && y >= ay && y < ay + buttons[j].h) return MOUSE_HAND;
        }
        for (j = 0; j < WM_MAX_WIDGETS; j++) {
            int ax, ay;
            if (!widgets[j].used || widgets[j].win != wid) continue;
            widget_rect(&widgets[j], w, &ax, &ay);
            if (x >= ax && x < ax + widgets[j].w && y >= ay && y < ay + widgets[j].h) return MOUSE_HAND;
        }
        return win_cursor[wid];
    }
    if (wm_icon_at(x, y) >= 0) return MOUSE_HAND;
    return MOUSE_ARROW;
}

/* ==========================================================
 * [8] UI COMPONENTS: TASKBAR & DESKTOP ICONS
 * ========================================================== */
void wm_load_desktop_icons(void) {
    int i;
    for (i = 0; i < NUM_ICONS; i++) {
        int n = vfs_read_file(icon_files[i], icon_buf[i], (int)sizeof(icon_buf[i]));
        if (n > 0 && icon_load(icon_buf[i], (uint32_t)n, &desktop_icons[i]) == 0) continue;
        desktop_icons[i].loaded = 0;
    }
}

static void paint_icons_clipped(void) {
    const theme_t *t = theme_get();
    int i;
    for (i = 0; i < NUM_ICONS; i++) {
        int x = icon_x[i], y = icon_y[i];
        int tw = font_string_width(icon_labels[i], font_get_default());
        
        /* AUTHENTIC WIN9X DITHERED SELECTION */
        if (icon_selected[i]) {
            for (int dy = 0; dy < 50; dy++) {
                for (int dx = 0; dx < 56; dx++) {
                    uint8_t col = ((dx + dy) & 1) ? FB_BLUE : FB_WHITE;
                    draw_pixel_clipped(x + 4 + dx, y + 2 + dy, col);
                }
            }
        }

        if (desktop_icons[i].loaded) icon_draw(x + 8, y + 4, &desktop_icons[i]);
        else draw_rect_clipped(x + 8, y + 6, 32, 32, FB_DARK_GREY);

        if (icon_selected[i]) {
            /* Dithered background for the text label */
            for (int dy = 0; dy < 12; dy++) {
                for (int dx = 0; dx < tw + 8; dx++) {
                    uint8_t col = ((dx + dy) & 1) ? FB_BLUE : FB_WHITE;
                    draw_pixel_clipped(x + 4 + dx, y + 38 + dy, col);
                }
            }
            /* Shadow for readability over the dither */
            draw_string_clipped(x + 9, y + 41, icon_labels[i], 1, FB_BLACK);
            draw_string_clipped(x + 8, y + 40, icon_labels[i], 1, FB_WHITE);
        } else {
            draw_string_clipped(x + 9, y + 39, icon_labels[i], 1, FB_BLACK);
            draw_string_clipped(x + 8, y + 38, icon_labels[i], 1, FB_WHITE);
        }
    }
}

void wm_draw_png(int x, int y, const char *vfs_path) {
    static uint8_t png_file_buf[65536]; /* 64KB scratch buffer for icon assets */
    png_image_t img;
    
    int n = vfs_read_file(vfs_path, png_file_buf, sizeof(png_file_buf));
    if (n <= 0) return;

    /* Decode the PNG into a 32-bit ARGB heap buffer */
    if (png_decode(png_file_buf, n, &img) == 0) {
        for (uint32_t row = 0; row < img.height; row++) {
            for (uint32_t col = 0; col < img.width; col++) {
                uint32_t offset = (row * img.width + col) * 4;
                
                /* PNG spec dictates RGBA byte order */
                uint8_t r = img.pixels[offset + 0];
                uint8_t g = img.pixels[offset + 1];
                uint8_t b = img.pixels[offset + 2];
                uint8_t a = img.pixels[offset + 3];

                if (a > 128) { 
                    uint32_t color_rgb = pack_rgb(r, g, b);
                    draw_pixel_clipped(x + col, y + row, color_rgb);
                }
            }
        }
        /* CRITICAL: Release the heap memory allocated by the Deflate engine */
        kfree(img.pixels);
    }
}

void wm_clear_icon_selection(void) {
    int i, changed = 0;
    for (i = 0; i < NUM_ICONS; i++) {
        if (icon_selected[i]) {
            icon_selected[i] = 0;
            changed = 1;
        }
    }
    if (changed) damage_add_rect(0, 0, 96, FB_HEIGHT);
}

void wm_set_selected_icon(int idx) {
    wm_clear_icon_selection();
    if (idx >= 0 && idx < NUM_ICONS) {
        icon_selected[idx] = 1;
        damage_add_rect(0, 0, 96, FB_HEIGHT);
    }
}

int wm_is_icon_selected(int idx) {
    if (idx >= 0 && idx < NUM_ICONS) return icon_selected[idx];
    return 0;
}

int wm_icon_at(int x, int y) {
    int i;
    for (i = 0; i < NUM_ICONS; i++) {
        int ix = icon_x[i];
        int iy = icon_y[i];
        /* Hit box: 64px wide, 52px tall (icon + text label) */
        if (x >= ix && x < ix + 64 && y >= iy && y < iy + 52) return i;
    }
    return -1;
}

static void tb_start_rect(int *x, int *y, int *w, int *h) {
    int tw = font_string_width("Start", font_get_default());
    int ww = tw + 20;
    if (ww < 44) ww = 44;
    if (ww > 120) ww = 120;
    *x = TB_START_X;
    *y = FB_HEIGHT - WM_TASKBAR_HEIGHT + 3;
    *w = ww;
    *h = TB_TAB_H;
}

static void tb_showdesk_rect(int *x, int *y, int *w, int *h) {
    int sx, sy, sw, sh;
    tb_start_rect(&sx, &sy, &sw, &sh);
    *w = 28;             /* Width of the Show Desktop button */
    *h = sh;             /* Same height as Start button */
    *x = sx + sw + 4;    /* 4px gap after Start button */
    *y = sy;
}

static void tb_clock_rect(int *x, int *y, int *w, int *h) {
    int tw = font_string_width("00:00", font_get_default());
    int ww = tw + 12;
    if (ww < 40) ww = 40;
    if (ww > 120) ww = 120;
    *w = ww;
    *h = TB_TAB_H - 2;
    *x = FB_WIDTH - ww - TB_EDGE_GAP;
    *y = FB_HEIGHT - WM_TASKBAR_HEIGHT + 4;
}

static void tb_mute_rect(int *x, int *y, int *w, int *h) {
    int cx, cy, cw, ch;
    tb_clock_rect(&cx, &cy, &cw, &ch);
    *w = TB_MUTE_W;
    *h = WM_TASKBAR_HEIGHT;
    *x = cx - TB_MUTE_W - TB_EDGE_GAP;
    *y = FB_HEIGHT - WM_TASKBAR_HEIGHT;
}

static void tb_indicators_rect(int *x, int *y, int *w, int *h) {
    int mx, my, mw, mh;
    tb_mute_rect(&mx, &my, &mw, &mh);
    *w = 28; /* 14px per indicator */
    *h = WM_TASKBAR_HEIGHT - 4;
    *x = mx - *w - TB_EDGE_GAP;
    *y = FB_HEIGHT - WM_TASKBAR_HEIGHT + 2;
}

static void tb_layout(tb_layout_t *L) {
    const font_t *f = font_get_default();
    int i, sx, sy, sw, sh, mx, my, mw, mh;
    int avail, gaps, need = 0, remaining, left;
    int locked[WM_MAX_WINDOWS];
    L->count = zcount;
    L->total = 0;
    L->left = 0;
    L->right = 0;
    for (i = 0; i < WM_MAX_WINDOWS; i++) { L->x[i] = 0; L->w[i] = 0; }
    tb_start_rect(&sx, &sy, &sw, &sh);
    int sdx, sdy, sdw, sdh;
    tb_showdesk_rect(&sdx, &sdy, &sdw, &sdh);
    tb_mute_rect(&mx, &my, &mw, &mh);
    int ix, iy, iw, ih;
    tb_indicators_rect(&ix, &iy, &iw, &ih);
    
    L->left = sdx + sdw + 6;
    L->right = ix - TB_EDGE_GAP; /* CRITICAL: Stops tabs from overlapping indicators */
    if (zcount <= 0) return;
    for (i = 0; i < zcount; i++) {
        int tw = font_string_width(windows[zorder[i]].title, f) + TB_TAB_PAD * 2;
        if (tw < TB_TAB_MIN_W) tw = TB_TAB_MIN_W;
        if (tw > TB_TAB_MAX_W) tw = TB_TAB_MAX_W;
        L->w[i] = tw;
        locked[i] = 0;
        need += tw;
    }
    avail = L->right - L->left;
    gaps = (zcount - 1) * TB_TAB_GAP;
    if (avail < TB_TAB_MIN_W) avail = TB_TAB_MIN_W;
    if (need + gaps > avail) {
        remaining = avail - gaps;
        left = zcount;
        for (;;) {
            int share, newly = 0, freed = 0;
            if (left <= 0) break;
            share = remaining / left;
            if (share < TB_TAB_MIN_W) share = TB_TAB_MIN_W;
            for (i = 0; i < zcount; i++) {
                if (locked[i]) continue;
                if (L->w[i] <= share) { locked[i] = 1; freed += L->w[i]; newly++; }
            }
            if (newly == 0 || share == TB_TAB_MIN_W) {
                for (i = 0; i < zcount; i++)
                    if (!locked[i]) { L->w[i] = share; locked[i] = 1; }
                break;
            }
            remaining -= freed;
            left -= newly;
        }
    }
    {
        int cx = L->left;
        for (i = 0; i < zcount; i++) {
            L->x[i] = cx;
            cx += L->w[i] + TB_TAB_GAP;
        }
        L->total = cx - TB_TAB_GAP - L->left;
    }
}

static int tb_index_of_id(const tb_layout_t *L, int id) {
    int i;
    if (id < 0) return -1;
    for (i = 0; i < L->count; i++) if (zorder[i] == id) return i;
    return -1;
}

static void tb_fit_text(const char *src, int maxw, char *dst, int dstcap) {
    const font_t *f = font_get_default();
    int n = 0, w = 0, budget, dots = 0;
    if (!dst || dstcap < 1) return;
    dst[0] = 0;
    if (!src) src = "";
    if (maxw <= 0) return;
    if (font_string_width(src, f) <= maxw) {
        while (src[n] && n < dstcap - 1) { dst[n] = src[n]; n++; }
        dst[n] = 0;
        return;
    }
    budget = maxw - font_string_width("..", f);
    if (budget >= font_char_width('W', f)) dots = 1;
    else budget = maxw;
    while (src[n] && n < dstcap - 3) {
        int cw = font_char_width(src[n], f);
        if (w + cw > budget) break;
        dst[n] = src[n];
        w += cw;
        n++;
    }
    dst[n] = 0;
    if (dots && n > 0 && n < dstcap - 2) {
        dst[n++] = '.';
        dst[n++] = '.';
        dst[n] = 0;
    }
}

static void tb_damage_tab(const tb_layout_t *L, int id) {
    int i = tb_index_of_id(L, id);
    if (i < 0) return;
    damage_add_rect(L->x[i] - 1, FB_HEIGHT - WM_TASKBAR_HEIGHT,
                    L->w[i] + 2, WM_TASKBAR_HEIGHT);
}

/* ==========================================
 * WIN98 HIGH COLOR SHELL PALETTE
 * Bypasses the 8-bit theme engine for pure 24-bit RGB
 * ========================================== */
#define WIN98_FACE       pack_rgb(192, 192, 192)
#define WIN98_HIGHLIGHT  pack_rgb(255, 255, 255)
#define WIN98_SHADOW     pack_rgb(128, 128, 128)
#define WIN98_DARKSHADOW pack_rgb(0,   0,   0)
#define WIN98_LIGHT      pack_rgb(224, 224, 224)
#define WIN98_MENU_HOVER pack_rgb(0,   0,   128)
#define WIN98_TEXT       pack_rgb(0,   0,   0)
#define WIN98_HOVER_TEXT pack_rgb(255, 255, 255)

static void paint_taskbar_clipped(void) {
    int y0 = FB_HEIGHT - WM_TASKBAR_HEIGHT, i, th = (int)font_get_default()->height;
    int sx, sy, sw, sh, cx, cy, cw, ch, mx, my, mw, mh;
    tb_layout_t L;
    char buf[9];
    tb_layout(&L);
    tb_start_rect(&sx, &sy, &sw, &sh);
    tb_clock_rect(&cx, &cy, &cw, &ch);
    tb_mute_rect(&mx, &my, &mw, &mh);

    /* 1. Taskbar Background & Top Bevel */
    draw_rect_clipped(0, y0, FB_WIDTH, WM_TASKBAR_HEIGHT, WIN98_FACE);
    draw_rect_clipped(0, y0, FB_WIDTH, 1, WIN98_HIGHLIGHT);
    draw_rect_clipped(0, y0 + 1, FB_WIDTH, 1, WIN98_LIGHT);

    /* 2. Start Button */
    draw_rect_clipped(sx, sy, sw, sh, WIN98_FACE);
    if (menu_open) {
        draw_rect_clipped(sx, sy, sw, 1, WIN98_DARKSHADOW);
        draw_rect_clipped(sx, sy, 1, sh, WIN98_DARKSHADOW);
        draw_rect_clipped(sx + 1, sy + 1, sw - 2, 1, WIN98_SHADOW);
        draw_rect_clipped(sx + 1, sy + 1, 1, sh - 2, WIN98_SHADOW);
    } else {
        draw_rect_clipped(sx, sy, sw, 1, WIN98_HIGHLIGHT);
        draw_rect_clipped(sx, sy, 1, sh, WIN98_HIGHLIGHT);
        draw_rect_clipped(sx + 1, sy + 1, sw - 2, 1, WIN98_LIGHT);
        draw_rect_clipped(sx + 1, sy + 1, 1, sh - 2, WIN98_LIGHT);
        draw_rect_clipped(sx, sy + sh - 1, sw, 1, WIN98_DARKSHADOW);
        draw_rect_clipped(sx + sw - 1, sy, 1, sh, WIN98_DARKSHADOW);
        draw_rect_clipped(sx + 1, sy + sh - 2, sw - 2, 1, WIN98_SHADOW);
        draw_rect_clipped(sx + sw - 2, sy + 1, 1, sh - 2, WIN98_SHADOW);
    }
    {
        int flag_x = sx + 6 + (menu_open ? 1 : 0);
        int flag_y = sy + (sh - 8) / 2 + (menu_open ? 1 : 0);
        draw_rect_clipped(flag_x, flag_y, 3, 3, pack_rgb(255, 0, 0));
        draw_rect_clipped(flag_x + 4, flag_y, 3, 3, pack_rgb(0, 255, 0));
        draw_rect_clipped(flag_x, flag_y + 4, 3, 3, pack_rgb(0, 0, 255));
        draw_rect_clipped(flag_x + 4, flag_y + 4, 3, 3, pack_rgb(255, 255, 0));
        
        int tx = flag_x + 12;
        int text_shift = menu_open ? 1 : 0;
        draw_string_clipped(tx + text_shift, sy + (sh - th) / 2 + text_shift, "Start", 1, WIN98_TEXT);
    }

    /* 3. Show Desktop Button */
    {
        int sdx, sdy, sdw, sdh;
        tb_showdesk_rect(&sdx, &sdy, &sdw, &sdh);
        draw_rect_clipped(sdx, sdy, sdw, sdh, WIN98_FACE);
        draw_rect_clipped(sdx, sdy, sdw, 1, WIN98_HIGHLIGHT);
        draw_rect_clipped(sdx, sdy, 1, sdh, WIN98_HIGHLIGHT);
        draw_rect_clipped(sdx, sdy + sdh - 1, sdw, 1, WIN98_DARKSHADOW);
        draw_rect_clipped(sdx + sdw - 1, sdy, 1, sdh, WIN98_DARKSHADOW);
        int mon_x = sdx + (sdw - 14) / 2;
        int mon_y = sdy + (sdh - 12) / 2;
        draw_rect_clipped(mon_x, mon_y, 14, 10, WIN98_DARKSHADOW);
        draw_rect_clipped(mon_x + 1, mon_y + 1, 12, 8, WIN98_MENU_HOVER);
        draw_rect_clipped(mon_x + 5, mon_y + 10, 4, 2, WIN98_DARKSHADOW);
        draw_rect_clipped(mon_x + 3, mon_y + 12, 8, 1, WIN98_DARKSHADOW);
    }

    /* 4. Taskbar Tabs */
    for (i = 0; i < L.count; i++) {
        int wid = zorder[i];
        int tx0 = L.x[i], tw = L.w[i];
        int focused = (wid == focused_id);
        int minned = windows[wid].minimized;
        char label[28];
        uint32_t face, hi, lo, sh_col, textcol;
        if (tw <= 0) continue;
        if (tx0 >= L.right) break;
        if (tx0 + tw > L.right) tw = L.right - tx0;
        if (tw <= 2) continue;

        if (focused && !minned) {
            face = WIN98_FACE; hi = WIN98_DARKSHADOW; lo = WIN98_HIGHLIGHT; sh_col = WIN98_SHADOW; textcol = WIN98_TEXT;
        } else {
            face = WIN98_FACE; hi = WIN98_HIGHLIGHT; lo = WIN98_DARKSHADOW; sh_col = WIN98_SHADOW; textcol = minned ? WIN98_SHADOW : WIN98_TEXT;
        }

        draw_rect_clipped(tx0, y0 + 3, tw, TB_TAB_H, face);
        draw_rect_clipped(tx0, y0 + 3, tw, 1, hi);
        draw_rect_clipped(tx0, y0 + 3, 1, TB_TAB_H, hi);
        draw_rect_clipped(tx0, y0 + 3 + TB_TAB_H - 1, tw, 1, lo);
        draw_rect_clipped(tx0 + tw - 1, y0 + 3, 1, TB_TAB_H, lo);
        
        if (!focused || minned) {
            draw_rect_clipped(tx0 + 1, y0 + 4, tw - 2, 1, WIN98_LIGHT);
            draw_rect_clipped(tx0 + 1, y0 + 4, 1, TB_TAB_H - 2, WIN98_LIGHT);
        } else {
            draw_rect_clipped(tx0 + 1, y0 + 4, tw - 2, 1, sh_col);
            draw_rect_clipped(tx0 + 1, y0 + 4, 1, TB_TAB_H - 2, sh_col);
        }

        tb_fit_text(windows[wid].title, tw - TB_TAB_PAD * 2, label, sizeof(label));
        if (label[0]) {
            int lw = font_string_width(label, font_get_default());
            int lx = tx0 + (tw - lw) / 2;
            if (lx < tx0 + TB_TAB_PAD) lx = tx0 + TB_TAB_PAD;
            int text_shift = (focused && !minned) ? 1 : 0;
            draw_string_clipped(lx + text_shift, y0 + 3 + (TB_TAB_H - th) / 2 + text_shift, label, 1, textcol);
        }
    }

    /* 5. System Tray: Speaker / Mute */
    {
        int gx = mx + 3, gy = my + 6;
        int hw_missing = (hal_audio_get_id() == 0);
        uint32_t spk_col = hw_missing ? WIN98_SHADOW : WIN98_TEXT;
        draw_rect_clipped(gx, gy + 2, 4, 4, spk_col);
        draw_rect_clipped(gx + 4, gy, 4, 8, spk_col);
        if (hw_missing) {
            for(int i=0; i<8; i++) {
                draw_pixel_clipped(gx + 1 + i, gy + i, WIN98_MENU_HOVER);
                draw_pixel_clipped(gx + 8 - i, gy + i, WIN98_MENU_HOVER);
            }
        } else if (!taskbar_muted) {
            draw_pixel_clipped(gx + 10, gy + 2, WIN98_TEXT);
            draw_pixel_clipped(gx + 11, gy + 1, WIN98_TEXT);
            draw_pixel_clipped(gx + 12, gy + 0, WIN98_TEXT);
            draw_pixel_clipped(gx + 10, gy + 6, WIN98_TEXT);
            draw_pixel_clipped(gx + 11, gy + 7, WIN98_TEXT);
            draw_pixel_clipped(gx + 12, gy + 8, WIN98_TEXT);
        } else {
            draw_rect_clipped(gx + 9,  gy - 1, 1, 10, pack_rgb(255, 0, 0));
            draw_rect_clipped(gx + 10, gy,     1, 8,  pack_rgb(255, 0, 0));
            draw_rect_clipped(gx + 11, gy + 1, 1, 6,  pack_rgb(255, 0, 0));
        }
    }

    /* 6. System Tray: Indicators (Caps/Num) */
    int ix, iy, iw, ih;
    tb_indicators_rect(&ix, &iy, &iw, &ih);
    draw_rect_clipped(ix, iy, iw, ih, WIN98_FACE);
    draw_rect_clipped(ix, iy, iw, 1, WIN98_SHADOW);
    draw_rect_clipped(ix, iy, 1, ih, WIN98_SHADOW);
    draw_rect_clipped(ix, iy + ih - 1, iw, 1, WIN98_HIGHLIGHT);
    draw_rect_clipped(ix + iw - 1, iy, 1, ih, WIN98_HIGHLIGHT);
    
    extern int kbd_caps_lock(void);
    extern int kbd_num_lock(void);
    int caps = kbd_caps_lock();
    int num = kbd_num_lock();
    int a_x = ix + 4;
    int a_y = iy + (ih - th) / 2;
    if (caps) {
        draw_rect_clipped(a_x - 2, a_y - 1, 10, 12, WIN98_HIGHLIGHT);
        draw_string_clipped(a_x, a_y, "A", 1, WIN98_TEXT);
    } else {
        draw_string_clipped(a_x, a_y, "A", 1, WIN98_SHADOW);
    }
    int n_x = ix + 16;
    int n_y = iy + (ih - th) / 2;
    if (num) {
        draw_rect_clipped(n_x - 2, n_y - 1, 10, 12, WIN98_HIGHLIGHT);
        draw_string_clipped(n_x, n_y, "1", 1, WIN98_TEXT);
    } else {
        draw_string_clipped(n_x, n_y, "1", 1, WIN98_SHADOW);
    }

    /* 7. System Tray: Clock */
    draw_rect_clipped(cx, cy, cw, ch, WIN98_FACE);
    draw_rect_clipped(cx, cy, cw, 1, WIN98_SHADOW);
    draw_rect_clipped(cx, cy, 1, ch, WIN98_SHADOW);
    draw_rect_clipped(cx, cy + ch - 1, cw, 1, WIN98_HIGHLIGHT);
    draw_rect_clipped(cx + cw - 1, cy, 1, ch, WIN98_HIGHLIGHT);
    clock_string(buf);
    {
        int bw = font_string_width(buf, font_get_default());
        draw_string_clipped(cx + (cw - bw) / 2, cy + (ch - th) / 2, buf, 1, WIN98_TEXT);
    }
}

int wm_taskbar_tick(void) {
    int hh, mm, ss, cx, cy, cw, ch;
    rtc_read(&hh, &mm, &ss);
    if (ss == last_sec) return 0;
    last_sec = ss;
    tb_clock_rect(&cx, &cy, &cw, &ch);
    damage_add_rect(cx - 2, cy - 2, cw + 4, ch + 4);
    wm_redraw();
    return 1;
}

int wm_taskbar_at(int x, int y) {
    tb_layout_t L;
    int y0 = FB_HEIGHT - WM_TASKBAR_HEIGHT, i;
    if (y < y0 || zcount <= 0) return -1;
    tb_layout(&L);
    if (x < L.left || x >= L.right) return -1;
    for (i = 0; i < L.count; i++)
        if (x >= L.x[i] && x < L.x[i] + L.w[i]) return zorder[i];
    return -1;
}

int wm_start_click(int x, int y) {
    int sx, sy, sw, sh;
    tb_start_rect(&sx, &sy, &sw, &sh);
    return (x >= sx && x < sx + sw && y >= sy && y < sy + sh);
}

void wm_set_muted(int muted) {
    int mx, my, mw, mh;
    if (taskbar_muted == muted) return;
    taskbar_muted = muted;
    tb_mute_rect(&mx, &my, &mw, &mh);
    damage_add_rect(mx - 1, my, mw + 2, mh);
    wm_redraw();
}

int wm_mute_at(int x, int y) {
    int mx, my, mw, mh;
    tb_mute_rect(&mx, &my, &mw, &mh);
    return (x >= mx && x < mx + mw && y >= my && y < my + mh);
}

int wm_showdesk_at(int x, int y) {
    int bx, by, bw, bh;
    tb_showdesk_rect(&bx, &by, &bw, &bh);
    return (x >= bx && x < bx + bw && y >= by && y < by + bh);
}

/* ==========================================================
 * [9] UI COMPONENTS: MENUS (Start, Context, Popup)
 * ========================================================== */
static void menu_metrics(int *x, int *y, int *w, int *h) {
    const font_t *f = font_get_default();
    int i, wmax = 0, ih = menu_item_h();
    for (i = 0; i < ROOT_MENU_ITEMS; i++) {
        int ww = font_string_width(root_menu[i].label, f);
        if (ww > wmax) wmax = ww;
    }
    *w = wmax + MENU_PAD_X * 2 + 16;
    if (*w < MENU_MIN_W) *w = MENU_MIN_W;
    *h = ROOT_MENU_ITEMS * ih + 6;
    *x = 4;
    *y = FB_HEIGHT - WM_TASKBAR_HEIGHT - *h - 2;
    if (*y < 0) *y = 0;
}

static void submenu_metrics(int *x, int *y, int *w, int *h) {
    const font_t *f = font_get_default();
    int i, wmax = 0, ih = menu_item_h();
    for (i = 0; i < PROGRAMS_MENU_ITEMS; i++) {
        int ww = font_string_width(programs_menu[i].label, f);
        if (ww > wmax) wmax = ww;
    }
    *w = wmax + MENU_PAD_X * 2;
    if (*w < MENU_MIN_W) *w = MENU_MIN_W;
    *h = PROGRAMS_MENU_ITEMS * ih + 6;
    int rx, ry, rw, rh;
    menu_metrics(&rx, &ry, &rw, &rh);
    *x = rx + rw;
    *y = ry;
    if (*x + *w > FB_WIDTH) *x = rx - *w;
    if (*y + *h > FB_HEIGHT - WM_TASKBAR_HEIGHT) *y = FB_HEIGHT - WM_TASKBAR_HEIGHT - *h;
}

static void draw_menu(void) {
    int mx, my, mw, mh, i, ih = menu_item_h(), th = (int)font_get_default()->height;
    menu_metrics(&mx, &my, &mw, &mh);
    
    /* Soft Drop Shadow */
    draw_rect_clipped(mx + 3, my + 3, mw, mh, WIN98_DARKSHADOW);
    
    /* Outer White Border & Inner Grey Face */
    draw_rect_clipped(mx, my, mw, mh, WIN98_HIGHLIGHT);
    draw_rect_clipped(mx + 1, my + 1, mw - 2, mh - 2, WIN98_FACE);
    
    /* 3D Bevels */
    draw_rect_clipped(mx, my, mw, 1, WIN98_HIGHLIGHT);
    draw_rect_clipped(mx, my, 1, mh, WIN98_HIGHLIGHT);
    draw_rect_clipped(mx, my + mh - 1, mw, 1, WIN98_DARKSHADOW);
    draw_rect_clipped(mx + mw - 1, my, 1, mh, WIN98_DARKSHADOW);
    draw_rect_clipped(mx + 1, my + mh - 2, mw - 2, 1, WIN98_SHADOW);
    draw_rect_clipped(mx + mw - 2, my + 1, 1, mh - 2, WIN98_SHADOW);

    for (i = 0; i < ROOT_MENU_ITEMS; i++) {
        int iy = my + 3 + i * ih;
        if (i == menu_hover) {
            draw_rect_clipped(mx + 3, iy, mw - 6, ih, WIN98_MENU_HOVER);
            draw_string_clipped(mx + MENU_PAD_X, iy + (ih - th) / 2, root_menu[i].label, 1, WIN98_HOVER_TEXT);
        } else {
            draw_string_clipped(mx + MENU_PAD_X, iy + (ih - th) / 2, root_menu[i].label, 1, WIN98_TEXT);
        }
        if (root_menu[i].is_submenu) {
            int ax = mx + mw - 16;
            int ay = iy + (ih / 2) - 2;
            uint32_t arrow_col = (i == menu_hover) ? WIN98_HOVER_TEXT : WIN98_TEXT;
            draw_rect_clipped(ax, ay, 1, 5, arrow_col);
            draw_rect_clipped(ax + 1, ay + 1, 1, 3, arrow_col);
            draw_rect_clipped(ax + 2, ay + 2, 1, 1, arrow_col);
        }
    }
    
    if (submenu_open) {
        int sx, sy, sw, sh;
        submenu_metrics(&sx, &sy, &sw, &sh);
        
        draw_rect_clipped(sx + 3, sy + 3, sw, sh, WIN98_DARKSHADOW);
        draw_rect_clipped(sx, sy, sw, sh, WIN98_HIGHLIGHT);
        draw_rect_clipped(sx + 1, sy + 1, sw - 2, sh - 2, WIN98_FACE);
        
        draw_rect_clipped(sx, sy, sw, 1, WIN98_HIGHLIGHT);
        draw_rect_clipped(sx, sy, 1, sh, WIN98_HIGHLIGHT);
        draw_rect_clipped(sx, sy + sh - 1, sw, 1, WIN98_DARKSHADOW);
        draw_rect_clipped(sx + sw - 1, sy, 1, sh, WIN98_DARKSHADOW);
        draw_rect_clipped(sx + 1, sy + sh - 2, sw - 2, 1, WIN98_SHADOW);
        draw_rect_clipped(sx + sw - 2, sy + 1, 1, sh - 2, WIN98_SHADOW);

        for (i = 0; i < PROGRAMS_MENU_ITEMS; i++) {
            int iy = sy + 3 + i * ih;
            if (i == submenu_hover) {
                draw_rect_clipped(sx + 3, iy, sw - 6, ih, WIN98_MENU_HOVER);
                draw_string_clipped(sx + MENU_PAD_X, iy + (ih - th) / 2, programs_menu[i].label, 1, WIN98_HOVER_TEXT);
            } else {
                draw_string_clipped(sx + MENU_PAD_X, iy + (ih - th) / 2, programs_menu[i].label, 1, WIN98_TEXT);
            }
        }
    }
}

int wm_menu_is_open(void) { return menu_open; }

void wm_menu_set_open(int open) {
    int sx, sy, sw, sh;
    if (menu_open == open) return;
    damage_menu_areas();
    menu_open = open;
    menu_hover = -1;
    submenu_open = 0;
    submenu_hover = -1;
    damage_menu_areas();
    tb_start_rect(&sx, &sy, &sw, &sh);
    damage_add_rect(sx - 1, sy - 1, sw + 2, sh + 2);
    wm_redraw();
}

void wm_menu_update_hover(int x, int y) {
    int mx, my, mw, mh, nh = -1, ih = menu_item_h();
    int sx, sy, sw, sh, sh_nh = -1;
    tb_layout_t L;
    int new_id = -1, i, old_id;
    tb_layout(&L);
    if (!menu_open) {
        if (menu_hover != -1 || submenu_open) {
            menu_hover = -1; submenu_open = 0; submenu_hover = -1;
            damage_menu_areas();
        }
    } else {
        menu_metrics(&mx, &my, &mw, &mh);
        int over_root = 0;
        if (x >= mx && x < mx + mw && y >= my + 3 && y < my + 3 + ROOT_MENU_ITEMS * ih) {
            nh = (y - my - 3) / ih;
            if (nh < 0 || nh >= ROOT_MENU_ITEMS) nh = -1;
            else over_root = 1;
        }
        int over_sub = 0;
        if (submenu_open) {
            submenu_metrics(&sx, &sy, &sw, &sh);
            if (x >= sx && x < sx + sw && y >= sy + 3 && y < sy + 3 + PROGRAMS_MENU_ITEMS * ih) {
                sh_nh = (y - sy - 3) / ih;
                if (sh_nh < 0 || sh_nh >= PROGRAMS_MENU_ITEMS) sh_nh = -1;
                else over_sub = 1;
            }
        }
        if (over_root) {
            if (nh != menu_hover) {
                menu_hover = nh;
                if (nh >= 0 && root_menu[nh].is_submenu) { submenu_open = 1; submenu_hover = -1; }
                else { submenu_open = 0; submenu_hover = -1; }
                damage_menu_areas();
            }
        } else if (over_sub) {
            if (sh_nh != submenu_hover) { submenu_hover = sh_nh; damage_menu_areas(); }
        } else {
            if (menu_hover != -1 || submenu_open) {
                menu_hover = -1; submenu_open = 0; submenu_hover = -1;
                damage_menu_areas();
            }
        }
    }
    if (L.count > 0 && y >= FB_HEIGHT - WM_TASKBAR_HEIGHT && x >= L.left && x < L.right) {
        for (i = 0; i < L.count; i++) {
            if (x >= L.x[i] && x < L.x[i] + L.w[i]) { new_id = zorder[i]; break; }
        }
    }
    if (new_id != tb_hover_id) {
        old_id = tb_hover_id; tb_hover_id = new_id;
        tb_damage_tab(&L, old_id); tb_damage_tab(&L, new_id);
    }
}

int wm_menu_click(int x, int y, int *item) {
    int mx, my, mw, mh, i, ih = menu_item_h();
    *item = -1;
    if (!menu_open) return 0;
    if (submenu_open) {
        int sx, sy, sw, sh;
        submenu_metrics(&sx, &sy, &sw, &sh);
        if (x >= sx && x < sx + sw && y >= sy + 3 && y < sy + 3 + PROGRAMS_MENU_ITEMS * ih) {
            i = (y - sy - 3) / ih;
            if (i >= 0 && i < PROGRAMS_MENU_ITEMS) { *item = programs_menu[i].action_id; return 1; }
        }
    }
    menu_metrics(&mx, &my, &mw, &mh);
    if (x >= mx && x < mx + mw && y >= my + 3 && y < my + 3 + ROOT_MENU_ITEMS * ih) {
        i = (y - my - 3) / ih;
        if (i >= 0 && i < ROOT_MENU_ITEMS) {
            if (root_menu[i].is_submenu) return 1;
            *item = root_menu[i].action_id;
            return 1;
        }
    }
    return 0;
}

static void ctx_metrics(int *x, int *y, int *w, int *h) {
    const font_t *f = font_get_default();
    int i, wmax = 0, ih = menu_item_h();
    for (i = 0; i < ctx_count; i++) {
        int ww = font_string_width(ctx_items[i], f);
        if (ww > wmax) wmax = ww;
    }
    *w = wmax + CTX_PAD_X * 2;
    if (*w < CTX_MIN_W) *w = CTX_MIN_W;
    *h = ctx_count * ih + 6;
    *x = ctx_x; *y = ctx_y;
}

static void draw_ctx(void) {
    const theme_t *t = theme_get();
    int x, y, w, h, i, ih = menu_item_h(), th = (int)font_get_default()->height;
    ctx_metrics(&x, &y, &w, &h);
    draw_rect_clipped(x + 2, y + 2, w, h, FB_BLACK);
    draw_rect_clipped(x, y, w, h, t->menu_face);
    draw_rect_clipped(x, y, w, 1, FB_WHITE);
    draw_rect_clipped(x, y, 1, h, FB_WHITE);
    draw_rect_clipped(x, y + h - 1, w, 1, FB_BLACK);
    draw_rect_clipped(x + w - 1, y, 1, h, FB_BLACK);
    for (i = 0; i < ctx_count; i++)
        draw_string_clipped(x + CTX_PAD_X, y + 3 + i * ih + (ih - th) / 2,
                            ctx_items[i], 1, t->menu_text);
}

void wm_ctx_open(int x, int y, const char **items, int count) {
    int i, w, h;
    if (count <= 0 || !items) return;
    if (count > CTX_MAX) count = CTX_MAX;
    ctx_count = count;
    for (i = 0; i < count; i++) strat_strncpy(ctx_items[i], items[i], CTX_COLS);
    ctx_x = x; ctx_y = y;
    ctx_metrics(&x, &y, &w, &h);
    if (x + w > FB_WIDTH) x = FB_WIDTH - w;
    if (y + h > FB_HEIGHT - WM_TASKBAR_HEIGHT) y = FB_HEIGHT - WM_TASKBAR_HEIGHT - h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    ctx_x = x; ctx_y = y; ctx_open = 1;
    damage_add_rect(x - 2, y - 2, w + 6, h + 6);
    wm_redraw();
}

void wm_ctx_close(void) {
    int x, y, w, h;
    if (!ctx_open) return;
    ctx_metrics(&x, &y, &w, &h);
    ctx_open = 0;
    damage_add_rect(x - 2, y - 2, w + 6, h + 6);
    wm_redraw();
}

int wm_ctx_is_open(void) { return ctx_open; }

int wm_ctx_click(int x, int y) {
    int cx, cy, w, h, ih = menu_item_h(), i;
    if (!ctx_open) return -1;
    ctx_metrics(&cx, &cy, &w, &h);
    if (x < cx || x >= cx + w || y < cy + 3 || y >= cy + 3 + ctx_count * ih) return -1;
    i = (y - cy - 3) / ih;
    return (i >= 0 && i < ctx_count) ? i : -1;
}

static void pm_measure(void) {
    const font_t *f = font_get_default();
    int i, wmax = 0, ih = menu_item_h();
    for (i = 0; i < pm_count; i++) {
        int ww = font_string_width(pm_items[i], f);
        if (ww > wmax) wmax = ww;
    }
    pm_w = wmax + PM_PAD_X * 2;
    if (pm_w < PM_MIN_W) pm_w = PM_MIN_W;
    pm_h = pm_count * ih + 6 + ((pm_sep >= 0 && pm_sep < pm_count - 1) ? PM_SEP_H : 0);
}

static int pm_index_at(int mx, int my) {
    int i, iy = pm_y + 3, ih = menu_item_h();
    if (mx < pm_x || mx >= pm_x + pm_w) return -1;
    for (i = 0; i < pm_count; i++) {
        if (my >= iy && my < iy + ih) return i;
        iy += ih;
        if (i == pm_sep) iy += PM_SEP_H;
    }
    return -1;
}

static void draw_popup_menu(void) {
    const theme_t *t = theme_get();
    int i, iy = pm_y + 3, ih = menu_item_h(), th = (int)font_get_default()->height;
    draw_rect_clipped(pm_x + 2, pm_y + 2, pm_w, pm_h, FB_BLACK);
    draw_rect_clipped(pm_x, pm_y, pm_w, pm_h, t->menu_face);
    draw_rect_clipped(pm_x, pm_y, pm_w, 1, FB_WHITE);
    draw_rect_clipped(pm_x, pm_y, 1, pm_h, FB_WHITE);
    draw_rect_clipped(pm_x, pm_y + pm_h - 1, pm_w, 1, FB_BLACK);
    draw_rect_clipped(pm_x + pm_w - 1, pm_y, 1, pm_h, FB_BLACK);
    for (i = 0; i < pm_count; i++) {
        if (i == pm_hover) {
            draw_rect_clipped(pm_x + 2, iy, pm_w - 4, ih, t->menu_hover);
            draw_string_clipped(pm_x + PM_PAD_X, iy + (ih - th) / 2, pm_items[i], 1, t->menu_hover_text);
        } else {
            draw_string_clipped(pm_x + PM_PAD_X, iy + (ih - th) / 2, pm_items[i], 1, t->menu_text);
        }
        iy += ih;
        if (i == pm_sep) {
            draw_rect_clipped(pm_x + 3, iy + 2, pm_w - 6, 1, FB_DARK_GREY);
            iy += PM_SEP_H;
        }
    }
}

void wm_popup_menu_open(int x, int y, const char *const *items, int count,
                        int sep_after, wm_menu_cb_t cb) {
    int i;
    if (count <= 0 || !items) return;
    if (count > PM_MAX_ITEMS) count = PM_MAX_ITEMS;
    pm_count = count; pm_sep = sep_after; pm_cb = cb; pm_hover = -1;
    for (i = 0; i < count; i++) strat_strncpy(pm_items[i], items[i], PM_COLS);
    pm_measure();
    if (x + pm_w > FB_WIDTH) x = FB_WIDTH - pm_w;
    if (y + pm_h > FB_HEIGHT - WM_TASKBAR_HEIGHT) y = FB_HEIGHT - WM_TASKBAR_HEIGHT - pm_h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    pm_x = x; pm_y = y; pm_open = 1;
    damage_add_rect(x - 2, y - 2, pm_w + 6, pm_h + 6);
    wm_redraw();
}

void wm_popup_menu_close(void) {
    if (!pm_open) return;
    damage_add_rect(pm_x - 2, pm_y - 2, pm_w + 6, pm_h + 6);
    pm_open = 0; pm_cb = 0; pm_hover = -1;
    wm_redraw();
}

int wm_popup_menu_is_open(void) { return pm_open; }

void wm_popup_menu_hover(int x, int y) {
    int nh;
    if (!pm_open) return;
    nh = pm_index_at(x, y);
    if (nh != pm_hover) {
        pm_hover = nh;
        damage_add_rect(pm_x, pm_y, pm_w, pm_h);
        wm_redraw();
    }
}

int wm_popup_menu_click(int x, int y) {
    int idx;
    wm_menu_cb_t cb;
    if (!pm_open) return 0;
    idx = pm_index_at(x, y);
    if (idx < 0) { wm_popup_menu_close(); return 1; }
    cb = pm_cb;
    wm_popup_menu_close();
    if (cb) cb(idx);
    return 1;
}

/* ==========================================================
 * [10] UI COMPONENTS: DIALOGS, RUN, HELP, ABOUT
 * ========================================================== */
static void dlg_layout(dlg_layout_t *L) {
    const font_t *f = font_get_default();
    int i, nc = 1, bwsum = 0, tw = 0, titlew, content_w, th, start, cx;
    L->line_h = (int)f->height + 3;
    L->btn_h = BTN_MIN_H;
    L->btn_label[0] = "OK";
    L->btn_label[1] = 0;
    L->btn_label[2] = 0;
    if (dlg_buttons == DLG_BTN_OK_CANCEL) { nc = 2; L->btn_label[1] = "CANCEL"; }
    else if (dlg_buttons == DLG_BTN_YES_NO) { nc = 2; L->btn_label[0] = "YES"; L->btn_label[1] = "NO"; }
    else if (dlg_buttons == DLG_BTN_YES_NO_CANCEL) { 
        nc = 3; 
        L->btn_label[0] = "YES"; 
        L->btn_label[1] = "NO"; 
        L->btn_label[2] = "CANCEL"; 
    }
    L->btn_count = nc;
    for (i = 0; i < nc; i++) {
        int bw, bh;
        button_size(L->btn_label[i], &bw, &bh);
        L->btn_w[i] = bw;
        L->btn_h = bh;
        bwsum += bw;
    }
    bwsum += (nc - 1) * DLG_BTN_GAP;
    L->icon_allow = (dlg_icon != DLG_ICON_NONE) ? (DLG_ICON_W + DLG_ICON_GAP) : 0;
    L->nlines = wrap_text(dlg_msg, DLG_MAX_W - 2 * DLG_PAD - L->icon_allow, L->lines);
    for (i = 0; i < L->nlines; i++) {
        int ww = font_string_width(L->lines[i], f);
        if (ww > tw) tw = ww;
    }
    titlew = font_string_width(dlg_title, f) + 32;
    content_w = tw + L->icon_allow;
    if (bwsum > content_w) content_w = bwsum;
    if (titlew > content_w) content_w = titlew;
    L->w = content_w + 2 * DLG_PAD;
    if (L->w < DLG_MIN_W) L->w = DLG_MIN_W;
    if (L->w > DLG_MAX_W) L->w = DLG_MAX_W;
    if (L->w > FB_WIDTH - 16) L->w = FB_WIDTH - 16;
    th = L->nlines * L->line_h;
    if (dlg_icon != DLG_ICON_NONE && th < DLG_ICON_W) th = DLG_ICON_W;
    L->h = WM_TITLE_HEIGHT + DLG_PAD + th + DLG_PAD + L->btn_h + DLG_PAD;
    if (L->h > FB_HEIGHT - WM_TASKBAR_HEIGHT - 16) L->h = FB_HEIGHT - WM_TASKBAR_HEIGHT - 16;
    L->x = (FB_WIDTH - L->w) / 2;
    L->y = (FB_HEIGHT - L->h) / 2;
    if (L->x < 4) L->x = 4;
    if (L->y < 4) L->y = 4;
    L->icon_x = L->x + DLG_PAD;
    L->icon_y = L->y + WM_TITLE_HEIGHT + DLG_PAD;
    L->text_x = L->icon_x + L->icon_allow;
    L->text_y = L->icon_y + (th - L->nlines * L->line_h) / 2;
    L->btn_y  = L->y + L->h - DLG_PAD - L->btn_h;
    start = L->x + (L->w - bwsum) / 2;
    cx = start;
    for (i = 0; i < nc; i++) { L->btn_x[i] = cx; cx += L->btn_w[i] + DLG_BTN_GAP; }
}

static void draw_dlg_icon(int ix, int iy) {
    if (dlg_icon == DLG_ICON_INFO) {
        draw_rect_clipped(ix, iy, 24, 24, FB_BLUE);
        draw_rect_clipped(ix + 10, iy + 4, 4, 4, FB_WHITE);
        draw_rect_clipped(ix + 10, iy + 10, 4, 10, FB_WHITE);
    } else if (dlg_icon == DLG_ICON_WARN) {
        draw_rect_clipped(ix, iy + 12, 24, 12, FB_YELLOW);
        draw_rect_clipped(ix + 4, iy + 8, 16, 4, FB_YELLOW);
        draw_rect_clipped(ix + 8, iy + 4, 8, 4, FB_YELLOW);
        draw_rect_clipped(ix + 10, iy + 2, 4, 2, FB_YELLOW);
        draw_rect_clipped(ix + 10, iy + 10, 4, 8, FB_BLACK);
        draw_rect_clipped(ix + 10, iy + 20, 4, 4, FB_BLACK);
    } else if (dlg_icon == DLG_ICON_ERR) {
        draw_rect_clipped(ix + 4, iy, 16, 24, FB_RED);
        draw_rect_clipped(ix, iy + 4, 24, 16, FB_RED);
        draw_rect_clipped(ix + 6, iy + 6, 4, 12, FB_WHITE);
        draw_rect_clipped(ix + 14, iy + 6, 4, 12, FB_WHITE);
    } else if (dlg_icon == DLG_ICON_QUESTION) {
        draw_rect_clipped(ix, iy, 24, 24, FB_BLUE);
        draw_rect_clipped(ix + 8, iy + 4, 8, 4, FB_WHITE);
        draw_rect_clipped(ix + 12, iy + 8, 4, 6, FB_WHITE);
        draw_rect_clipped(ix + 8, iy + 14, 4, 4, FB_WHITE);
        draw_rect_clipped(ix + 10, iy + 20, 4, 4, FB_WHITE);
    }
}

static void draw_dialog(void) {
    const theme_t *t = theme_get();
    dlg_layout_t L;
    int i, th = (int)font_get_default()->height;
    dlg_layout(&L);
    draw_rect_clipped(L.x + 3, L.y + 3, L.w, L.h, FB_BLACK);
    draw_rect_clipped(L.x, L.y, L.w, L.h, t->face);
    draw_rect_clipped(L.x, L.y, L.w, WM_TITLE_HEIGHT, t->title_active);
    draw_rect_clipped(L.x, L.y, L.w, 1, FB_WHITE);
    draw_rect_clipped(L.x, L.y, 1, L.h, FB_WHITE);
    draw_rect_clipped(L.x, L.y + L.h - 1, L.w, 1, FB_BLACK);
    draw_rect_clipped(L.x + L.w - 1, L.y, 1, L.h, FB_BLACK);
    draw_string_clipped(L.x + 6, L.y + (WM_TITLE_HEIGHT - th) / 2, dlg_title, 1, t->title_text_active);
    if (dlg_icon != DLG_ICON_NONE) draw_dlg_icon(L.icon_x, L.icon_y);
    for (i = 0; i < L.nlines; i++)
        draw_string_clipped(L.text_x, L.text_y + i * L.line_h, L.lines[i], 1, t->window_text);
    for (i = 0; i < L.btn_count; i++) {
        int bx = L.btn_x[i], bw = L.btn_w[i];
        int tw = font_string_width(L.btn_label[i], font_get_default());
        int tx = bx + (bw - tw) / 2;
        if (tx < bx + 2) tx = bx + 2;
        draw_rect_clipped(bx, L.btn_y, bw, L.btn_h, t->face);
        draw_rect_clipped(bx, L.btn_y, bw, 1, FB_WHITE);
        draw_rect_clipped(bx, L.btn_y, 1, L.btn_h, FB_WHITE);
        draw_rect_clipped(bx, L.btn_y + L.btn_h - 1, bw, 1, FB_BLACK);
        draw_rect_clipped(bx + bw - 1, L.btn_y, 1, L.btn_h, FB_BLACK);
        draw_string_clipped(tx, L.btn_y + (L.btn_h - th) / 2, L.btn_label[i], 1, t->window_text);
    }
}

void wm_popup(const char *title, const char *msg, void (*on_ok)(void)) {
    dlg_layout_t L;
    strat_strncpy(dlg_title, title, sizeof(dlg_title));
    strat_strncpy(dlg_msg, msg, sizeof(dlg_msg));
    dlg_icon = DLG_ICON_NONE; dlg_buttons = DLG_BTN_OK;
    dlg_cb = 0; dlg_on_ok = on_ok; dlg_active = 1;
    if (sfx_handler) sfx_handler(WM_SFX_ERROR);
    dlg_layout(&L);
    damage_add_rect(L.x - 4, L.y - 4, L.w + 8, L.h + 8);
    wm_redraw();
}

void wm_popup_adv(const char *title, const char *msg, wm_dlg_icon_t icon,
                  wm_dlg_buttons_t buttons, wm_dlg_callback_t cb) {
    dlg_layout_t L;
    strat_strncpy(dlg_title, title, sizeof(dlg_title));
    strat_strncpy(dlg_msg, msg, sizeof(dlg_msg));
    dlg_icon = icon; dlg_buttons = buttons;
    dlg_cb = cb; dlg_on_ok = 0; dlg_active = 1;
    if (sfx_handler) sfx_handler(icon == DLG_ICON_ERR ? WM_SFX_ERROR : WM_SFX_OPEN);
    dlg_layout(&L);
    damage_add_rect(L.x - 4, L.y - 4, L.w + 8, L.h + 8);
    wm_redraw();
}

int wm_dialog_active(void) { return dlg_active; }

int wm_dialog_click(int x, int y) {
    dlg_layout_t L;
    int i;
    wm_dlg_result_t res = DLG_RES_OK;
    wm_dlg_callback_t cb;
    void (*old_cb)(void);
    if (!dlg_active) return 0;
    dlg_layout(&L);
    cb = dlg_cb; old_cb = dlg_on_ok;
    for (i = 0; i < L.btn_count; i++) {
        if (x >= L.btn_x[i] && x < L.btn_x[i] + L.btn_w[i] &&
            y >= L.btn_y && y < L.btn_y + L.btn_h) {
            if (dlg_buttons == DLG_BTN_OK) res = DLG_RES_OK;
            else if (dlg_buttons == DLG_BTN_OK_CANCEL) res = (i == 0) ? DLG_RES_OK : DLG_RES_CANCEL;
            else if (dlg_buttons == DLG_BTN_YES_NO) res = (i == 0) ? DLG_RES_YES : DLG_RES_NO;
            else if (dlg_buttons == DLG_BTN_YES_NO_CANCEL) {
                if (i == 0) res = DLG_RES_YES;
                else if (i == 1) res = DLG_RES_NO;
                else res = DLG_RES_CANCEL;
            }
            else res = (i == 0) ? DLG_RES_YES : DLG_RES_NO;
            dlg_active = 0; dlg_cb = 0; dlg_on_ok = 0;
            damage_add_rect(L.x - 4, L.y - 4, L.w + 8, L.h + 8);
            wm_redraw();
            if (cb) cb(res);
            else if (old_cb && res == DLG_RES_OK) old_cb();
            return 1;
        }
    }
    return 1;
}

static void about_layout(panel_t *P) {
    const font_t *f = font_get_default();
    int i, wmax, logo_w, logo_h;
    button_size("OK", &P->btn_w, &P->btn_h);
    P->line_h = (int)f->height + 4;
    logo_w = font_string_width("StratOS", f) * 2;
    logo_h = (int)f->height * 2;
    wmax = logo_w;
    for (i = 0; i < ABOUT_LINES; i++) {
        int ww = font_string_width(about_lines[i], f);
        if (ww > wmax) wmax = ww;
    }
    i = font_string_width(ABOUT_VER, f);
    if (i > wmax) wmax = i;
    P->w = wmax + PANEL_PAD * 2;
    if (P->w < 280) P->w = 280;
    if (P->w > FB_WIDTH - 20) P->w = FB_WIDTH - 20;
    P->h = WM_TITLE_HEIGHT + PANEL_PAD + 68 + logo_h + 8 + P->line_h + ABOUT_LINES * P->line_h + PANEL_PAD + P->btn_h + PANEL_PAD;
    P->x = (FB_WIDTH - P->w) / 2;
    P->y = (FB_HEIGHT - P->h) / 2;
    if (P->y < 4) P->y = 4;
    P->text_y = P->y + WM_TITLE_HEIGHT + PANEL_PAD;
    P->btn_x = P->x + (P->w - P->btn_w) / 2;
    P->btn_y = P->y + P->h - PANEL_PAD - P->btn_h;
    P->field_x = 0; P->field_y = 0; P->field_w = 0; P->field_h = 0;
}

static void draw_about(void) {
    const theme_t *t = theme_get();
    panel_t P;
    const font_t *f = font_get_default();
    int i, lw, y, th = (int)f->height;
    about_layout(&P);
    draw_rect_clipped(P.x + 3, P.y + 3, P.w, P.h, FB_BLACK);
    draw_rect_clipped(P.x, P.y, P.w, P.h, t->face);
    draw_rect_clipped(P.x, P.y, P.w, WM_TITLE_HEIGHT, t->title_active);
    draw_rect_clipped(P.x, P.y, P.w, 1, FB_WHITE);
    draw_rect_clipped(P.x, P.y, 1, P.h, FB_WHITE);
    draw_rect_clipped(P.x, P.y + P.h - 1, P.w, 1, FB_BLACK);
    draw_rect_clipped(P.x + P.w - 1, P.y, 1, P.h, FB_BLACK);
    draw_string_clipped(P.x + 6, P.y + (WM_TITLE_HEIGHT - th) / 2,  "About ", 1, t->title_text_active);
    
    /* === DRAW THE CLOSE 'X' BOX === */
    int cx = P.x + P.w - WM_CLOSE_SIZE - 3;
    int cy = P.y + 2;
    draw_rect_clipped(cx, cy, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->face);
    draw_outline_clipped(cx, cy, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->dark_shadow);
    for (int i = 0; i < WM_CLOSE_SIZE - 4; i++) {
        draw_pixel_clipped(cx + 2 + i, cy + 2 + i, FB_BLACK);
        draw_pixel_clipped(cx + 2 + i, cy + WM_CLOSE_SIZE - 3 - i, FB_BLACK);
    }

    /* === RENDER THE BANNER === */
    about_draw_banner(P.x + (P.w - BANNER_W) / 2, P.y + WM_TITLE_HEIGHT + 8);

    /* Shift text down by 68 pixels to make room for the banner */
    lw = font_string_width( "StratOS ", f) * 2;
    draw_string_clipped(P.x + (P.w - lw) / 2, P.text_y + 68,  "StratOS ", 2, t->title_active);
    y = P.text_y + (int)f->height * 2 + 8 + 68;
    draw_string_clipped(P.x + PANEL_PAD, y, ABOUT_VER, 1, t->window_text);
    y += P.line_h;
    for (i = 0; i < ABOUT_LINES; i++) {
        uint8_t col = t->window_text;
        if (i == 0 || i == 2) col = t->shadow;           
        else if (i >= 4) col = FB_BLUE;                   
        if (about_lines[i][0] != '\0') {                 
            draw_string_clipped(P.x + PANEL_PAD, y, about_lines[i], 1, col);
        }
        y += P.line_h;
    }
    draw_rect_clipped(P.btn_x, P.btn_y, P.btn_w, P.btn_h, t->face);
    draw_rect_clipped(P.btn_x, P.btn_y, P.btn_w, 1, FB_WHITE);
    draw_rect_clipped(P.btn_x, P.btn_y, 1, P.btn_h, FB_WHITE);
    draw_rect_clipped(P.btn_x, P.btn_y + P.btn_h - 1, P.btn_w, 1, FB_BLACK);
    draw_rect_clipped(P.btn_x + P.btn_w - 1, P.btn_y, 1, P.btn_h, FB_BLACK);
    lw = font_string_width("OK", f);
    draw_string_clipped(P.btn_x + (P.btn_w - lw) / 2, P.btn_y + (P.btn_h - th) / 2, "OK", 1, t->window_text);
}

void wm_about_open(void) {
    panel_t P;
    about_open = 1; about_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

void wm_about_close(void) {
    panel_t P;
    if (!about_open) return;
    about_open = 0; about_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

int wm_about_is_open(void) { return about_open; }

int wm_about_ok_at(int x, int y) {
    panel_t P;
    about_layout(&P);
    return (x >= P.btn_x && x < P.btn_x + P.btn_w && y >= P.btn_y && y < P.btn_y + P.btn_h);
}
int wm_about_close_at(int x, int y) {
    panel_t P;
    about_layout(&P);
    int cx = P.x + P.w - WM_CLOSE_SIZE - 3;
    int cy = P.y + 2;
    return (x >= cx && x < cx + WM_CLOSE_SIZE && y >= cy && y < cy + WM_CLOSE_SIZE);
}
int wm_about_closebox_at(int x, int y) {
    panel_t P;
    about_layout(&P);
    /* The close box is at the top-right of the panel, matching standard WM_CLOSE_SIZE */
    int cx = P.x + P.w - WM_CLOSE_SIZE - 3;
    int cy = P.y + 2;
    return (x >= cx && x < cx + WM_CLOSE_SIZE && y >= cy && y < cy + WM_CLOSE_SIZE);
}

static void help_layout(panel_t *P) {
    const font_t *f = font_get_default();
    int i, wmax = 0;
    P->line_h = (int)f->height + 5;
    for (i = 0; i < HELP_LINES; i++) {
        int ww = font_string_width(help_lines[i], f);
        if (ww > wmax) wmax = ww;
    }
    P->w = wmax + PANEL_PAD * 2;
    if (P->w < 300) P->w = 300;
    if (P->w > FB_WIDTH - 20) P->w = FB_WIDTH - 20;
    P->h = WM_TITLE_HEIGHT + PANEL_PAD + HELP_LINES * P->line_h + PANEL_PAD;
    P->x = (FB_WIDTH - P->w) / 2;
    P->y = (FB_HEIGHT - P->h) / 2;
    if (P->y < 4) P->y = 4;
    P->text_y = P->y + WM_TITLE_HEIGHT + PANEL_PAD;
    P->btn_w = 0; P->btn_h = 0; P->btn_x = 0; P->btn_y = 0;
    P->field_x = 0; P->field_y = 0; P->field_w = 0; P->field_h = 0;
}

static void draw_help(void) {
    const theme_t *t = theme_get();
    panel_t P;
    int i, th = (int)font_get_default()->height;
    help_layout(&P);
    draw_rect_clipped(P.x + 3, P.y + 3, P.w, P.h, FB_BLACK);
    draw_rect_clipped(P.x, P.y, P.w, P.h, t->face);
    draw_rect_clipped(P.x, P.y, P.w, WM_TITLE_HEIGHT, t->title_active);
    draw_rect_clipped(P.x, P.y, P.w, 1, FB_WHITE);
    draw_rect_clipped(P.x, P.y, 1, P.h, FB_WHITE);
    draw_rect_clipped(P.x, P.y + P.h - 1, P.w, 1, FB_BLACK);
    draw_rect_clipped(P.x + P.w - 1, P.y, 1, P.h, FB_BLACK);
    draw_string_clipped(P.x + 6, P.y + (WM_TITLE_HEIGHT - th) / 2, "KEYBOARD & MOUSE", 1, t->title_text_active);
    for (i = 0; i < HELP_LINES; i++)
        draw_string_clipped(P.x + PANEL_PAD, P.text_y + i * P.line_h, help_lines[i], 1,
                            (i >= 9) ? t->shadow : t->window_text);
}

void wm_help_open(void) {
    panel_t P;
    help_open = 1; help_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

void wm_help_close(void) {
    panel_t P;
    if (!help_open) return;
    help_open = 0; help_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

int wm_help_is_open(void) { return help_open; }

static void run_layout(panel_t *P) {
    const font_t *f = font_get_default();
    button_size("OK", &P->btn_w, &P->btn_h);
    if (P->btn_w < 75) P->btn_w = 75;
    if (P->btn_h < 22) P->btn_h = 22;
    P->line_h = (int)f->height + 4;
    P->w = 380;
    P->h = 160;
    if (P->w > FB_WIDTH - 20) P->w = FB_WIDTH - 20;
    P->x = (FB_WIDTH - P->w) / 2;
    P->y = (FB_HEIGHT - P->h) / 2 - 20; 
   P->drop_w = 20;
    P->drop_h = 22;
    P->field_x = P->x + 70;
    P->field_y = P->y + 70;
    P->field_w = P->w - 82 - P->drop_w - 4; /* Shrink field to make room for button */
    P->field_h = 22;
    P->drop_x = P->field_x + P->field_w + 2;
    P->drop_y = P->field_y;
    P->btn_y = P->y + P->h - 12 - P->btn_h;
    P->btn_x = P->x + P->w - 12 - P->btn_w; 
    P->text_y = P->field_y;
}

static void draw_run(void) {
    const theme_t *t = theme_get();
    panel_t P;
    const font_t *f = font_get_default();
    int th = (int)f->height, tl, lw;
    int cancel_x, cancel_w;
    const char *label = "Open:";
    run_layout(&P);
    cancel_w = P.btn_w;
    cancel_x = P.btn_x - 8 - cancel_w;
    if (run_title[0] == 'S') label = "File name:";
    else if (run_title[0] == 'N' || run_title[0] == 'R') label = "Name:";
    draw_rect_clipped(P.x + 3, P.y + 3, P.w, P.h, FB_BLACK);
    draw_rect_clipped(P.x, P.y, P.w, P.h, t->face);
    draw_rect_clipped(P.x, P.y, P.w, WM_TITLE_HEIGHT, t->title_active);
    draw_rect_clipped(P.x, P.y, P.w, 1, FB_WHITE);
    draw_rect_clipped(P.x, P.y, 1, P.h, FB_WHITE);
    draw_rect_clipped(P.x, P.y + P.h - 1, P.w, 1, FB_BLACK);
    draw_rect_clipped(P.x + P.w - 1, P.y, 1, P.h, FB_BLACK);
    draw_string_clipped(P.x + 6, P.y + (WM_TITLE_HEIGHT - th) / 2, run_title, 1, t->title_text_active);
    int cx = P.x + P.w - WM_CLOSE_SIZE - 3;
    int cy = P.y + 2;
    draw_rect_clipped(cx, cy, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->face);
    draw_outline_clipped(cx, cy, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->dark_shadow);
    for (int i = 0; i < WM_CLOSE_SIZE - 4; i++) {
        draw_pixel_clipped(cx + 2 + i, cy + 2 + i, FB_BLACK);
        draw_pixel_clipped(cx + 2 + i, cy + WM_CLOSE_SIZE - 3 - i, FB_BLACK);
    }
    int ix = P.x + 12;
    int iy = P.y + WM_TITLE_HEIGHT + 12;
    draw_rect_clipped(ix + 4, iy, 20, 28, FB_WHITE);
    draw_outline_clipped(ix + 4, iy, 20, 28, FB_BLACK);
    draw_rect_clipped(ix + 4, iy, 12, 4, FB_BLUE); 
    draw_rect_clipped(ix + 8, iy + 8, 12, 2, FB_DARK_GREY);
    draw_rect_clipped(ix + 8, iy + 12, 12, 2, FB_DARK_GREY);
    draw_rect_clipped(ix + 8, iy + 16, 8, 2, FB_DARK_GREY);
    draw_string_clipped(ix + 36, iy + 4, "Type the name of a program, folder,", 1, t->window_text);
    draw_string_clipped(ix + 36, iy + 4 + th + 2, "document, or resource, and StratOS", 1, t->window_text);
    draw_string_clipped(ix + 36, iy + 4 + (th + 2)*2, "will open it for you.", 1, t->window_text);
    int label_y = P.field_y + (P.field_h - th) / 2;
    draw_string_clipped(P.x + 12, label_y, label, 1, t->window_text);
    draw_rect_clipped(P.field_x - 2, P.field_y - 2, P.field_w + 4, P.field_h + 4, t->dark_shadow);
    draw_rect_clipped(P.field_x - 1, P.field_y - 1, P.field_w + 2, P.field_h + 2, t->shadow);
    draw_rect_clipped(P.field_x, P.field_y, P.field_w, P.field_h, FB_WHITE);
    draw_rect_clipped(P.field_x, P.field_y + P.field_h - 1, P.field_w, 1, FB_WHITE);
    draw_rect_clipped(P.field_x + P.field_w - 1, P.field_y, 1, P.field_h, FB_WHITE);
    draw_string_clipped(P.field_x + 4, P.field_y + (P.field_h - th) / 2, run_text, 1, FB_BLACK);
    tl = font_string_width(run_text, f);
    if (tl + 10 < P.field_w)
        draw_string_clipped(P.field_x + 4 + tl, P.field_y + (P.field_h - th) / 2, "_", 1, FB_BLACK);
        /* === DROPDOWN BUTTON === */
    draw_rect_clipped(P.drop_x, P.drop_y, P.drop_w, P.drop_h, t->face);
    draw_rect_clipped(P.drop_x, P.drop_y, P.drop_w, 1, FB_WHITE);
    draw_rect_clipped(P.drop_x, P.drop_y, 1, P.drop_h, FB_WHITE);
    draw_rect_clipped(P.drop_x, P.drop_y + P.drop_h - 1, P.drop_w, 1, FB_BLACK);
    draw_rect_clipped(P.drop_x + P.drop_w - 1, P.drop_y, 1, P.drop_h, FB_BLACK);
    /* Down Arrow Glyph */
    int ax = P.drop_x + P.drop_w / 2 - 3;
    int ay = P.drop_y + P.drop_h / 2 - 1;
    draw_rect_clipped(ax, ay, 7, 1, FB_BLACK);
    draw_rect_clipped(ax + 1, ay + 1, 5, 1, FB_BLACK);
    draw_rect_clipped(ax + 2, ay + 2, 3, 1, FB_BLACK);
    draw_pixel_clipped(ax + 3, ay + 3, FB_BLACK);
    draw_outline_clipped(P.btn_x - 1, P.btn_y - 1, P.btn_w + 2, P.btn_h + 2, FB_BLACK);
    draw_rect_clipped(P.btn_x, P.btn_y, P.btn_w, P.btn_h, t->face);
    draw_rect_clipped(P.btn_x, P.btn_y, P.btn_w, 1, FB_WHITE);
    draw_rect_clipped(P.btn_x, P.btn_y, 1, P.btn_h, FB_WHITE);
    draw_rect_clipped(P.btn_x, P.btn_y + P.btn_h - 1, P.btn_w, 1, FB_BLACK);
    draw_rect_clipped(P.btn_x + P.btn_w - 1, P.btn_y, 1, P.btn_h, FB_BLACK);
    lw = font_string_width("OK", f);
    draw_string_clipped(P.btn_x + (P.btn_w - lw) / 2, P.btn_y + (P.btn_h - th) / 2, "OK", 1, t->window_text);
    draw_rect_clipped(cancel_x, P.btn_y, cancel_w, P.btn_h, t->face);
    draw_rect_clipped(cancel_x, P.btn_y, cancel_w, 1, FB_WHITE);
    draw_rect_clipped(cancel_x, P.btn_y, 1, P.btn_h, FB_WHITE);
    draw_rect_clipped(cancel_x, P.btn_y + P.btn_h - 1, cancel_w, 1, FB_BLACK);
    draw_rect_clipped(cancel_x + cancel_w - 1, P.btn_y, 1, P.btn_h, FB_BLACK);
    lw = font_string_width("Cancel", f);
    draw_string_clipped(cancel_x + (cancel_w - lw) / 2, P.btn_y + (P.btn_h - th) / 2, "Cancel", 1, t->window_text);
}

void wm_run_open(const char *title, const char *initial) {
    panel_t P;
    strat_strncpy(run_title, title, sizeof(run_title));
    strat_strncpy(run_text, initial, sizeof(run_text));
    run_open = 1; run_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

void wm_run_close(void) {
    panel_t P;
    if (!run_open) return;
    run_open = 0; run_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

int wm_run_is_open(void) { return run_open; }

void wm_run_set_text(const char *s) {
    panel_t P;
    strat_strncpy(run_text, s, sizeof(run_text));
    run_layout(&P);
    damage_add_rect(P.x - 4, P.y - 4, P.w + 8, P.h + 8); wm_redraw();
}

int wm_run_ok_at(int x, int y) {
    panel_t P;
    run_layout(&P);
    return (x >= P.btn_x && x < P.btn_x + P.btn_w && y >= P.btn_y && y < P.btn_y + P.btn_h);
}

int wm_run_cancel_at(int x, int y) {
    panel_t P;
    run_layout(&P);
    int cancel_x = P.btn_x - 8 - P.btn_w;
    return (x >= cancel_x && x < cancel_x + P.btn_w && y >= P.btn_y && y < P.btn_y + P.btn_h);
}

int wm_run_close_at(int x, int y) {
    panel_t P;
    run_layout(&P);
    int cx = P.x + P.w - WM_CLOSE_SIZE - 3;
    int cy = P.y + 2;
    return (x >= cx && x < cx + WM_CLOSE_SIZE && y >= cy && y < cy + WM_CLOSE_SIZE);
}

int wm_run_dropdown_at(int x, int y) {
    panel_t P;
    run_layout(&P);
    return (x >= P.drop_x && x < P.drop_x + P.drop_w && y >= P.drop_y && y < P.drop_y + P.drop_h);
}

/* ==========================================================
 * [11] UI COMPONENTS: WIDGETS (Alloc, Draw, Input)
 * ========================================================== */
static void draw_widget(int wid) {
    const wm_widget_t *g = &widgets[wid];
    const wm_window_t *w = &windows[g->win];
    const theme_t *t = theme_get();
    int ax, ay, th = (int)font_get_default()->height;
    widget_rect(g, w, &ax, &ay);
    if (g->kind == WM_KIND_CHECKBOX) {
        static const int chk[8][2] = { {2,6},{3,7},{4,8},{5,7},{6,6},{7,5},{8,4},{9,3} };
        int i, by = ay + (g->h - 12) / 2;
        draw_rect_clipped(ax, by, 12, 12, FB_WHITE);
        draw_outline_clipped(ax, by, 12, 12, FB_BLACK);
        if (g->checked) for (i = 0; i < 8; i++) draw_pixel_clipped(ax + chk[i][0], by + chk[i][1], FB_BLACK);
        draw_string_clipped(ax + 16, ay + (g->h - th) / 2, g->label, 1, t->window_text);
    } else if (g->kind == WM_KIND_RADIO) {
        int by = ay + (g->h - 12) / 2;
        draw_rect_clipped(ax + 2, by, 8, 12, FB_WHITE);
        draw_outline_clipped(ax + 2, by, 8, 12, FB_BLACK);
        if (g->checked) draw_rect_clipped(ax + 4, by + 3, 4, 6, FB_BLACK);
        draw_string_clipped(ax + 16, ay + (g->h - th) / 2, g->label, 1, t->window_text);
    } else if (g->kind == WM_KIND_SLIDER) {
        int tx = ax, ty = ay + (g->h - 12) / 2;
        draw_rect_clipped(ax, ay + g->h / 2 - 2, g->w, 4, t->shadow);
        if (g->vmax > 0) tx = ax + (g->value * (g->w - 8)) / g->vmax;
        draw_rect_clipped(tx, ty, 8, 12, t->face);
        draw_rect_clipped(tx, ty, 8, 1, FB_WHITE);
        draw_rect_clipped(tx, ty, 1, 12, FB_WHITE);
        draw_rect_clipped(tx, ty + 11, 8, 1, FB_BLACK);
        draw_rect_clipped(tx + 7, ty, 1, 12, FB_BLACK);
    } else if (g->kind == WM_KIND_VSCROLL) {
        int track_h = g->h, thumb_h, thumb_y;
        draw_rect_clipped(ax, ay, g->w, g->h, t->shadow);
        if (g->vmax > 0) {
            thumb_h = (track_h * 100) / (g->vmax + 100);
            if (thumb_h < 16) thumb_h = 16;
            if (thumb_h > track_h) thumb_h = track_h;
            thumb_y = ay + ((track_h - thumb_h) * g->value) / g->vmax;
        } else { thumb_h = track_h; thumb_y = ay; }
        draw_rect_clipped(ax, thumb_y, g->w, thumb_h, t->face);
        draw_rect_clipped(ax, thumb_y, g->w, 1, FB_WHITE);
        draw_rect_clipped(ax, thumb_y, 1, thumb_h, FB_WHITE);
        draw_rect_clipped(ax + g->w - 1, thumb_y, 1, thumb_h, FB_BLACK);
        draw_rect_clipped(ax, thumb_y + thumb_h - 1, g->w, 1, FB_BLACK);
    } else if (g->kind == WM_KIND_HSCROLL) {
        int track_w = g->w, thumb_w, thumb_x;
        draw_rect_clipped(ax, ay, g->w, g->h, t->shadow);
        if (g->vmax > 0) {
            thumb_w = (track_w * 100) / (g->vmax + 100);
            if (thumb_w < 16) thumb_w = 16;
            if (thumb_w > track_w) thumb_w = track_w;
            thumb_x = ax + ((track_w - thumb_w) * g->value) / g->vmax;
        } else { thumb_w = track_w; thumb_x = ax; }
        draw_rect_clipped(thumb_x, ay, thumb_w, g->h, t->face);
        draw_rect_clipped(thumb_x, ay, thumb_w, 1, FB_WHITE);
        draw_rect_clipped(thumb_x, ay, 1, g->h, FB_WHITE);
        draw_rect_clipped(thumb_x + thumb_w - 1, ay, 1, g->h, FB_BLACK);
        draw_rect_clipped(thumb_x, ay + g->h - 1, thumb_w, 1, FB_BLACK);
    } else if (g->kind == WM_KIND_LISTBOX) {
        int row_h = (int)font_get_default()->height + 3;
        int vis = (g->h - 4) / row_h, row;
        int track_y = ay + 1, track_h = g->h - 2, thumb_h, thumb_y;
        if (vis < 1) vis = 1;
        draw_rect_clipped(ax, ay, g->w, g->h, FB_WHITE);
        draw_outline_clipped(ax, ay, g->w, g->h, FB_BLACK);
        for (row = 0; row < vis; row++) {
            int idx = g->top + row;
            if (idx >= g->count) break;
            if (idx == g->sel) {
                draw_rect_clipped(ax + 1, ay + 2 + row * row_h, g->w - 10, row_h, t->menu_hover);
                draw_string_clipped(ax + 3, ay + 2 + row * row_h + (row_h - th) / 2, g->items[idx], 1, t->menu_hover_text);
            } else {
                draw_string_clipped(ax + 3, ay + 2 + row * row_h + (row_h - th) / 2, g->items[idx], 1, FB_BLACK);
            }
        }
        draw_rect_clipped(ax + g->w - 8, track_y, 7, track_h, t->shadow);
        if (g->count > vis) {
            thumb_h = track_h * vis / g->count;
            if (thumb_h < 12) thumb_h = 12;
            if (thumb_h > track_h) thumb_h = track_h;
            thumb_y = track_y + (track_h - thumb_h) * g->top / (g->count - vis);
        } else { thumb_h = track_h; thumb_y = track_y; }
        draw_rect_clipped(ax + g->w - 8, thumb_y, 7, thumb_h, t->face);
        draw_rect_clipped(ax + g->w - 8, thumb_y, 7, 1, FB_WHITE);
        draw_rect_clipped(ax + g->w - 8, thumb_y + thumb_h - 1, 7, 1, FB_BLACK);
    }
}

static void list_scroll_to(wm_widget_t *g, int y, int ay) {
    int row_h = (int)font_get_default()->height + 3;
    int vis = (g->h - 4) / row_h, track_y = ay + 1, track_h = g->h - 2, thumb_h, top;
    if (vis < 1) vis = 1;
    if (g->count <= vis) { g->top = 0; return; }
    thumb_h = track_h * vis / g->count;
    if (thumb_h < 12) thumb_h = 12;
    if (thumb_h > track_h) thumb_h = track_h;
    if (track_h == thumb_h) { g->top = 0; return; }
    top = (y - track_y - thumb_h / 2) * (g->count - vis) / (track_h - thumb_h);
    if (top < 0) top = 0;
    if (top > g->count - vis) top = g->count - vis;
    g->top = top;
}

static int widget_alloc(int win, int kind, int x, int y, int w, int h,
                        int anchor, wm_widget_fn handler) {
    int id = -1, i;
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return -1;
    for (i = 0; i < WM_MAX_WIDGETS; i++) if (!widgets[i].used) { id = i; break; }
    if (id < 0) return -1;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    widgets[id].used = 1; widgets[id].win = win; widgets[id].kind = kind;
    widgets[id].x = x; widgets[id].y = y; widgets[id].w = w; widgets[id].h = h;
    widgets[id].anchor = anchor; widgets[id].checked = 0; widgets[id].value = 0;
    widgets[id].vmax = 0; widgets[id].group = 0; widgets[id].count = 0;
    widgets[id].sel = -1; widgets[id].top = 0; widgets[id].label[0] = 0;
    widgets[id].handler = handler;
    for (i = 0; i < WM_LIST_MAX; i++) widgets[id].items[i][0] = 0;
    damage_add_window(&windows[win]);
    wm_redraw();
    return id;
}

int wm_add_checkbox(int win, int x, int y, const char *label, int anchor, wm_widget_fn handler) {
    int id = widget_alloc(win, WM_KIND_CHECKBOX, x, y,
                          16 + wm_text_width(label) + 4, check_row_h(), anchor, handler);
    if (id >= 0) strat_strncpy(widgets[id].label, label, 24);
    return id;
}

int wm_add_radio(int win, int x, int y, int group, const char *label, int anchor, wm_widget_fn handler) {
    int id = widget_alloc(win, WM_KIND_RADIO, x, y,
                          16 + wm_text_width(label) + 4, check_row_h(), anchor, handler);
    if (id >= 0) { widgets[id].group = group; strat_strncpy(widgets[id].label, label, 24); }
    return id;
}

int wm_add_slider(int win, int x, int y, int w, int vmax, int anchor, wm_widget_fn handler) {
    int id;
    if (w <= 0) w = 96;
    id = widget_alloc(win, WM_KIND_SLIDER, x, y, w, slider_row_h(), anchor, handler);
    if (id >= 0) widgets[id].vmax = vmax;
    return id;
}

int wm_add_listbox(int win, int x, int y, int w, int h, int anchor, wm_widget_fn handler) {
    if (w <= 0) w = 128;
    if (h <= 0) h = 8 * ((int)font_get_default()->height + 3) + 4;
    return widget_alloc(win, WM_KIND_LISTBOX, x, y, w, h, anchor, handler);
}

int wm_add_vscroll(int win, int x, int y, int h, int vmax, int anchor, wm_widget_fn handler) {
    int id;
    if (h <= 0) h = 96;
    id = widget_alloc(win, WM_KIND_VSCROLL, x, y, 16, h, anchor, handler);
    if (id >= 0) widgets[id].vmax = vmax;
    return id;
}

int wm_add_hscroll(int win, int x, int y, int w, int vmax, int anchor, wm_widget_fn handler) {
    int id;
    if (w <= 0) w = 96;
    id = widget_alloc(win, WM_KIND_HSCROLL, x, y, w, 16, anchor, handler);
    if (id >= 0) widgets[id].vmax = vmax;
    return id;
}

void wm_listbox_set(int wid, int index, const char *text) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return;
    if (index < 0 || index >= WM_LIST_MAX) return;
    strat_strncpy(widgets[wid].items[index], text, 24);
}

void wm_listbox_set_count(int wid, int count) {
    int row_h, vis;
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return;
    if (count < 0) count = 0;
    if (count > WM_LIST_MAX) count = WM_LIST_MAX;
    widgets[wid].count = count;
    if (widgets[wid].sel >= count) widgets[wid].sel = -1;
    row_h = (int)font_get_default()->height + 3;
    vis = (widgets[wid].h - 4) / row_h;
    if (vis < 1) vis = 1;
    if (widgets[wid].top > count - vis) widgets[wid].top = count - vis;
    if (widgets[wid].top < 0) widgets[wid].top = 0;
    damage_add_window(&windows[widgets[wid].win]);
    wm_redraw();
}

int wm_listbox_sel(int wid) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return -1;
    return widgets[wid].sel;
}

int wm_widget_checked(int wid) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return 0;
    return widgets[wid].checked;
}

int wm_widget_value(int wid) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return 0;
    return widgets[wid].value;
}

void wm_widget_set_value(int wid, int v) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return;
    if (v < 0) v = 0;
    if (widgets[wid].vmax > 0 && v > widgets[wid].vmax) v = widgets[wid].vmax;
    widgets[wid].value = v;
    damage_add_window(&windows[widgets[wid].win]);
    wm_redraw();
}

void wm_widget_set_checked(int wid, int v) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return;
    widgets[wid].checked = v ? 1 : 0;
    damage_add_window(&windows[widgets[wid].win]);
    wm_redraw();
}

void wm_widget_set_rect(int wid, int x, int y, int w, int h) {
    if (wid < 0 || wid >= WM_MAX_WIDGETS || !widgets[wid].used) return;
    widgets[wid].x = x;
    widgets[wid].y = y;
    widgets[wid].w = w;
    widgets[wid].h = h;
    /* The caller (wm_resize) will handle the redraw, so we don't need to trigger one here */
}

int wm_widget_press(int x, int y) {
    int z_idx, i;
    for (z_idx = zcount - 1; z_idx >= 0; z_idx--) {
        int wid = zorder[z_idx];
        const wm_window_t *w = &windows[wid];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        for (i = 0; i < WM_MAX_WIDGETS; i++) {
            wm_widget_t *g = &widgets[i];
            int ax, ay, v;
            if (!g->used || g->win != wid) continue;
            widget_rect(g, w, &ax, &ay);
            if (x < ax || x >= ax + g->w || y < ay || y >= ay + g->h) continue;
            wm_focus(wid); 
            if (g->kind == WM_KIND_CHECKBOX) {
                g->checked = !g->checked;
                damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
                if (g->handler) g->handler(i, g->checked); return 1;
            }
            if (g->kind == WM_KIND_RADIO) {
                int j;
                for (j = 0; j < WM_MAX_WIDGETS; j++)
                    if (widgets[j].used && widgets[j].win == g->win && widgets[j].kind == WM_KIND_RADIO && widgets[j].group == g->group) widgets[j].checked = 0;
                g->checked = 1; damage_add_window(w); wm_redraw();
                if (g->handler) g->handler(i, 1); return 1;
            }
            if (g->kind == WM_KIND_SLIDER) {
                v = (g->w > 8) ? ((x - ax - 4) * g->vmax) / (g->w - 8) : 0;
                if (v < 0) v = 0; if (v > g->vmax) v = g->vmax;
                g->value = v; drag_widget = i; drag_mode = 0;
                damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
                if (g->handler) g->handler(i, g->value); return 1;
            }
            if (g->kind == WM_KIND_VSCROLL) {
                v = (g->h > 16) ? ((y - ay - 8) * g->vmax) / (g->h - 16) : 0;
                if (v < 0) v = 0; if (v > g->vmax) v = g->vmax;
                g->value = v; drag_widget = i; drag_mode = 2;
                damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
                if (g->handler) g->handler(i, g->value); return 1;
            }
            if (g->kind == WM_KIND_HSCROLL) {
                v = (g->w > 16) ? ((x - ax - 8) * g->vmax) / (g->w - 16) : 0;
                if (v < 0) v = 0; if (v > g->vmax) v = g->vmax;
                g->value = v; drag_widget = i; drag_mode = 3;
                damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
                if (g->handler) g->handler(i, g->value); return 1;
            }
            if (g->kind == WM_KIND_LISTBOX) {
                if (x >= ax + g->w - 9) {
                    drag_widget = i; drag_mode = 1; list_scroll_to(g, y, ay);
                    damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
                } else {
                    int row_h = (int)font_get_default()->height + 3;
                    int vis = (g->h - 4) / row_h, row;
                    if (vis < 1) vis = 1;
                    row = (y - ay - 2) / row_h;
                    if (row >= 0 && row < vis) {
                        int idx = g->top + row;
                        if (idx < g->count) { g->sel = idx; damage_add_rect(ax, ay, g->w, g->h); wm_redraw(); if (g->handler) g->handler(i, idx); }
                    }
                }
                return 1;
            }
        }
        return 0; /* EXORCISM */
    }
    return 0;
}

void wm_widget_move(int x, int y) {
    wm_widget_t *g;
    int ax, ay, v;
    if (drag_widget < 0) return;
    g = &widgets[drag_widget];
    if (!g->used) { drag_widget = -1; return; }
    widget_rect(g, &windows[g->win], &ax, &ay);
    if (drag_mode == 0) {
        v = (g->w > 8) ? ((x - ax - 4) * g->vmax) / (g->w - 8) : 0;
        if (v < 0) v = 0; if (v > g->vmax) v = g->vmax;
        if (v == g->value) return;
        g->value = v; damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
        if (g->handler) g->handler(drag_widget, g->value);
    } else if (drag_mode == 1) {
        int old = g->top;
        list_scroll_to(g, y, ay);
        if (g->top != old) { damage_add_rect(ax, ay, g->w, g->h); wm_redraw(); }
    } else if (drag_mode == 2) {
        v = (g->h > 16) ? ((y - ay - 8) * g->vmax) / (g->h - 16) : 0;
        if (v < 0) v = 0; if (v > g->vmax) v = g->vmax;
        if (v == g->value) return;
        g->value = v; damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
        if (g->handler) g->handler(drag_widget, g->value);
    } else if (drag_mode == 3) {
        v = (g->w > 16) ? ((x - ax - 8) * g->vmax) / (g->w - 16) : 0;
        if (v < 0) v = 0; if (v > g->vmax) v = g->vmax;
        if (v == g->value) return;
        g->value = v; damage_add_rect(ax, ay, g->w, g->h); wm_redraw();
        if (g->handler) g->handler(drag_widget, g->value);
    }
}

void wm_widget_release(void) { drag_widget = -1; }

/* ==========================================================
 * [12] THE COMPOSITOR (Drawing Windows & Redraw Loop)
 * ========================================================== */
static void draw_button(int bid) {
    const wm_button_t *b = &buttons[bid];
    const wm_window_t *w = &windows[b->win];
    const theme_t *t = theme_get();
    int ax, ay, pressed = (bid == pressed_btn);
    int tw, th = (int)font_get_default()->height, tx, ty;
    uint8_t face = pressed ? t->btn_pressed : t->face;
    uint8_t hi   = pressed ? t->dark_shadow : t->highlight;
    uint8_t lo   = pressed ? t->highlight   : t->dark_shadow;
    uint8_t sh   = pressed ? t->shadow      : t->shadow;
    button_rect(b, w, &ax, &ay);
    draw_rect_clipped(ax, ay, b->w, b->h, face);
    draw_rect_clipped(ax, ay, b->w, 1, hi);
    draw_rect_clipped(ax, ay, 1, b->h, hi);
    draw_rect_clipped(ax, ay + b->h - 1, b->w, 1, lo);
    draw_rect_clipped(ax + b->w - 1, ay, 1, b->h, lo);
    if (!pressed) {
        draw_rect_clipped(ax + 1, ay + 1, b->w - 2, 1, t->face);
        draw_rect_clipped(ax + 1, ay + 1, 1, b->h - 2, t->face);
        draw_rect_clipped(ax + 1, ay + b->h - 2, b->w - 2, 1, sh);
        draw_rect_clipped(ax + b->w - 2, ay + 1, 1, b->h - 2, sh);
    }
    tw = font_string_width(b->label, font_get_default());
    tx = ax + (b->w - tw) / 2 + (pressed ? 1 : 0);
    if (tx < ax + 2) tx = ax + 2;
    ty = ay + (b->h - th) / 2 + (pressed ? 1 : 0);
    draw_string_clipped(tx, ty, b->label, 1, t->window_text);
}

static void draw_caption_boxes(const wm_window_t *w, int focused) {
    const theme_t *t = theme_get();
    uint8_t face = focused ? t->title_text_active : t->title_text_inactive;
    uint8_t glyph = (t->face == FB_BLACK || t->face == FB_DARK_GREY || t->face == FB_BLUE) ? FB_WHITE : FB_BLACK;
    int mx, my, cx, cy, i;
    minbox_rect(w, &mx, &my);
    draw_rect_clipped(mx, my, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->face);
    draw_outline_clipped(mx, my, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->dark_shadow);
    draw_rect_clipped(mx + 2, my + 6, 6, 2, glyph);
    maxbox_rect(w, &mx, &my);
    draw_rect_clipped(mx, my, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->face);
    draw_outline_clipped(mx, my, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->dark_shadow);
    draw_outline_clipped(mx + 2, my + 2, 6, 6, glyph);
    if (w->snapped) draw_rect_clipped(mx + 2, my + 3, 6, 1, glyph);
    closebox_rect(w, &cx, &cy);
    draw_rect_clipped(cx, cy, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->face);
    draw_outline_clipped(cx, cy, WM_CLOSE_SIZE, WM_CLOSE_SIZE, t->dark_shadow);
    for (i = 0; i < WM_CLOSE_SIZE - 4; i++) {
        draw_pixel_clipped(cx + 2 + i, cy + 2 + i, glyph);
        draw_pixel_clipped(cx + 2 + i, cy + WM_CLOSE_SIZE - 3 - i, glyph);
    }
}

static void draw_window(int id) {
    const wm_window_t *w = &windows[id];
    const theme_t *t = theme_get();
    int focused = (id == focused_id), i, cx, cy, cw, ch, d, k;
    uint32_t bartext = focused ? t->title_text_active : t->title_text_inactive;
    uint32_t border  = focused ? t->highlight      : t->shadow;
    client_rect_of(w, &cx, &cy, &cw, &ch);
    clip_active = 1;
    clip_x0 = w->x; clip_y0 = w->y;
    clip_x1 = w->x + w->w; clip_y1 = w->y + w->h;
    draw_rect_clipped(w->x, w->y, w->w, w->h, t->face);
    
    /* ==========================================
     * WIN98 ACTIVE TITLE BAR GRADIENT
     * Interpolates from Dark Blue (0,0,128) to Light Blue (16,132,208)
     * ========================================== */
    if (focused) {
        int width = w->w;
        for (int i = 0; i < width; i++) {
            int t_val = (width > 1) ? i : 0;
            int denom = (width > 1) ? width - 1 : 1;
            uint8_t r = (uint8_t)((16 * t_val) / denom);
            uint8_t g = (uint8_t)((132 * t_val) / denom);
            uint8_t b = (uint8_t)(128 + (80 * t_val) / denom);
            draw_rect_clipped(w->x + i, w->y, 1, WM_TITLE_HEIGHT, pack_rgb(r, g, b));
        }
    } else {
        draw_rect_clipped(w->x, w->y, w->w, WM_TITLE_HEIGHT, t->title_inactive);
    }
    wm_draw_ssfn_string(w->x + 6, w->y + 3, w->title, t->dark_shadow);
    wm_draw_ssfn_string(w->x + 5, w->y + 2, w->title, bartext);
    draw_rect_clipped(w->x, w->y + WM_TITLE_HEIGHT, w->w, 1, border);
    draw_outline_clipped(w->x, w->y, w->w, w->h, border);
    draw_caption_boxes(w, focused);
    if (content_handlers[id] && cw > 0 && ch > 0) {
        clip_x0 = cx; clip_y0 = cy;
        clip_x1 = cx + cw; clip_y1 = cy + ch;
        content_handlers[id](id, cx, cy, cw, ch);
    }
    clip_x0 = w->x; clip_y0 = w->y;
    clip_x1 = w->x + w->w; clip_y1 = w->y + w->h;
    for (i = 0; i < WM_MAX_BUTTONS; i++)
        if (buttons[i].used && buttons[i].win == id) draw_button(i);
    for (i = 0; i < WM_MAX_WIDGETS; i++)
        if (widgets[i].used && widgets[i].win == id) draw_widget(i);
    for (d = 3; d <= 9; d += 3)
        for (k = 0; k <= d; k++)
            draw_pixel_clipped(w->x + w->w - 2 - k, w->y + w->h - 2 - (d - k), t->shadow);
    clip_active = 0;
}

static void draw_tooltip(void) {
    if (!tooltip_active || tooltip_target < 0) return;
    
    int tw = wm_text_width(tooltip_text) + 8;
    int th = 16;
    int tx = tooltip_x;
    int ty = tooltip_y;
    
    /* Authentic Win9x Pale Yellow (#FFFFE1) packed as 24-bit RGB */
    uint32_t bg_col = pack_rgb(255, 255, 225); 
    
    draw_rect_clipped(tx, ty, tw, th, bg_col);
    draw_outline_clipped(tx, ty, tw, th, FB_BLACK);
    draw_string_clipped(tx + 4, ty + 4, tooltip_text, 1, FB_BLACK);
}

void wm_tooltip_update(int x, int y, uint32_t current_ms) {
    g_mouse_x = x;
    g_mouse_y = y;
    /* Hide tooltips instantly if any overlay or menu is open */
    if (menu_open || ctx_open || pm_open || dlg_active || run_open || about_open || help_open) {
        if (tooltip_active) {
            tooltip_active = 0;
            damage_add_rect(tooltip_x - 2, tooltip_y - 2, wm_text_width(tooltip_text) + 12, 20);
            wm_redraw();
        }
        return;
    }

    int new_target = -1;
    char new_text[64] = {0};

    /* 1. Check Start Button */
    int sx, sy, sw, sh;
    tb_start_rect(&sx, &sy, &sw, &sh);
    if (x >= sx && x < sx + sw && y >= sy && y < sy + sh) {
        new_target = 0;
        strat_strncpy(new_text, "Click here to begin.", sizeof(new_text));
    }

    /* 2. Check Clock */
    int cx, cy, cw, ch;
    tb_clock_rect(&cx, &cy, &cw, &ch);
    if (x >= cx && x < cx + cw && y >= cy && y < cy + ch) {
        new_target = 1;
        strat_strncpy(new_text, "System Clock", sizeof(new_text));
    }

    /* 3. Check Taskbar Tabs */
    tb_layout_t L;
    tb_layout(&L);
    int y0 = FB_HEIGHT - WM_TASKBAR_HEIGHT;
    if (y >= y0 && x >= L.left && x < L.right) {
        for (int i = 0; i < L.count; i++) {
            if (x >= L.x[i] && x < L.x[i] + L.w[i]) {
                new_target = 2 + zorder[i]; 
                strat_strncpy(new_text, windows[zorder[i]].title, sizeof(new_text));
                break;
            }
        }
    }

    /* State Machine */
    if (new_target != tooltip_target) {
        tooltip_target = new_target;
        tooltip_hover_start_ms = current_ms;
        if (tooltip_active) {
            tooltip_active = 0;
            damage_add_rect(tooltip_x - 2, tooltip_y - 2, wm_text_width(tooltip_text) + 12, 20);
            wm_redraw();
        }
        if (new_target >= 0) {
            strat_strncpy(tooltip_text, new_text, sizeof(new_text));
        }
    } else if (new_target >= 0 && !tooltip_active) {
        if (current_ms - tooltip_hover_start_ms >= TOOLTIP_DELAY_MS) {
            tooltip_active = 1;
            tooltip_x = x + 16;
            tooltip_y = y + 16;
            
            int tw = wm_text_width(tooltip_text) + 8;
            /* Keep tooltip on screen */
            if (tooltip_x + tw > FB_WIDTH) tooltip_x = FB_WIDTH - tw - 2;
            if (tooltip_y + 18 > FB_HEIGHT) tooltip_y = y - 20; 
            
            damage_add_rect(tooltip_x - 2, tooltip_y - 2, tw + 4, 20);
            wm_redraw();
        }
    }
}

extern int wallpaper_is_active(void);
extern void wallpaper_blit(int x, int y, int w, int h);
extern const char* audio_get_hw_name(void);

void wm_redraw(void) {
    int i, dx, dy, dw, dh;
    if (!dmg_active || in_redraw) return;
    in_redraw = 1;
    dx = dmg_x0; dy = dmg_y0; dw = dmg_x1 - dmg_x0; dh = dmg_y1 - dmg_y0;
    if (dx < 0) { dw += dx; dx = 0; }
    if (dy < 0) { dh += dy; dy = 0; }
    if (dx + dw > FB_WIDTH)  dw = FB_WIDTH - dx;
    if (dy + dh > FB_HEIGHT) dh = FB_HEIGHT - dy;
    if (dw <= 0 || dh <= 0) { damage_reset(); in_redraw = 0; return; }
    mouse_hide();
    if (wallpaper_is_active()) wallpaper_blit(dx, dy, dw, dh);
    else fb_draw_rect(dx, dy, dw, dh, desktop_color);
    if (dmg_y1 > FB_HEIGHT - 48) {
        if (watermark_on) canvas_draw_watermark();
        paint_taskbar_clipped();
    }
    paint_icons_clipped();
    draw_rubberband();
    for (i = 0; i < zcount; i++) {
        if (windows[zorder[i]].minimized) continue;
        draw_window(zorder[i]);
    }
    /* 1. Draw Modal Dialogs (Base Overlay Layer) */
    if (dlg_active) draw_dialog();
    if(balloon_active) draw_balloon();
    if (run_open)   draw_run();
    if (about_open) draw_about();
    if (help_open)  draw_help();
    
    /* 2. Draw Menus & Popups LAST (Topmost Overlay Layer) */
    if (menu_open)  draw_menu();
    if (ctx_open)   draw_ctx();
    if (pm_open)    draw_popup_menu();
    /* Draw the Ghost Outline (if actively dragging/resizing) */
    if (ghost_active) {
        draw_outline_clipped(ghost_x, ghost_y, ghost_w, ghost_h, FB_BLACK);
        if (ghost_w > 2 && ghost_h > 2) {
            draw_outline_clipped(ghost_x + 1, ghost_y + 1, ghost_w - 2, ghost_h - 2, FB_WHITE);
        }
    }
    draw_tooltip();
    if (g_wm_busy) {
        wm_draw_hourglass(g_mouse_x, g_mouse_y);
    } else {
        mouse_show();
    }
    fb_flush_rect(dx, dy, dw, dh);
    if (dmg_y1 > FB_HEIGHT - 48) fb_flush_rect(0, FB_HEIGHT - 48, FB_WIDTH, 48);
    damage_reset();
    in_redraw = 0;
}

void wm_repaint_all(void) { damage_whole_screen(); wm_redraw(); }

/* ==========================================================
 * [13] INPUT ROUTING & EVENT BUS
 * ========================================================== */
int wm_mouse_press(int x, int y) {
    int i, j;
    for (i = zcount - 1; i >= 0; i--) {
        int wid = zorder[i];
        const wm_window_t *w = &windows[wid];
        if (w->minimized) continue;
        if (x < w->x || x >= w->x + w->w || y < w->y || y >= w->y + w->h) continue; /* OCCLUSION */
        for (j = 0; j < WM_MAX_BUTTONS; j++) {
            int ax, ay;
            if (!buttons[j].used || buttons[j].win != wid) continue;
            button_rect(&buttons[j], w, &ax, &ay);
            if (x >= ax && x < ax + buttons[j].w && y >= ay && y < ay + buttons[j].h) {
                wm_focus(wid);
                if (sfx_handler) sfx_handler(WM_SFX_CLICK);
                pressed_btn = j;
                damage_add_rect(ax, ay, buttons[j].w, buttons[j].h);
                wm_redraw();
                if (button_handler) button_handler(j);
                return j;
            }
        }
        return -1; /* EXORCISM */
    }
    return -1;
}

void wm_mouse_release(void) {
    if (pressed_btn >= 0) {
        int j = pressed_btn;
        const wm_button_t *b = &buttons[j];
        const wm_window_t *w = &windows[b->win];
        int ax, ay;
        pressed_btn = -1;
        button_rect(b, w, &ax, &ay);
        damage_add_rect(ax, ay, b->w, b->h);
        wm_redraw();
    }
}

void wm_send_input(int win, int ev, int x, int y) {
    int cx, cy, cw, ch;
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    if (!input_handlers[win]) return;
    client_rect_of(&windows[win], &cx, &cy, &cw, &ch);
    input_handlers[win](win, ev, x - cx, y - cy);
}

void wm_damage_body(int win, int x, int y, int w, int h) {
    int cx, cy, cw, ch;
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    client_rect_of(&windows[win], &cx, &cy, &cw, &ch);
    damage_add_rect(cx + x, cy + y, w, h);
    wm_redraw();
}

wm_bus_event_t wm_bus_dispatch_down(int x, int y) {
    wm_bus_event_t ev;
    ev.action = WM_BUS_NONE;
    ev.target_win = -1;
    ev.target_id = -1;
    if (wm_mute_at(x, y)) { ev.action = WM_BUS_MUTE_BUTTON; return ev; }
    if (wm_start_click(x, y)) { ev.action = WM_BUS_START_MENU; return ev; }
    int tab = wm_taskbar_at(x, y);
    if (tab >= 0) {
        wm_focus(tab);
        ev.action = WM_BUS_TASKBAR_TAB;
        ev.target_win = tab;
        return ev;
    }
    int top_win = wm_window_at(x, y);
    if (top_win >= 0) {
        ev.target_win = top_win;
        int was_focused = (top_win == focused_id);
        if (wm_closebox_at(x, y) == top_win) { ev.action = WM_BUS_CLOSE_BOX; return ev; }
        if (wm_minbox_at(x, y) == top_win)   { ev.action = WM_BUS_MIN_BOX; return ev; }
        if (wm_maxbox_at(x, y) == top_win)   { ev.action = WM_BUS_MAX_BOX; return ev; }
        if (wm_resize_at(x, y) == top_win)   { ev.action = WM_BUS_RESIZE_DRAG; return ev; }
        if (wm_titlebar_at(x, y) == top_win) {
            if (!was_focused) { wm_focus(top_win); ev.action = WM_BUS_FOCUS_ONLY; }
            else { ev.action = WM_BUS_TITLEBAR_DRAG; }
            return ev;
        }
        int btn = wm_mouse_press(x, y);
        if (btn >= 0) {
            int win = buttons[btn].win;
            int was_focused = (win == focused_id);
            wm_focus(win); 
            if (was_focused) {
                if (sfx_handler) sfx_handler(WM_SFX_CLICK);
                pressed_btn = btn;
                int ax, ay;
                button_rect(&buttons[btn], &windows[win], &ax, &ay);
                damage_add_rect(ax, ay, buttons[btn].w, buttons[btn].h);
                wm_redraw();
                if (button_handler) button_handler(btn);
            }
            ev.action = WM_BUS_WM_BUTTON;
            ev.target_win = win;
            ev.target_id = btn;
            return ev;
        }
    }
    int icon = wm_icon_at(x, y);
    if (icon >= 0) { ev.action = WM_BUS_DESKTOP_ICON; ev.target_id = icon; return ev; }
    ev.action = WM_BUS_DESKTOP_EMPTY;
    return ev;
}

wm_bus_event_t wm_bus_dispatch_right(int x, int y) {
    wm_bus_event_t ev;
    ev.action = WM_BUS_NONE;
    ev.target_win = -1;
    ev.target_id = -1;
    int t = wm_titlebar_at(x, y);
    if (t >= 0) { wm_focus(t); ev.action = WM_BUS_TITLEBAR_CTX; ev.target_win = t; return ev; }
    int bd = wm_body_at(x, y);
    if (bd >= 0) { ev.action = WM_BUS_BODY_CTX; ev.target_win = bd; return ev; }
    ev.action = WM_BUS_DESKTOP_CTX;
    return ev;
}

/* ==========================================================
 * [14] WINDOW LIFECYCLE & MANAGEMENT API
 * ========================================================== */
int wm_create_window(const char *title, int x, int y, int w, int h) {
    int id = -1, i, prev_focus;
    if (zcount >= WM_MAX_WINDOWS) return -1;
    for (i = 0; i < WM_MAX_WINDOWS; i++) if (!windows[i].used) { id = i; break; }
    if (id < 0) return -1;
    if (w < WM_MIN_W) w = WM_MIN_W;
    if (h < WM_MIN_H) h = WM_MIN_H;
    if (w > FB_WIDTH) w = FB_WIDTH;
    if (h > FB_HEIGHT - WM_TASKBAR_HEIGHT) h = FB_HEIGHT - WM_TASKBAR_HEIGHT;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + w > FB_WIDTH) x = FB_WIDTH - w;
    if (y > FB_HEIGHT - WM_TASKBAR_HEIGHT - WM_TITLE_HEIGHT)
        y = FB_HEIGHT - WM_TASKBAR_HEIGHT - WM_TITLE_HEIGHT;
    windows[id].used = 1; windows[id].minimized = 0; windows[id].snapped = 0;
    windows[id].chrome_top = 0; windows[id].chrome_bottom = 0;
    windows[id].min_w = 0; windows[id].min_h = 0;
    win_cursor[id] = MOUSE_ARROW;
    strat_strncpy(windows[id].title, title, 24);
    prev_focus = focused_id;
    zorder[zcount++] = id;
    focused_id = id;
    tb_hover_id = -1;
    damage_focus_pair(prev_focus, id);
    damage_taskbar();
    
    /* ANIMATION REMOVED: Instant Snap */
    windows[id].x = x; windows[id].y = y;
    windows[id].w = w; windows[id].h = h;
    
    damage_add_window(&windows[id]);
    wm_redraw();
    if (sfx_handler) sfx_handler(WM_SFX_OPEN);
    return id;
}

void wm_close(int id) {
    int i, pos = -1, prev_focus;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    
    /* ANIMATION REMOVED: Instant Close */
    
    if (close_handlers[id]) close_handlers[id]();
    if (!windows[id].used) return;
    damage_add_window(&windows[id]);
    windows[id].used = 0; windows[id].minimized = 0; windows[id].snapped = 0;
    windows[id].chrome_top = 0; windows[id].chrome_bottom = 0;
    windows[id].min_w = 0; windows[id].min_h = 0;
    content_handlers[id] = 0; input_handlers[id] = 0; close_handlers[id] = 0;
    for (i = 0; i < WM_MAX_BUTTONS; i++) if (buttons[i].used && buttons[i].win == id) buttons[i].used = 0;
    for (i = 0; i < WM_MAX_WIDGETS; i++) if (widgets[i].used && widgets[i].win == id) widgets[i].used = 0;
    if (drag_widget >= 0 && widgets[drag_widget].win == id) drag_widget = -1;
    if (pressed_btn >= 0 && buttons[pressed_btn].win == id) pressed_btn = -1;
    if (tb_hover_id == id) tb_hover_id = -1;
    for (i = 0; i < zcount; i++) if (zorder[i] == id) { pos = i; break; }
    if (pos >= 0) { for (i = pos; i < zcount - 1; i++) zorder[i] = zorder[i + 1]; zcount--; }
    if (focused_id == id) {
        prev_focus = focused_id;
        focused_id = -1;
        for (i = zcount - 1; i >= 0; i--)
            if (!windows[zorder[i]].minimized) { focused_id = zorder[i]; break; }
        damage_focus_pair(prev_focus, focused_id);
    }
    damage_taskbar();
    if (sfx_handler) sfx_handler(WM_SFX_CLOSE);
    wm_redraw();
}

int wm_add_button_anchor(int win, int x, int y, int w, int h, const char *label, int anchor) {
    int id = -1, i, mw, mh;
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return -1;
    for (i = 0; i < WM_MAX_BUTTONS; i++) if (!buttons[i].used) { id = i; break; }
    if (id < 0) return -1;
    button_size(label, &mw, &mh);
    if (w <= 0) w = mw;
    if (h <= 0) h = mh;
    buttons[id].used = 1; buttons[id].win = win;
    buttons[id].x = x; buttons[id].y = y; buttons[id].w = w; buttons[id].h = h;
    buttons[id].anchor = anchor;
    strat_strncpy(buttons[id].label, label, 24);
    damage_add_window(&windows[win]);
    wm_redraw();
    return id;
}

int wm_add_button(int win, int x, int y, int w, int h, const char *label) {
    return wm_add_button_anchor(win, x, y, w, h, label, WM_ANCHOR_TL);
}

void wm_set_button_handler(void (*handler)(int)) { button_handler = handler; }
void wm_set_sfx_handler(void (*fn)(int)) { sfx_handler = fn; }

void wm_set_close_handler(int win, wm_close_cb_t cb) {
    if (win >= 0 && win < WM_MAX_WINDOWS) close_handlers[win] = cb;
}

void wm_set_content_handler(int win, wm_content_fn paint) {
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    content_handlers[win] = paint;
    damage_add_window(&windows[win]);
    wm_redraw();
}

void wm_set_input_handler(int win, wm_input_fn fn) {
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    input_handlers[win] = fn;
}

void wm_touch(int win) {
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    damage_add_window(&windows[win]);
    wm_redraw();
}

void wm_minimize(int id) {
    int i, prev_focus;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    if (windows[id].minimized) return;
    damage_add_window(&windows[id]);
    windows[id].minimized = 1;
    if (focused_id == id) {
        prev_focus = focused_id;
        focused_id = -1;
        for (i = zcount - 1; i >= 0; i--)
            if (!windows[zorder[i]].minimized) { focused_id = zorder[i]; break; }
        damage_focus_pair(prev_focus, focused_id);
    }
    damage_taskbar();
    wm_redraw();
}

int wm_minimize_all(int *ids, int max) {
    int i, n = 0;
    for (i = 0; i < zcount && n < max; i++) if (!windows[zorder[i]].minimized) ids[n++] = zorder[i];
    for (i = 0; i < n; i++) wm_minimize(ids[i]);
    return n;
}

void wm_restore_all(const int *ids, int n) { int i; for (i = 0; i < n; i++) wm_focus(ids[i]); }

void wm_focus(int id) {
    int i, pos = -1, prev_focus;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    if (windows[id].minimized) { windows[id].minimized = 0; damage_add_window(&windows[id]); }
    if (id == focused_id && zcount > 0 && zorder[zcount - 1] == id) {
        damage_taskbar(); wm_redraw(); return;
    }
    for (i = 0; i < zcount; i++) if (zorder[i] == id) { pos = i; break; }
    if (pos < 0) return;
    prev_focus = focused_id;
    for (i = pos; i < zcount; i++) damage_add_window(&windows[zorder[i]]);
    for (i = pos; i < zcount - 1; i++) zorder[i] = zorder[i + 1];
    zorder[zcount - 1] = id;
    focused_id = id;
    damage_focus_pair(prev_focus, id);
    damage_taskbar();
    wm_redraw();
}

void wm_cycle_focus(void) {
    int i, pos = -1, steps;
    if (zcount <= 1) return;
    for (i = 0; i < zcount; i++) if (zorder[i] == focused_id) { pos = i; break; }
    for (steps = 1; steps <= zcount; steps++) {
        int idx = ((pos < 0 ? zcount - 1 : pos) + steps) % zcount;
        if (!windows[zorder[idx]].minimized) { wm_focus(zorder[idx]); return; }
    }
}

int wm_get_focused(void) { return focused_id; }

void wm_move(int id, int x, int y) {
    wm_window_t *w;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    w = &windows[id];
    if (w->x == x && w->y == y) return;
    damage_add_window(w);
    if (x < -(w->w) + 20) x = -(w->w) + 20;
    if (x > FB_WIDTH - 20) x = FB_WIDTH - 20;
    if (y < 0) y = 0;
    if (y > FB_HEIGHT - WM_TITLE_HEIGHT - WM_TASKBAR_HEIGHT)
        y = FB_HEIGHT - WM_TITLE_HEIGHT - WM_TASKBAR_HEIGHT;
    w->x = x; w->y = y;
    damage_add_window(w);
    wm_redraw();
}

void wm_resize(int id, int w, int h) {
    wm_window_t *win;
    int mw, mh;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    win = &windows[id];
    mw = win->min_w > 0 ? win->min_w : WM_MIN_W;
    mh = win->min_h > 0 ? win->min_h : WM_MIN_H;
    if (w < mw) w = mw;
    if (h < mh) h = mh;
    if (w > FB_WIDTH - win->x) w = FB_WIDTH - win->x;
    if (h > FB_HEIGHT - WM_TASKBAR_HEIGHT - win->y) h = FB_HEIGHT - WM_TASKBAR_HEIGHT - win->y;
    if (w == win->w && h == win->h) return;
    damage_add_window(win);
    win->w = w; win->h = h;
    damage_add_window(win);
    /* ==========================================
     * LIVE REFLOW: Notify the applet of the new client dimensions
     * ========================================== */
    if (input_handlers[id]) {
        int cx, cy, cw, ch;
        client_rect_of(win, &cx, &cy, &cw, &ch);
        input_handlers[id](id, WM_EV_RESIZE, cw, ch);
    }
    wm_redraw();
}

void wm_get_pos(int id, int *x, int *y) {
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    if (x) *x = windows[id].x;
    if (y) *y = windows[id].y;
}

void wm_get_size(int id, int *w, int *h) {
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    if (w) *w = windows[id].w;
    if (h) *h = windows[id].h;
}

void wm_set_desktop_color(uint8_t c) {
    desktop_color = c;
    damage_add_rect(0, 0, FB_WIDTH, FB_HEIGHT);
    wm_redraw();
}

void wm_set_watermark(int on) {
    watermark_on = on;
    damage_add_rect(0, FB_HEIGHT - 64, FB_WIDTH, 64);
    wm_redraw();
}

int wm_count_alive(void) {
    int i, n = 0;
    for (i = 0; i < zcount; i++) if (!windows[zorder[i]].minimized) n++;
    return n;
}

int wm_get_session(wm_session_win_t *out, int max) {
    int count = 0;
    for (int i = 0; i < zcount && count < max; i++) {
        int id = zorder[i];
        if (!windows[id].used) continue;
        strat_strncpy(out[count].title, windows[id].title, 24);
        out[count].x = (int16_t)windows[id].x;
        out[count].y = (int16_t)windows[id].y;
        out[count].w = (int16_t)windows[id].w;
        out[count].h = (int16_t)windows[id].h;
        out[count].minimized = windows[id].minimized ? 1 : 0;
        count++;
    }
    return count;
}

/* ==========================================
 * TASK MANAGER API: Expose internal Z-Order
 * ========================================== */
int wm_get_window_list(int *ids, char titles[][24], int max) {
    int count = 0;
    for (int i = 0; i < zcount && count < max; i++) {
        int id = zorder[i];
        /* Only report active, non-minimized windows */
        if (windows[id].used && !windows[id].minimized) {
            ids[count] = id;
            strat_strncpy(titles[count], windows[id].title, 24);
            count++;
        }
    }
    return count;
}

void wm_get_focused_title(char *buf, int max) {
    if (max <= 0) return;
    if (focused_id < 0 || !windows[focused_id].used) { buf[0] = 0; return; }
    strat_strncpy(buf, windows[focused_id].title, max);
}

int wm_is_snapped(int id) {
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return 0;
    return windows[id].snapped;
}

int wm_is_minimized(int id) {
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return 0;
    return windows[id].minimized;
}

int wm_window_alive(int id) {
    return (id >= 0 && id < WM_MAX_WINDOWS && windows[id].used);
}

void wm_snap(int id, int mode) {
    wm_window_t *w;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    w = &windows[id];
    if (!w->snapped) {
        w->sx = w->x; w->sy = w->y; w->sw = w->w; w->sh = w->h; w->snapped = 1;
    }
    damage_add_window(w);
    if (mode == 0)      { w->x = 0; w->y = 0; w->w = FB_WIDTH / 2; w->h = FB_HEIGHT - WM_TASKBAR_HEIGHT; }
    else if (mode == 1) { w->x = FB_WIDTH / 2; w->y = 0; w->w = FB_WIDTH - FB_WIDTH / 2; w->h = FB_HEIGHT - WM_TASKBAR_HEIGHT; }
    else                { w->x = 0; w->y = 0; w->w = FB_WIDTH; w->h = FB_HEIGHT - WM_TASKBAR_HEIGHT; }
    damage_add_window(w);
    wm_redraw();
}

void wm_restore_geom(int id) {
    wm_window_t *w;
    if (id < 0 || id >= WM_MAX_WINDOWS || !windows[id].used) return;
    w = &windows[id];
    if (!w->snapped) return;
    damage_add_window(w);
    w->x = w->sx; w->y = w->sy; w->w = w->sw; w->h = w->sh; w->snapped = 0;
    damage_add_window(w);
    wm_redraw();
}

void wm_tile(void) {
    int vis = 0, i, k = 0, cols = 1, rows, cw, ch;
    for (i = 0; i < zcount; i++) if (!windows[zorder[i]].minimized) vis++;
    if (vis == 0) return;
    while (cols * cols < vis) cols++;
    rows = (vis + cols - 1) / cols;
    cw = FB_WIDTH / cols;
    ch = (FB_HEIGHT - WM_TASKBAR_HEIGHT) / rows;
    for (i = 0; i < zcount; i++) {
        wm_window_t *w = &windows[zorder[i]];
        int c, r;
        if (w->minimized) continue;
        damage_add_window(w);
        c = k % cols; r = k / cols;
        w->x = c * cw; w->y = r * ch; w->w = cw; w->h = ch; w->snapped = 0;
        damage_add_window(w);
        k++;
    }
    wm_redraw();
}

void wm_cascade(void) {
    int i, k = 0;
    for (i = 0; i < zcount; i++) {
        wm_window_t *w = &windows[zorder[i]];
        if (w->minimized) continue;
        damage_add_window(w);
        w->x = 8 + k * 24; w->y = 8 + k * 16;
        w->w = 300; w->h = 200; w->snapped = 0;
        if (w->x + w->w > FB_WIDTH) w->x = FB_WIDTH - w->w;
        if (w->y + w->h > FB_HEIGHT - WM_TASKBAR_HEIGHT) w->y = FB_HEIGHT - WM_TASKBAR_HEIGHT - w->h;
        if (w->x < 0) w->x = 0;
        if (w->y < 0) w->y = 0;
        damage_add_window(w);
        k++;
    }
    wm_redraw();
}

void wm_set_chrome(int win, int top_h, int bottom_h) {
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    if (top_h < 0) top_h = 0;
    if (bottom_h < 0) bottom_h = 0;
    windows[win].chrome_top = top_h;
    windows[win].chrome_bottom = bottom_h;
    damage_add_window(&windows[win]);
    wm_redraw();
}

void wm_set_min_size(int win, int min_w, int min_h) {
    if (win < 0 || win >= WM_MAX_WINDOWS || !windows[win].used) return;
    windows[win].min_w = min_w;
    windows[win].min_h = min_h;
}

/* ==========================================================
 * [15] INITIALIZATION
 * ========================================================== */
/* ==========================================
 * BALLOON NOTIFICATION DRAW & LOGIC
 * ========================================== */
static void draw_balloon(void) {
    int x = balloon_x, y = balloon_y, w = balloon_w, h = balloon_h;
    int tail_x = x + w - 24;
    int tail_y = y + h;
    
    /* 1. Draw the Tail (Pointing down to the system tray) */
    draw_rect_clipped(tail_x + 2, tail_y, 6, 1, FB_BLACK);
    draw_rect_clipped(tail_x + 3, tail_y + 1, 4, 1, FB_BLACK);
    draw_rect_clipped(tail_x + 4, tail_y + 2, 2, 1, FB_BLACK);
    draw_rect_clipped(tail_x + 3, tail_y, 4, 1, FB_WHITE);
    draw_rect_clipped(tail_x + 4, tail_y + 1, 2, 1, FB_WHITE);
    
    /* 2. Drop Shadow */
    draw_rect_clipped(x + 3, y + 3, w, h, FB_DARK_GREY);
    
    /* 3. Main Body */
    draw_rect_clipped(x, y, w, h, FB_WHITE);
    draw_outline_clipped(x, y, w, h, FB_BLACK);
    
    /* 4. Title Bar (Win9x Info Blue) */
    draw_rect_clipped(x + 1, y + 1, w - 2, 16, FB_BLUE);
    draw_string_clipped(x + 6, y + 4, balloon_title, 1, FB_WHITE);
    
    /* 5. Close 'X' Button */
    int cx = balloon_close_x;
    int cy = balloon_close_y;
    draw_rect_clipped(cx, cy, 12, 12, FB_LIGHT_GREY);
    draw_outline_clipped(cx, cy, 12, 12, FB_DARK_GREY);
    for(int i = 0; i < 6; i++) {
        draw_pixel_clipped(cx + 3 + i, cy + 3 + i, FB_BLACK);
        draw_pixel_clipped(cx + 8 - i, cy + 3 + i, FB_BLACK);
    }
    
    /* 6. Message Text */
    draw_string_clipped(x + 8, y + 24, balloon_msg, 1, FB_BLACK);
}

void wm_balloon_notify(const char *title, const char *msg, int duration_ms) {
    strat_strncpy(balloon_title, title, sizeof(balloon_title));
    strat_strncpy(balloon_msg, msg, sizeof(balloon_msg));
    
    int tw = wm_text_width(title);
    int mw = wm_text_width(msg);
    balloon_w = (tw > mw ? tw : mw) + 32;
    if (balloon_w < 180) balloon_w = 180;
    if (balloon_w > 260) balloon_w = 260;
    balloon_h = 52;
    
    balloon_x = FB_WIDTH - balloon_w - 8;
    balloon_y = FB_HEIGHT - WM_TASKBAR_HEIGHT - balloon_h - 10;
    
    balloon_close_x = balloon_x + balloon_w - 16;
    balloon_close_y = balloon_y + 3;
    
    balloon_expire_ms = (pit_ticks * 10) + duration_ms;
    balloon_active = 1;
    
    damage_add_rect(balloon_x - 4, balloon_y - 4, balloon_w + 8, balloon_h + 16);
    wm_redraw();
}

void wm_balloon_tick(void) {
    if (!balloon_active) return;
    if ((pit_ticks * 10) >= balloon_expire_ms) {
        balloon_active = 0;
        damage_add_rect(balloon_x - 4, balloon_y - 4, balloon_w + 8, balloon_h + 16);
        wm_redraw();
    }
}

int wm_balloon_click(int x, int y) {
    if (!balloon_active) return 0;
    if (x >= balloon_close_x && x < balloon_close_x + 12 && 
        y >= balloon_close_y && y < balloon_close_y + 12) {
        balloon_active = 0;
        damage_add_rect(balloon_x - 4, balloon_y - 4, balloon_w + 8, balloon_h + 16);
        wm_redraw();
        return 1;
    }
    /* Dismiss if clicking anywhere on the balloon */
    if (x >= balloon_x && x < balloon_x + balloon_w && 
        y >= balloon_y && y < balloon_y + balloon_h) {
        balloon_active = 0;
        damage_add_rect(balloon_x - 4, balloon_y - 4, balloon_w + 8, balloon_h + 16);
        wm_redraw();
        return 1;
    }
    return 0;
}

/* ==========================================
 * DESKTOP RUBBERBAND SELECTION ENGINE
 * ========================================== */
static int rb_active = 0;
static int rb_x1 = 0, rb_y1 = 0;
static int rb_x2 = 0, rb_y2 = 0;
static int rb_last_btn = 0;

static void draw_rubberband(void) {
    int x, y, w, h;
    if (!rb_active) return;
    x = (rb_x1 < rb_x2) ? rb_x1 : rb_x2;
    y = (rb_y1 < rb_y2) ? rb_y1 : rb_y2;
    w = (rb_x1 < rb_x2) ? (rb_x2 - rb_x1) : (rb_x1 - rb_x2);
    h = (rb_y1 < rb_y2) ? (rb_y2 - rb_y1) : (rb_y1 - rb_y2);
    
    if (w < 1 || h < 1) return;

    /* Classic 1px solid blue outline */
    draw_outline_clipped(x, y, w, h, FB_BLUE);
    if (w > 2 && h > 2) {
        draw_outline_clipped(x + 1, y + 1, w - 2, h - 2, FB_BLUE);
    }
}

void wm_rubberband_tick(int x, int y, int buttons) {
    int is_down = (buttons & 1) && !(rb_last_btn & 1);
    int is_up = !(buttons & 1) && (rb_last_btn & 1);
    int is_held = (buttons & 1);
    int i, changed;
    int old_x1, old_y1, old_x2, old_y2;
    int new_x1, new_y1, new_x2, new_y2;

    rb_last_btn = buttons;

    if (is_down) {
        /* Only start rubberband if clicking on empty desktop space */
        if (wm_window_at(x, y) < 0 && wm_icon_at(x, y) < 0 && y < FB_HEIGHT - WM_TASKBAR_HEIGHT) {
            rb_active = 1;
            rb_x1 = x; rb_y1 = y;
            rb_x2 = x; rb_y2 = y;
            wm_clear_icon_selection();
            damage_add_rect(0, 0, 96, FB_HEIGHT);
            wm_redraw();
        }
    } else if (is_held && rb_active) {
        old_x1 = (rb_x1 < rb_x2) ? rb_x1 : rb_x2;
        old_y1 = (rb_y1 < rb_y2) ? rb_y1 : rb_y2;
        old_x2 = (rb_x1 < rb_x2) ? rb_x2 : rb_x1;
        old_y2 = (rb_y1 < rb_y2) ? rb_y2 : rb_y1;
        damage_add_rect(old_x1 - 2, old_y1 - 2, (old_x2 - old_x1) + 4, (old_y2 - old_y1) + 4);

        rb_x2 = x; rb_y2 = y;

        new_x1 = (rb_x1 < rb_x2) ? rb_x1 : rb_x2;
        new_y1 = (rb_y1 < rb_y2) ? rb_y1 : rb_y2;
        new_x2 = (rb_x1 < rb_x2) ? rb_x2 : rb_x1;
        new_y2 = (rb_y1 < rb_y2) ? rb_y2 : rb_y1;
        damage_add_rect(new_x1 - 2, new_y1 - 2, (new_x2 - new_x1) + 4, (new_y2 - new_y1) + 4);

        /* Check intersection with all desktop icons */
        changed = 0;
        for (i = 0; i < NUM_ICONS; i++) {
            int ix = icon_x[i];
            int iy = icon_y[i];
            int intersects = !(new_x2 < ix || new_x1 > ix + 64 || new_y2 < iy || new_y1 > iy + 52);
            if (intersects && !icon_selected[i]) { icon_selected[i] = 1; changed = 1; }
            else if (!intersects && icon_selected[i]) { icon_selected[i] = 0; changed = 1; }
        }
        if (changed) damage_add_rect(0, 0, 96, FB_HEIGHT);
        wm_redraw();
    } else if (is_up && rb_active) {
        rb_active = 0;
        old_x1 = (rb_x1 < rb_x2) ? rb_x1 : rb_x2;
        old_y1 = (rb_y1 < rb_y2) ? rb_y1 : rb_y2;
        old_x2 = (rb_x1 < rb_x2) ? rb_x2 : rb_x1;
        old_y2 = (rb_y1 < rb_y2) ? rb_y2 : rb_y1;
        damage_add_rect(old_x1 - 2, old_y1 - 2, (old_x2 - old_x1) + 4, (old_y2 - old_y1) + 4);
        wm_redraw();
    }
}

void wm_update_tray(void) {
    damage_taskbar();
    wm_redraw();
}

/* ==========================================
 * WINDOW GHOST OUTLINE ENGINE
 * ========================================== */

void wm_set_ghost_rect(int x, int y, int w, int h) {
    if (ghost_active) {
        /* Erase the old ghost outline by damaging its previous area */
        damage_add_rect(ghost_x - 2, ghost_y - 2, ghost_w + 4, ghost_h + 4);
    }
    ghost_active = 1;
    ghost_x = x; ghost_y = y; ghost_w = w; ghost_h = h;
    /* Damage the new area to draw the updated outline */
    damage_add_rect(ghost_x - 2, ghost_y - 2, ghost_w + 4, ghost_h + 4);
    wm_redraw();
}

void wm_clear_ghost_rect(void) {
    if (ghost_active) {
        damage_add_rect(ghost_x - 2, ghost_y - 2, ghost_w + 4, ghost_h + 4);
        ghost_active = 0;
        wm_redraw();
    }
}

void wm_init(void) {
    int i;
    for (i = 0; i < WM_MAX_WINDOWS; i++) {
        windows[i].used = 0; windows[i].minimized = 0; windows[i].snapped = 0;
        windows[i].chrome_top = 0; windows[i].chrome_bottom = 0;
        windows[i].min_w = 0; windows[i].min_h = 0;
        content_handlers[i] = 0; input_handlers[i] = 0; close_handlers[i] = 0;
        win_cursor[i] = MOUSE_ARROW;
    }
    for (i = 0; i < WM_MAX_BUTTONS; i++) buttons[i].used = 0;
    for (i = 0; i < WM_MAX_WIDGETS; i++) widgets[i].used = 0;
    for (i = 0; i < NUM_ICONS; i++) desktop_icons[i].loaded = 0;
    zcount = 0; focused_id = -1; pressed_btn = -1;
    button_handler = 0; sfx_handler = 0; last_sec = -1;
    drag_widget = -1; drag_mode = 0;
    menu_open = 0; menu_hover = -1; submenu_open = 0; submenu_hover = -1;
    for (int i = 0; i < NUM_ICONS; i++) icon_selected[i] = 0; in_redraw = 0;
    tb_hover_id = -1;
    desktop_color = CANVAS_BG; watermark_on = 1; taskbar_muted = 0;
    dlg_active = 0; dlg_cb = 0; dlg_on_ok = 0;
    about_open = 0; help_open = 0; run_open = 0; ctx_open = 0; ctx_count = 0;
    pm_open = 0; pm_cb = 0; pm_hover = -1; pm_count = 0;
    clip_active = 0;
    damage_reset();
    theme_init();
    wm_load_desktop_icons();
}

void wm_set_icon_pos(int id, int x, int y) {
    if (id >= 0 && id < NUM_ICONS) { 
        /* PARTING GIFT: Erase the ghost by damaging the OLD position */
        wm_damage_screen(icon_x[id] - 10, icon_y[id] - 10, 80, 100); 
        
        icon_x[id] = x;
        icon_y[id] = y;
        wm_damage_screen(x - 10, y - 10, 80, 100);
    }
}

void wm_get_icon_pos(int id, int *x, int *y) {
    if (id >= 0 && id < NUM_ICONS) {
        *x = icon_x[id];
        *y = icon_y[id];
    }
}

int wm_get_icon_count(void) {
    return NUM_ICONS;
}