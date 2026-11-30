#include "sysprops.h"
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <drivers/pci.h>
#include <lib/libstrat.h>

/* Pull the audio telemetry from main.c */
extern const char* audio_get_hw_name();

static int sys_win = -1;
static void sys_close_cb(void) { sys_win = -1; }

static int sys_list_pci = -1;
static int sys_btn_close = -1;

/* ==========================================
 * HELPER: Format 16-bit Hex
 * ========================================== */
static void hex16_to_str(uint16_t val, char *buf) {
    const char *hex = "0123456789ABCDEF";
    buf[0] = hex[(val >> 12) & 0xF];
    buf[1] = hex[(val >> 8) & 0xF];
    buf[2] = hex[(val >> 4) & 0xF];
    buf[3] = hex[val & 0xF];
    buf[4] = 0;
}

/* ==========================================
 * UI PAINT CALLBACK
 * ========================================== */
static void sys_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    
    /* Title & Separator */
    wm_draw_text(x + 10, y + 10, "StratOS System Properties", FB_BLUE);
    wm_fill_rect(x + 10, y + 24, w - 20, 1, FB_DARK_GREY);
    wm_fill_rect(x + 10, y + 25, w - 20, 1, FB_WHITE);
    
    /* General System Info */
    int cy = y + 35;
    wm_draw_text(x + 10, cy, "OS: StratOS 0.1-b01 (Codename Riga)", FB_BLACK); cy += 14;
    wm_draw_text(x + 10, cy, "Memory: 16 MB RAM (Estimated)", FB_BLACK); cy += 14;
    wm_draw_text(x + 10, cy, "Display: 640x480 VESA VBE 2.0 LFB", FB_BLACK); cy += 14;
    
    /* Audio Hardware Telemetry */
    cy += 10;
    wm_draw_text(x + 10, cy, "Detected Audio Silicon:", FB_BLACK); cy += 14;
    wm_draw_text(x + 20, cy, audio_get_hw_name(), FB_DARK_GREY); cy += 20;
    
    /* PCI Devices Header */
    wm_draw_text(x + 10, cy, "Enumerated PCI Bus Devices:", FB_BLACK);
}

/* ==========================================
 * LAUNCHER
 * ========================================== */
void sysprops_launch(void) {
    if (wm_window_alive(sys_win)) { wm_focus(sys_win); return; }
    
    /* Create the Window */
    sys_win = wm_create_window("System Properties", 120, 60, 340, 320);
    wm_set_close_handler(sys_win, sys_close_cb);
    wm_set_content_handler(sys_win, sys_paint);
    
    /* Add the PCI Device Listbox */
    sys_list_pci = wm_add_listbox(sys_win, 10, 140, 320, 140, WM_ANCHOR_TL, 0);
    
    /* Populate the Listbox from the PCI Enumerator */
    int count = pci_get_device_count();
    for (int i = 0; i < count && i < 32; i++) {
        const pci_device_t *dev = pci_get_device(i);
        if (!dev) continue;
        
        char item_str[64];
        char v_str[5], d_str[5], c_str[5];
        hex16_to_str(dev->vendor_id, v_str);
        hex16_to_str(dev->device_id, d_str);
        hex16_to_str((dev->class_code << 8) | dev->subclass, c_str);
        
        /* Format: [Vendor:Device] Class XXXX */
        int p = 0;
        item_str[p++] = '[';
        for(int k=0; k<4; k++) item_str[p++] = v_str[k];
        item_str[p++] = ':';
        for(int k=0; k<4; k++) item_str[p++] = d_str[k];
        item_str[p++] = ']';
        item_str[p++] = ' ';
        item_str[p++] = 'C'; item_str[p++] = 'l'; item_str[p++] = 'a'; 
        item_str[p++] = 's'; item_str[p++] = 's'; item_str[p++] = ' ';
        for(int k=0; k<4; k++) item_str[p++] = c_str[k];
        item_str[p] = 0;
        
        wm_listbox_set(sys_list_pci, i, item_str);
    }
    wm_listbox_set_count(sys_list_pci, count);
    
    /* Add the Close Button */
    sys_btn_close = wm_add_button(sys_win, 230, 288, 100, 24, "Close");
}

/* ==========================================
 * BUTTON ROUTER
 * ========================================== */
int sysprops_handle_button(int id) {
    if (!wm_window_alive(sys_win)) return 0;
    
    if (id == sys_btn_close) {
        wm_close(sys_win);
        return 1; /* Handled */
    }
    
    return 0; /* Not our button */
}