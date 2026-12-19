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
 * CPU TELEMETRY ENGINE
 * ========================================== */
#define CPU_HISTORY_SIZE 60
static uint8_t cpu_history[CPU_HISTORY_SIZE];
static int cpu_history_idx = 0;
static int tm_cpu_usage = 0;
static uint32_t last_total_loops = 0;
static uint32_t last_idle_loops = 0;

extern uint32_t kernel_total_loops;
extern uint32_t kernel_idle_loops;

void taskmanager_tick(void) {
    if (!wm_window_alive(tm_win)) return;
    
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
    cpu_history_idx = (cpu_history_idx + 1) % CPU_HISTORY_SIZE;
    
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

/* Simple Integer to String Helper */
static void int_to_str(uint32_t v, char *buf) {
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static void tm_paint(int win, int x, int y, int w, int h) {
    (void)win;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    /* --- CPU USAGE SECTION --- */
    int cpu_y = y + h - 175;
    
    /* Etched Separator */
    wm_fill_rect(x + 8, cpu_y, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, cpu_y + 1, w - 16, 1, FB_WHITE);
    
    wm_draw_text(x + 12, cpu_y + 8, "CPU Usage:", FB_BLACK);
    
    char cpu_str[16];
    int_to_str(tm_cpu_usage, cpu_str);
    int len = 0; while(cpu_str[len]) len++;
    cpu_str[len++] = '%'; cpu_str[len] = 0;
    wm_draw_text(x + 80, cpu_y + 8, cpu_str, FB_BLACK);

    /* Graph Box */
    int graph_x = x + 12;
    int graph_y = cpu_y + 24;
    int graph_w = w - 24;
    int graph_h = 50;
    
    /* Black Background */
    wm_fill_rect(graph_x, graph_y, graph_w, graph_h, FB_BLACK);
    
    /* Grid Lines */
    for (int i = 1; i < 4; i++) {
        int gy = graph_y + (graph_h * i) / 4;
        wm_fill_rect(graph_x, gy, graph_w, 1, FB_DARK_GREY);
    }
    for (int i = 1; i < 10; i++) {
        int gx = graph_x + (graph_w * i) / 10;
        wm_fill_rect(gx, graph_y, 1, graph_h, FB_DARK_GREY);
    }
    
    /* Plot History (2px thick continuous line) */
    int prev_py = -1;
    for (int i = 0; i < CPU_HISTORY_SIZE; i++) {
        int idx = (cpu_history_idx + i) % CPU_HISTORY_SIZE;
        int val = cpu_history[idx];
        int px = graph_x + 1 + (i * (graph_w - 2)) / (CPU_HISTORY_SIZE - 1);
        int py = graph_y + graph_h - 2 - (val * (graph_h - 4)) / 100;
        
        if (prev_py != -1) {
            int start_y = (prev_py < py) ? prev_py : py;
            int end_y = (prev_py > py) ? prev_py : py;
            for (int ly = start_y; ly <= end_y; ly++) {
                wm_fill_rect(px, ly, 1, 1, FB_LIGHT_GREEN);
                if (px + 1 < graph_x + graph_w - 1) wm_fill_rect(px + 1, ly, 1, 1, FB_LIGHT_GREEN);
            }
        }
        prev_py = py;
    }
    
    /* Sunken Bevel Border */
    wm_fill_rect(graph_x, graph_y, graph_w, 1, FB_DARK_GREY);
    wm_fill_rect(graph_x, graph_y, 1, graph_h, FB_DARK_GREY);
    wm_fill_rect(graph_x, graph_y + graph_h - 1, graph_w, 1, FB_WHITE);
    wm_fill_rect(graph_x + graph_w - 1, graph_y, 1, graph_h, FB_WHITE);

    /* --- MEMORY USAGE SECTION --- */
    int mem_y = y + h - 85;
    
    /* Etched Separator */
    wm_fill_rect(x + 8, mem_y, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, mem_y + 1, w - 16, 1, FB_WHITE);
    
    uint32_t total_pages = pmm_get_total_pages();
    uint32_t free_pages = pmm_get_free_pages();
    uint32_t used_pages = (total_pages > free_pages) ? (total_pages - free_pages) : 0;
    
    /* Assuming 4KB pages */
    uint32_t total_mb = (total_pages * 4) / 1024;
    uint32_t used_mb = (used_pages * 4) / 1024;
    
    char mem_str[64];
    int p = 0;
    const char *lbl = "Memory: ";
    while(*lbl) mem_str[p++] = *lbl++;
    
    char tmp[12];
    int_to_str(used_mb, tmp);
    for(int i=0; tmp[i]; i++) mem_str[p++] = tmp[i];
    
    const char *mid = " MB / ";
    while(*mid) mem_str[p++] = *mid++;
    
    int_to_str(total_mb, tmp);
    for(int i=0; tmp[i]; i++) mem_str[p++] = tmp[i];
    
    const char *end = " MB";
    while(*end) mem_str[p++] = *end++;
    mem_str[p] = 0;
    
    wm_draw_text(x + 12, mem_y + 8, mem_str, FB_BLACK);

    /* --- PROGRESS BAR --- */
    int bar_x = x + 12;
    int bar_y = mem_y + 24;
    int bar_w = w - 24;
    int bar_h = 18;
    
    /* Sunken Bevel Track */
    wm_fill_rect(bar_x, bar_y, bar_w, bar_h, FB_WHITE);
    wm_fill_rect(bar_x, bar_y, bar_w, 1, FB_DARK_GREY);
    wm_fill_rect(bar_x, bar_y, 1, bar_h, FB_DARK_GREY);
    wm_fill_rect(bar_x, bar_y + bar_h - 1, bar_w, 1, FB_WHITE);
    wm_fill_rect(bar_x + bar_w - 1, bar_y, 1, bar_h, FB_WHITE);
    
    /* Segmented Blue Fill (Classic Win9x Style) */
    if (total_pages > 0) {
        int fill_w = (int)((uint64_t)used_pages * (bar_w - 4) / total_pages);
        if (fill_w > 0) {
            int seg_w = 8;
            for (int sx = 0; sx < fill_w; sx += seg_w + 2) {
                int sw = (sx + seg_w > fill_w) ? (fill_w - sx) : seg_w;
                wm_fill_rect(bar_x + 2 + sx, bar_y + 2, sw, bar_h - 4, FB_BLUE);
            }
        }
    }
    
    /* Percentage Text Overlay */
    uint32_t pct = (total_pages > 0) ? (used_pages * 100 / total_pages) : 0;
    char pct_str[16];
    int_to_str(pct, pct_str);
    
    /* EXORCISED: Renamed to 'plen' to avoid C99 redefinition collision */
    int plen = 0; while(pct_str[plen]) plen++;
    pct_str[plen++] = '%'; pct_str[plen] = 0;
    
    int tw = font_string_width(pct_str, font_get_default());
    
    /* Draw shadow for readability over the blue blocks */
    wm_draw_text(bar_x + (bar_w - tw) / 2 + 1, bar_y + 4, pct_str, FB_WHITE);
    wm_draw_text(bar_x + (bar_w - tw) / 2, bar_y + 3, pct_str, FB_BLACK);
}

static void tm_input(int win, int ev, int x, int y) {
    (void)win;
    if (ev == WM_EV_RESIZE) {
        int new_cw = x; /* The new client width passed by wm_resize */
        int new_ch = y; /* The new client height passed by wm_resize */
        
        /* Stretch the Listbox, leaving 180px at the bottom for graphs and buttons */
        wm_widget_set_rect(tm_list, 8, 8, new_cw - 16, new_ch - 180);
        
        /* Pin the buttons to the bottom-right corner */
        wm_widget_set_rect(tm_btn_refresh, new_cw - 176, new_ch - 30, 80, 22);
        wm_widget_set_rect(tm_btn_end, new_cw - 90, new_ch - 30, 82, 22);
    }
}

void taskmanager_launch(void) {
    if (wm_window_alive(tm_win)) {
        wm_focus(tm_win);
        return;
    }
    tm_win = wm_create_window("StratOS Task Manager", 150, 60, 300, 380);
    wm_set_close_handler(tm_win, tm_close_cb);
    wm_set_content_handler(tm_win, tm_paint);
    wm_set_input_handler(tm_win, tm_input);
    
    tm_list = wm_add_listbox(tm_win, 8, 8, 284, 150, WM_ANCHOR_TL, 0);
    tm_btn_refresh = wm_add_button(tm_win, 120, 166, 80, 22, "Refresh");
    tm_btn_end = wm_add_button(tm_win, 204, 166, 88, 22, "End Task");
    
    tm_refresh_list();
}

int taskmanager_handle_button(int id) {
    if (tm_win < 0) return 0;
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
                wm_close(ids[sel]);
                tm_refresh_list();
            }
        }
        return 1;
    }
    return 0;
}