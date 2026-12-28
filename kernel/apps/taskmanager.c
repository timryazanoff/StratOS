#include <graphics/wm.h>
#include <graphics/font.h>
#include <graphics/framebuffer.h>
#include <lib/libstrat.h>
#include <mm/pmm.h>

static int tm_win = -1;
static int tm_list = -1;
static int tm_btn_end = -1;
static int tm_btn_refresh = -1;

/* ==========================================
 * TELEMETRY ENGINES
 * ========================================== */
#define HISTORY_SIZE 60

/* CPU */
static uint8_t cpu_history[HISTORY_SIZE];
static int cpu_history_idx = 0;
static int tm_cpu_usage = 0;
static uint32_t last_total_loops = 0;
static uint32_t last_idle_loops = 0;
extern uint32_t kernel_total_loops;
extern uint32_t kernel_idle_loops;

/* Memory */
static uint8_t mem_history[HISTORY_SIZE];
static int mem_history_idx = 0;
static int tm_mem_usage = 0;

void taskmanager_tick(void) {
    if (!wm_window_alive(tm_win)) return;
    
    /* 1. CPU Math */
    uint32_t cur_total = kernel_total_loops;
    uint32_t cur_idle = kernel_idle_loops;
    uint32_t delta_total = cur_total - last_total_loops;
    uint32_t delta_idle = cur_idle - last_idle_loops;
    
    if (delta_total > 0) {
        tm_cpu_usage = 100 - (int)((uint64_t)delta_idle * 100 / delta_total);
        if (tm_cpu_usage < 0) tm_cpu_usage = 0;
        if (tm_cpu_usage > 100) tm_cpu_usage = 100;
    } else {
        tm_cpu_usage = 0;
    }
    last_total_loops = cur_total;
    last_idle_loops = cur_idle;
    cpu_history[cpu_history_idx] = (uint8_t)tm_cpu_usage;
    cpu_history_idx = (cpu_history_idx + 1) % HISTORY_SIZE;

    /* 2. Memory Math */
    uint32_t total_pages = pmm_get_total_pages();
    uint32_t free_pages = pmm_get_free_pages();
    uint32_t used_pages = (total_pages > free_pages) ? (total_pages - free_pages) : 0;
    tm_mem_usage = (total_pages > 0) ? (int)((uint64_t)used_pages * 100 / total_pages) : 0;
    
    mem_history[mem_history_idx] = (uint8_t)tm_mem_usage;
    mem_history_idx = (mem_history_idx + 1) % HISTORY_SIZE;

    wm_touch(tm_win);
}

static void tm_close_cb(void) {
    tm_win = -1;
    tm_list = -1;
    tm_btn_end = -1;
    tm_btn_refresh = -1;
}

extern int wm_get_window_list(int *ids, char titles[][24], int max);
extern void wm_close(int id);

static void tm_refresh_list(void) {
    int ids[32];
    char titles[32][24];
    int count = wm_get_window_list(ids, titles, 32);
    wm_listbox_set_count(tm_list, 0);
    for (int i = 0; i < count; i++) {
        wm_listbox_set(tm_list, i, titles[i]);
    }
    wm_listbox_set_count(tm_list, count);
    wm_touch(tm_win);
}

