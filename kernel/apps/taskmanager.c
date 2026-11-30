#include "taskmanager.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <lib/libstrat.h>

/* External loop counters from main.c for CPU tracking */
extern uint32_t kernel_total_loops;
extern uint32_t kernel_idle_loops;
extern volatile uint32_t pit_ticks;

static int tm_win = -1;
static void tm_close_cb(void) { tm_win = -1; }

static int tm_list = -1;
static int tm_btn_end = -1;
static int tm_btn_refresh = -1;

/* Local cache of the WM's active windows */
#define MAX_TM_WIN 32
static int tm_ids[MAX_TM_WIN];
static char tm_titles[MAX_TM_WIN][24];
static int tm_count = 0;

/* CPU Graph State */
#define CPU_GRAPH_W 120
#define CPU_GRAPH_H 60
#define CPU_HISTORY_LEN 60
static uint8_t cpu_history[CPU_HISTORY_LEN];
static int cpu_history_idx = 0;
static uint32_t last_total_loops = 0;
static uint32_t last_idle_loops = 0;
static uint32_t last_cpu_tick = 0;

/* Memory State */
#define TOTAL_RAM_MB 16
static uint32_t used_ram_mb = 0;

static void tm_refresh(void) {
    if (tm_list < 0) return;
    
    /* Pull the live data from the Window Manager */
    tm_count = wm_get_window_list(tm_ids, tm_titles, MAX_TM_WIN);
    
    for (int i = 0; i < tm_count; i++) {
        wm_listbox_set(tm_list, i, tm_titles[i]);
    }
    wm_listbox_set_count(tm_list, tm_count);
    
    /* Estimate Memory Usage: 4MB Base OS + 1MB per active window */
    used_ram_mb = 4 + (tm_count * 1);
    if (used_ram_mb > TOTAL_RAM_MB) used_ram_mb = TOTAL_RAM_MB;
}

static void tm_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* 1. Applications Section */
    wm_draw_text(x + 8, y + 8, "Active Applications:", FB_BLACK);
    wm_fill_rect(x + 8, y + 20, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, y + 21, w - 16, 1, FB_WHITE);
    
    /* 2. CPU Usage Section */
    int cpu_y = y + 190;
    wm_draw_text(x + 8, cpu_y, "CPU Usage:", FB_BLACK);
    int graph_x = x + 8;
    int graph_y = cpu_y + 12;
    
    /* Sunken bevel for graph */
    wm_fill_rect(graph_x, graph_y, CPU_GRAPH_W + 4, CPU_GRAPH_H + 4, FB_DARK_GREY);
    wm_fill_rect(graph_x + 1, graph_y + 1, CPU_GRAPH_W + 2, CPU_GRAPH_H + 2, FB_BLACK);
    wm_fill_rect(graph_x + 2, graph_y + 2, CPU_GRAPH_W, CPU_GRAPH_H, FB_BLACK);
    
    /* Draw Grid */
    for (int i = 0; i < CPU_GRAPH_W; i += 10) {
        wm_fill_rect(graph_x + 2 + i, graph_y + 2, 1, CPU_GRAPH_H, FB_DARK_GREY);
    }
    for (int i = 0; i < CPU_GRAPH_H; i += 10) {
        wm_fill_rect(graph_x + 2, graph_y + 2 + i, CPU_GRAPH_W, 1, FB_DARK_GREY);
    }
    
    /* Draw Line Graph */
    for (int i = 1; i < CPU_HISTORY_LEN; i++) {
        int idx1 = (cpu_history_idx + i) % CPU_HISTORY_LEN;
        int idx2 = (cpu_history_idx + i + 1) % CPU_HISTORY_LEN;
        int v1 = cpu_history[idx1];
        int v2 = cpu_history[idx2];
        
        int x1 = graph_x + 2 + (i * CPU_GRAPH_W / CPU_HISTORY_LEN);
        int y1 = graph_y + 2 + CPU_GRAPH_H - (v1 * CPU_GRAPH_H / 100);
        int x2 = graph_x + 2 + ((i + 1) * CPU_GRAPH_W / CPU_HISTORY_LEN);
        int y2 = graph_y + 2 + CPU_GRAPH_H - (v2 * CPU_GRAPH_H / 100);
        
        /* Simple line drawing */
        int dx = x2 - x1;
        int dy = y2 - y1;
        int steps = dx; 
        if (steps <= 0) steps = 1;
        for (int s = 0; s <= steps; s++) {
            int px = x1 + (dx * s / steps);
            int py = y1 + (dy * s / steps);
            wm_fill_rect(px, py, 1, 1, FB_LIGHT_GREEN);
        }
    }
    
    /* CPU % Text */
    char cpu_txt[16];
    int cpu_pct = cpu_history[(cpu_history_idx + CPU_HISTORY_LEN - 1) % CPU_HISTORY_LEN];
    int p = 0;
    if (cpu_pct >= 100) { cpu_txt[p++] = '1'; cpu_txt[p++] = '0'; cpu_txt[p++] = '0'; }
    else {
        if (cpu_pct >= 10) cpu_txt[p++] = '0' + (cpu_pct / 10);
        cpu_txt[p++] = '0' + (cpu_pct % 10);
    }
    cpu_txt[p++] = '%';
    cpu_txt[p] = 0;
    wm_draw_text(graph_x + CPU_GRAPH_W + 12, graph_y + 20, cpu_txt, FB_BLACK);

    /* 3. Memory Usage Section */
    int mem_y = graph_y + CPU_GRAPH_H + 16;
    wm_draw_text(x + 8, mem_y, "Physical Memory:", FB_BLACK);
    
    char mem_txt[32];
    p = 0;
    const char *s = "Used: "; while(*s && p < 20) mem_txt[p++] = *s++;
    if (used_ram_mb >= 10) mem_txt[p++] = '0' + (used_ram_mb / 10);
    mem_txt[p++] = '0' + (used_ram_mb % 10);
    s = " MB / 16 MB"; while(*s && p < 30) mem_txt[p++] = *s++;
    mem_txt[p] = 0;
    wm_draw_text(x + 8, mem_y + 12, mem_txt, FB_BLACK);
    
    /* Memory Progress Bar */
    int bar_x = x + 8;
    int bar_y = mem_y + 26;
    int bar_w = w - 16;
    int bar_h = 16;
    
    wm_fill_rect(bar_x, bar_y, bar_w, bar_h, FB_WHITE);
    wm_fill_rect(bar_x, bar_y, bar_w, 1, FB_DARK_GREY);
    wm_fill_rect(bar_x, bar_y, 1, bar_h, FB_DARK_GREY);
    wm_fill_rect(bar_x, bar_y + bar_h - 1, bar_w, 1, FB_WHITE);
    wm_fill_rect(bar_x + bar_w - 1, bar_y, 1, bar_h, FB_WHITE);
    
    int fill_w = (used_ram_mb * (bar_w - 4)) / TOTAL_RAM_MB;
    if (fill_w > 0) {
        wm_fill_rect(bar_x + 2, bar_y + 2, fill_w, bar_h - 4, FB_BLUE);
    }
}

