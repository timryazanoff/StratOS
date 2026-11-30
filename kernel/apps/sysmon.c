#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>

static int sm_win = -1;
static int cpu_hist[100];
static int ram_hist[100];
static int hist_idx = 0;
static int cpu_load = 0;
static int ram_load = 0;
static uint32_t total_ram_kb = 0;

static void read_e820(void) 
{
    uint32_t *count_ptr = (uint32_t *)0x10000;
    uint8_t *entries = (uint8_t *)0x10004;
    uint32_t count = *count_ptr;
    uint32_t total = 0;
    uint32_t i;
    
    if (count > 64) count = 64; 
    
    for (i = 0; i < count; i++) {
        uint32_t len_low = *(uint32_t *)(entries + i * 24 + 8);
        uint32_t type = *(uint32_t *)(entries + i * 24 + 16);
        if (type == 1) { 
            total += len_low / 1024; 
        }
    }
    if (total == 0) total = 16384; 
    total_ram_kb = total;
}

void sysmon_tick(void) 
{
    static int ticks = 0;

    /* CRITICAL FIX 1: Prevent Divide-by-Zero Triple Fault */
    if (total_ram_kb == 0) {
        read_e820();
    }

    /* Decay CPU load continuously so activity spikes fade smoothly */
    cpu_load = cpu_load * 90 / 100;

    /* CRITICAL FIX 2: Throttle graph updates to ~10 FPS to prevent WM repaint storm */
    ticks++;
    if (ticks < 10) return;
    ticks = 0;

    ram_load = 2048 + (cpu_load * 20); 
    if (ram_load > total_ram_kb) ram_load = total_ram_kb;
    
    cpu_hist[hist_idx] = cpu_load;
    
    /* Safe from divide by zero now */
    ram_hist[hist_idx] = (ram_load * 100) / total_ram_kb;
    
    hist_idx = (hist_idx + 1) % 100;
    
    if (wm_window_alive(sm_win)) {
        wm_touch(sm_win);
    }
}

void sysmon_activity(void) 
{
    cpu_load += 12;
    if (cpu_load > 100) cpu_load = 100;
}

static uint8_t get_gradient(int percent) 
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    
    if (percent < 50) {
        int r = percent * 5 / 50;
        int g = 5;
        return 16 + 36 * r + 6 * g;
    } else {
        int r = 5;
        int g = 5 - (percent - 50) * 5 / 50;
        return 16 + 36 * r + 6 * g;
    }
}

static void int_to_str(int v, char *buf) 
{
    char tmp[12];
    int i = 0, n = 0;
    if (v <= 0) { buf[0] = '0'; buf[1] = 0; return; }
    while (v > 0) { tmp[i++] = '0' + (v % 10); v /= 10; }
    while (i > 0) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static void sm_paint(int win, int x, int y, int w, int h) 
{
    int i;
    int graph_x = x + 10;
    int graph_y = y + 30;
    int graph_w = 200;
    int graph_h = 50;
    int ram_y = graph_y + graph_h + 30;
    
    char buf[32];
    int p;

    (void)win;
    (void)h;
    
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_draw_text(x + 10, y + 10, "STRATOS TASK MANAGER", FB_BLUE);
    
    wm_fill_rect(graph_x, graph_y, graph_w, graph_h, FB_BLACK);
    wm_draw_text(graph_x, graph_y - 10, "CPU USAGE", FB_BLACK);
    
    for (i = 0; i < 100; i++) {
        int idx = (hist_idx + i) % 100;
        int val = cpu_hist[idx];
        int bar_h = (val * graph_h) / 100;
        if (bar_h > 0) {
            uint8_t col = get_gradient(val);
            wm_fill_rect(graph_x + i * 2, graph_y + graph_h - bar_h, 2, bar_h, col);
        }
    }
    
    wm_fill_rect(graph_x, ram_y, graph_w, graph_h, FB_BLACK);
    wm_draw_text(graph_x, ram_y - 10, "MEMORY USAGE", FB_BLACK);
    
    for (i = 0; i < 100; i++) {
        int idx = (hist_idx + i) % 100;
        int val = ram_hist[idx];
        int bar_h = (val * graph_h) / 100;
        if (bar_h > 0) {
            uint8_t col = get_gradient(val);
            wm_fill_rect(graph_x + i * 2, ram_y + graph_h - bar_h, 2, bar_h, col);
        }
    }
    
    p = 0;
    int_to_str(cpu_load, buf);
    while(buf[p]) p++;
    buf[p++] = '%'; buf[p++] = 0;
    wm_draw_text(graph_x + graph_w + 10, graph_y + 20, buf, FB_BLACK);
    
    p = 0;
    int_to_str(ram_load / 1024, buf);
    while(buf[p]) p++;
    buf[p++] = ' '; buf[p++] = '/'; buf[p++] = ' ';
    int_to_str(total_ram_kb / 1024, buf + p);
    while(buf[p]) p++;
    buf[p++] = ' '; buf[p++] = 'M'; buf[p++] = 'B'; buf[p++] = 0;
    wm_draw_text(graph_x + graph_w + 10, ram_y + 20, buf, FB_BLACK);
}

void sysmon_launch(void) 
{
    if (wm_window_alive(sm_win)) {
        wm_focus(sm_win);
        return;
    }
    if (total_ram_kb == 0) read_e820();
    
    sm_win = wm_create_window("TASK MGR", 180, 120, 280, 220);
    wm_set_content_handler(sm_win, sm_paint);
    wm_touch(sm_win);
}