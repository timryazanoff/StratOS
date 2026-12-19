#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <lib/libstrat.h>
#include <graphics/font.h>

static int find_win = -1;
static int find_list = -1;
static int btn_find = -1;
static int btn_stop = -1;
static int btn_new = -1;

static char find_query[64];
static int query_len = 0;
static int match_count = 0;
static int is_searching = 0;

static void find_close_cb(void) {
    find_win = -1; find_list = -1;
    btn_find = -1; btn_stop = -1; btn_new = -1;
}

/* ==========================================
 * CASE-INSENSITIVE SUBSTRING MATCH
 * ========================================== */
static int to_lower(char c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

static int contains(const char *haystack, const char *needle) {
    int i, j;
    if (!needle[0]) return 1;
    for (i = 0; haystack[i]; i++) {
        for (j = 0; needle[j] && haystack[i+j]; j++) {
            if (to_lower(haystack[i+j]) != to_lower(needle[j])) break;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

/* ==========================================
 * THE SEARCH EXECUTION
 * ========================================== */
static void find_execute(void) {
    char names[64][13];
    char display[64][64];
    uint8_t attrs[64];
    int count, i;

    if (find_list < 0) return;

    wm_listbox_set_count(find_list, 0);
    match_count = 0;
    is_searching = 1;
    wm_touch(find_win); /* Redraw to show "Searching..." */

    count = pen_dir(names, display, attrs, 64);
    if (count < 0) count = 0;

    for (i = 0; i < count && match_count < 32; i++) {
        if (contains(display[i], find_query)) {
            wm_listbox_set(find_list, match_count, display[i]);
            match_count++;
        }
    }
    
    wm_listbox_set_count(find_list, match_count);
    is_searching = 0;
    wm_touch(find_win);
}

/* ==========================================
 * UI PAINTING (Win98 Style)
 * ========================================== */
static void find_paint(int win, int x, int y, int w, int h) {
    int text_w;
    const font_t *f = font_get_default();
    char status_buf[48];
    int p = 0, v, t;
    char tmp[12];
    (void)win;

    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);

    /* "Named:" Label & Input Box */
    wm_draw_text(x + 10, y + 14, "Named:", FB_BLACK);
    
    /* Sunken White Input Bevel */
    wm_fill_rect(x + 60, y + 10, w - 70, 20, FB_WHITE);
    wm_fill_rect(x + 60, y + 10, w - 70, 1, FB_DARK_GREY);
    wm_fill_rect(x + 60, y + 10, 1, 20, FB_DARK_GREY);
    wm_fill_rect(x + 60, y + 29, w - 70, 1, FB_WHITE);
    wm_fill_rect(x + w - 11, y + 10, 1, 20, FB_WHITE);

    /* Query Text & Blinking Cursor */
    wm_draw_text(x + 64, y + 16, find_query, FB_BLACK);
    text_w = font_string_width(find_query, f);
    if (query_len < 60) wm_draw_text(x + 64 + text_w, y + 16, "_", FB_BLACK);

    /* "Look in:" Directory Path */
    wm_draw_text(x + 10, y + 40, "Look in:", FB_BLACK);
    wm_draw_text(x + 60, y + 40, "C:\\ (Local Disk)", FB_DARK_GREY);

    /* Etched Separator Line */
    wm_fill_rect(x + 8, y + 60, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, y + 61, w - 16, 1, FB_WHITE);

    /* Sunken Status Bar at the Bottom */
    wm_fill_rect(x + 8, y + h - 24, w - 16, 16, FB_WHITE);
    wm_fill_rect(x + 8, y + h - 24, w - 16, 1, FB_DARK_GREY);
    wm_fill_rect(x + 8, y + h - 24, 1, 16, FB_DARK_GREY);
    wm_fill_rect(x + 8, y + h - 9, w - 16, 1, FB_WHITE);
    wm_fill_rect(x + w - 9, y + h - 24, 1, 16, FB_WHITE);

    /* Status Text Logic */
    if (is_searching) {
        wm_draw_text(x + 14, y + h - 19, "Searching...", FB_BLACK);
    } else {
        if (match_count == 0 && query_len == 0) {
            wm_draw_text(x + 14, y + h - 19, "Ready.", FB_BLACK);
        } else {
            v = match_count; t = 0;
            if (v == 0) status_buf[p++] = '0';
            while (v > 0) { tmp[t++] = '0' + (v % 10); v /= 10; }
            while (t > 0) status_buf[p++] = tmp[--t];
            
            strat_strncpy(status_buf + p, " file(s) found.", sizeof(status_buf) - p);
            wm_draw_text(x + 14, y + h - 19, status_buf, FB_BLACK);
        }
    }
}

/* ==========================================
 * INPUT CAPTURE (Keyboard Routing)
 * ========================================== */
static void find_input(int win, int ev, int x, int y) {
    (void)win; (void)x; (void)y;
    
    if (ev == 8) { /* Backspace */
        if (query_len > 0) {
            query_len--;
            find_query[query_len] = 0;
            wm_touch(find_win);
        }
    } 
    else if (ev == '\n' || ev == '\r') { /* Enter */
        find_execute();
    } 
    else if (ev >= 32 && ev < 127 && query_len < 60) { /* Printable ASCII */
        find_query[query_len++] = (char)ev;
        find_query[query_len] = 0;
        wm_touch(find_win);
    }
}

/* ==========================================
 * BUTTON ROUTER EXPORT
 * ========================================== */
int find_handle_button(int id) {
    if (find_win < 0) return 0;
    if (id == btn_find) { find_execute(); return 1; }
    if (id == btn_stop) { is_searching = 0; wm_touch(find_win); return 1; }
    if (id == btn_new) {
        query_len = 0; find_query[0] = 0; match_count = 0;
        if (find_list >= 0) wm_listbox_set_count(find_list, 0);
        wm_touch(find_win);
        return 1;
    }
    return 0;
}

/* ==========================================
 * LAUNCHER
 * ========================================== */
void find_launch(void) {
    if (wm_window_alive(find_win)) { 
        wm_focus(find_win); 
        return; 
    }

    find_win = wm_create_window("Find: All Files", 80, 60, 380, 280);
    wm_set_close_handler(find_win, find_close_cb);
    wm_set_content_handler(find_win, find_paint);
    wm_set_input_handler(find_win, find_input);

    /* Add Listbox for Results */
    find_list = wm_add_listbox(find_win, 8, 70, 364, 140, WM_ANCHOR_TL, 0);

    /* Add Classic Win98 Buttons */
    btn_find = wm_add_button(find_win, 110, 245, 80, 22, "Find Now");
    btn_stop = wm_add_button(find_win, 195, 245, 80, 22, "Stop");
    btn_new  = wm_add_button(find_win, 280, 245, 80, 22, "New Search");

    /* Reset state */
    query_len = 0;
    find_query[0] = 0;
    match_count = 0;
    is_searching = 0;
    
    wm_touch(find_win);
}