void taskmanager_launch(void) {
    if (wm_window_alive(tm_win)) { wm_focus(tm_win); return; }
    
    tm_win = wm_create_window("Task Manager", 180, 80, 280, 380);
    wm_set_close_handler(tm_win, tm_close_cb);
    wm_set_content_handler(tm_win, tm_paint);
    
    /* Listbox to hold the window titles */
    tm_list = wm_add_listbox(tm_win, 8, 28, 264, 150, WM_ANCHOR_TL, 0);
    
    /* The Grim Reaper Buttons */
    tm_btn_end = wm_add_button(tm_win, 8, 348, 120, 24, "End Task");
    tm_btn_refresh = wm_add_button(tm_win, 136, 348, 136, 24, "Refresh List");
    
    tm_refresh();
    
    /* Initialize CPU history */
    for (int i = 0; i < CPU_HISTORY_LEN; i++) cpu_history[i] = 0;
    last_total_loops = kernel_total_loops;
    last_idle_loops = kernel_idle_loops;
    last_cpu_tick = pit_ticks;
}

void taskmanager_tick(void) {
    if (!wm_window_alive(tm_win)) return;
    
    /* Update CPU Graph every 10 PIT ticks (approx 100ms) */
    uint32_t now = pit_ticks;
    if (now - last_cpu_tick >= 10) {
        uint32_t dt = kernel_total_loops - last_total_loops;
        uint32_t di = kernel_idle_loops - last_idle_loops;
        int pct = 0;
        if (dt > 0) {
            pct = 100 - ((di * 100) / dt);
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
        }
        
        cpu_history[cpu_history_idx] = (uint8_t)pct;
        cpu_history_idx = (cpu_history_idx + 1) % CPU_HISTORY_LEN;
        
        last_total_loops = kernel_total_loops;
        last_idle_loops = kernel_idle_loops;
        last_cpu_tick = now;
        
        wm_touch(tm_win);
    }
}

int taskmanager_handle_button(int id) {
    if (!wm_window_alive(tm_win)) return 0;
    
    if (id == tm_btn_refresh) {
        tm_refresh();
        return 1;
    }
    
    if (id == tm_btn_end) {
        int sel = wm_listbox_sel(tm_list);
        if (sel >= 0 && sel < tm_count) {
            int target_id = tm_ids[sel];
            
            if (target_id == tm_win) {
                wm_popup_adv("Task Manager", "You cannot end the Task Manager from itself.", DLG_ICON_WARN, DLG_BTN_OK, 0);
            } else {
                wm_close(target_id);
                tm_refresh();
            }
        } else {
            wm_popup_adv("Task Manager", "Please select an application to end.", DLG_ICON_INFO, DLG_BTN_OK, 0);
        }
        return 1;
    }
    
    return 0;
}