static void int_to_str(uint32_t v, char *buf) {
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

/* ==========================================
 * GRAPH RENDERER
 * ========================================== */
static void draw_graph(int x, int y, int w, int h, uint8_t *history, int history_idx, uint32_t line_color) {
    /* Black Background */
    wm_fill_rect(x, y, w, h, FB_BLACK);
    
    /* Grid Lines */
    for (int i = 1; i < 4; i++) {
        int gy = y + (h * i) / 4;
        wm_fill_rect(x, gy, w, 1, FB_DARK_GREY);
    }
    for (int i = 1; i < 10; i++) {
        int gx = x + (w * i) / 10;
        wm_fill_rect(gx, y, 1, h, FB_DARK_GREY);
    }
    
    /* Plot History (2px thick continuous line) */
    int prev_py = -1;
    for (int i = 0; i < HISTORY_SIZE; i++) {
        int idx = (history_idx + i) % HISTORY_SIZE;
        int val = history[idx];
        int px = x + 1 + (i * (w - 2)) / (HISTORY_SIZE - 1);
        int py = y + h - 2 - (val * (h - 4)) / 100;
        
        if (prev_py != -1) {
            int start_y = (prev_py < py) ? prev_py : py;
            int end_y = (prev_py > py) ? prev_py : py;
            for (int ly = start_y; ly <= end_y; ly++) {
                wm_fill_rect(px, ly, 1, 1, line_color);
                if (px + 1 < x + w - 1) wm_fill_rect(px + 1, ly, 1, 1, line_color);
            }
        }
        prev_py = py;
    }
    
    /* Sunken Bevel Border */
    wm_fill_rect(x, y, w, 1, FB_DARK_GREY);
    wm_fill_rect(x, y, 1, h, FB_DARK_GREY);
    wm_fill_rect(x, y + h - 1, w, 1, FB_WHITE);
    wm_fill_rect(x + w - 1, y, 1, h, FB_WHITE);
}

/* ==========================================
 * PAINT CALLBACK
 * ========================================== */
static void tm_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* --- CPU USAGE SECTION --- */
    int cpu_y = y + 175;
    /* Etched Separator */
    wm_fill_rect(x + 8, cpu_y, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, cpu_y + 1, w - 16, 1, FB_WHITE);
    wm_draw_text(x + 12, cpu_y + 6, "CPU Usage:", FB_BLACK);
    
    char cpu_str[16];
    int_to_str(tm_cpu_usage, cpu_str);
    int len = 0; while(cpu_str[len]) len++;
    cpu_str[len++] = '%'; cpu_str[len] = 0;
    wm_draw_text(x + 80, cpu_y + 6, cpu_str, FB_BLACK);
    
    /* CPU Graph (Neon Green) */
    draw_graph(x + 12, cpu_y + 22, w - 24, 50, cpu_history, cpu_history_idx, FB_LIGHT_GREEN);

    /* --- MEMORY USAGE SECTION --- */
    int mem_y = y + 255;
    /* Etched Separator */
    wm_fill_rect(x + 8, mem_y, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, mem_y + 1, w - 16, 1, FB_WHITE);
    wm_draw_text(x + 12, mem_y + 6, "Memory Usage:", FB_BLACK);
    
    char mem_str[16];
    int_to_str(tm_mem_usage, mem_str);
    len = 0; while(mem_str[len]) len++;
    mem_str[len++] = '%'; mem_str[len] = 0;
    wm_draw_text(x + 100, mem_y + 6, mem_str, FB_BLACK);

    /* Physical Memory Stats */
    uint32_t total_pages = pmm_get_total_pages();
    uint32_t free_pages = pmm_get_free_pages();
    uint32_t used_pages = (total_pages > free_pages) ? (total_pages - free_pages) : 0;
    uint32_t total_mb = (total_pages * 4) / 1024;
    uint32_t used_mb = (used_pages * 4) / 1024;
    
    char mb_str[64];
    int p = 0;
    const char *lbl = "Physical: ";
    while(*lbl) mb_str[p++] = *lbl++;
    char tmp[12];
    int_to_str(used_mb, tmp);
    for(int i=0; tmp[i]; i++) mb_str[p++] = tmp[i];
    const char *mid = " MB / ";
    while(*mid) mb_str[p++] = *mid++;
    int_to_str(total_mb, tmp);
    for(int i=0; tmp[i]; i++) mb_str[p++] = tmp[i];
    const char *end = " MB";
    while(*end) mb_str[p++] = *end++;
    mb_str[p] = 0;
    wm_draw_text(x + 12, mem_y + 20, mb_str, FB_BLACK);
    
    /* Memory Graph (Neon Yellow) */
    draw_graph(x + 12, mem_y + 36, w - 24, 50, mem_history, mem_history_idx, FB_YELLOW);
}

/* ==========================================
 * LAUNCHER & LIFECYCLE
 * ========================================== */
void taskmanager_launch(void) {
    if (wm_window_alive(tm_win)) {
        wm_focus(tm_win);
        return;
    }
    
    /* Fixed Size Window: 320x420 */
    tm_win = wm_create_window("StratOS Task Manager", 150, 60, 320, 420);
    wm_set_close_handler(tm_win, tm_close_cb);
    wm_set_content_handler(tm_win, tm_paint);
    
    /* LOCK THE SIZE: Prevent shrinking */
    wm_set_min_size(tm_win, 320, 420);
    
    /* Static Layout Widgets */
    tm_list = wm_add_listbox(tm_win, 8, 8, 304, 160, WM_ANCHOR_TL, 0);
    
    /* Buttons pinned to bottom right via Anchor (Offsets from BR corner) */
    tm_btn_refresh = wm_add_button_anchor(tm_win, 104, 16, 80, 24, "Refresh", WM_ANCHOR_BR);
    tm_btn_end = wm_add_button_anchor(tm_win, 16, 16, 88, 24, "End Task", WM_ANCHOR_BR);
    
    tm_refresh_list();
}

int taskmanager_handle_button(int id) {
    /* CRITICAL GHOST EXORCISM: Only handle buttons if we are alive AND focused */
    if (tm_win < 0 || !wm_window_alive(tm_win)) return 0;
    if (wm_get_focused() != tm_win) return 0; 
    
    if (id == tm_btn_refresh) {
        tm_refresh_list();
        return 1;
    }
    if (id == tm_btn_end) {
        int sel = wm_listbox_sel(tm_list);
        if (sel >= 0) {
            int ids[32];
            char titles[32][24];
            int count = wm_get_window_list(ids, titles, 32);
            if (sel < count) {
                /* Prevent the Task Manager from closing itself if selected */
                if (ids[sel] != tm_win) {
                    wm_close(ids[sel]);
                }
                tm_refresh_list();
            }
        }
        return 1;
    }
    return 0;
}