#include <types.h>
#include <arch/x86/gdt.h>
#include <arch/x86/tss.h> /* THE MISSING KEY */
#include <arch/x86/idt.h>
#include <arch/x86/pic.h>
#include <arch/x86/pit.h>
#include <arch/x86/io.h>
#include <lib/libstrat.h>
#include <graphics/framebuffer.h>
#include <graphics/wm.h>
#include <graphics/wm_bus.h>
#include <graphics/palette.h>
#include <graphics/font.h>
#include <graphics/font5x7.h>
#include <graphics/gfx_text.h>
#include <graphics/wallpaper.h>
#include <graphics/screensaver.h>
#include <api/tapioca/tapioca.h>
#include <drivers/mouse.h>
#include <drivers/keyboard.h>
#include <kitty.h>
#include "../drivers/sb16.h"
#include <drivers/ac97.h>
#include <drivers/opl3.h>
#include <drivers/opl3_seq.h>
#include <core/term.h>
#include <core/sched.h>
#include <core/event_bus.h>
#include <core/dr_no.h>
#include <core/run_mru.h>
#include <fs/pen.h>
#include <mm/memory.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <mm/paging.h>
#include <mm/swap.h>
#include <mm/heap.h>
#include <drivers/pci.h>
#include <hal/audio.h>
#include <hal/storage.h>
#include <drivers/serial.h>
#include <drivers/ata.h>
#include <fs/fat32.h>
#include <fs/vfs.h>
#include <fs/iso9660.h>
#include "../lib/string.h"
#include "../apps/setup.h"
#include "../apps/wyrm.h"
#include "../apps/notepad.h"
#include "../apps/writepad.h"
#include "../apps/sysmon.h"
#include "../apps/viewer.h"
#include "../apps/mediaplayer.h"
#include "../apps/fontview.h"
#include "../apps/minesweeper.h"
#include "../apps/bezdemo.h"
#include "../apps/clock.h"
#include "../apps/sysprops.h"
#include "../apps/taskmanager.h"
#include "../apps/paint.h"
#include "../apps/welcome.h"
#include "../apps/hax.h"
#include "../apps/control.h"
#include "../apps/cpl_colour.h"
#include "../apps/cpl_sounds.h"
#include "../apps/cpl_display.h"
#include "../apps/volmixer.h"
#include "../apps/strat3d.h"
#include "../apps/iconstudio.h"
#include "../apps/encyclopedia.h"
#include "../apps/find.h"
#include "../apps/calendar.h"

extern int wm_run_dropdown_at(int x, int y);
extern void wm_balloon_notify(const char *title, const char *msg, int duration_ms);
extern void wm_balloon_tick(void);
extern int wm_balloon_click(int x, int y);
extern int run_mru_count(void);
extern int find_handle_button(int id);
extern const char* run_mru_get(int index);
extern void gfx_text_init(void);
extern int kbd_ring_get(char *out);
extern volatile uint32_t pit_ticks;
extern void atapi_register(void);
extern void screensaver_init(void);
extern void screensaver_tick(void);
extern void screensaver_cleanup(void);

static void persist_settings(void);
static void save_session(void);
static void app_term(void); /* FORWARD DECLARATION ADDED */

typedef struct {
    uint32_t eip;
    uint32_t esp;
    uint32_t ebp;
    uint32_t ebx;
    uint32_t esi;
    uint32_t edi;
} kernel_state_t;

extern kernel_state_t g_kernel_state; /* <-- CHANGED TO EXTERN */

/* ==========================================
 * FILE EXTENSION ROUTER
 * Replaces the hardcoded Terminal fallback
 * ========================================== */
static int has_extension(const char *path, const char *ext) {
    int plen = 0, elen = 0;
    if (!path || !ext) return 0;
    while (path[plen]) plen++;
    while (ext[elen]) elen++;
    if (plen < elen) return 0;
    
    const char *p_ext = path + plen - elen;
    for (int i = 0; i < elen; i++) {
        char c1 = p_ext[i];
        char c2 = ext[i];
        if (c1 >= 'a' && c1 <= 'z') c1 -= 32; /* Force Uppercase */
        if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
        if (c1 != c2) return 0;
    }
    return 1;
}

static void dispatch_file(const char *path) {
    if (!path || path[0] == '\0') return;

    /* 1. Text Files -> Notepad */
    if (has_extension(path, ".TXT")) {
        notepad_launch();
        notepad_load(path);
    } 
    /* 2. WritePad Documents -> WritePad */
    else if (has_extension(path, ".WRP")) {
        writepad_launch();
        writepad_load(path); 
    } 
    /* 3. Images -> Viewer */
    else if (has_extension(path, ".BMP") || has_extension(path, ".PNG")) {
        viewer_launch(path); /* FIXED: Pass path directly */
    } 
    /* 4. Fallback: Shell Commands or Legacy REXF Binaries -> Terminal */
    else {
        app_term();
        for (int i = 0; path[i]; i++) term_handle_char(path[i]);
        term_handle_char('\n');
    }
}

/* ==========================================
 * PNG DECODER TELEMETRY TEST
 * ========================================== */
extern int png_decode(const uint8_t *file_data, uint32_t file_size, void *out);
static void test_png_decoder(void) {
    static uint8_t png_buf[65536];
    int n = vfs_read_file("SYSTEM/TEST.PNG", png_buf, sizeof(png_buf));
    if (n > 0) {
        serial_printf("[PNG] Loaded %d bytes. Decoding...\n", n);
    } else {
        serial_printf("[PNG] SYSTEM/TEST.PNG not found in VFS.\n");
    }
}

static uint8_t font_load_buf[2 * 1024 * 1024];
static uint8_t splash_buf[1048576];

static void speaker_on(uint32_t freq) {
    uint32_t div;
    uint8_t p;
    if (freq == 0) freq = 1;
    div = 1193182 / freq;
    outb(0x43, 0xB6);
    outb(0x42, (uint8_t)(div & 0xFF));
    outb(0x42, (uint8_t)((div >> 8) & 0xFF));
    p = inb(0x61);
    outb(0x61, (uint8_t)(p | 3));
}

static void speaker_off(void) {
    uint8_t p = inb(0x61);
    outb(0x61, (uint8_t)(p & 0xFC));
}

static void speaker_note(uint32_t freq, int loops) {
    volatile int i;
    speaker_on(freq);
    for (i = 0; i < loops; i++) { }
    speaker_off();
}

static void boot_chime(void) {
    uint32_t i;
    uint32_t total_samples = 6000;
    uint32_t phase1 = 0, phase2 = 0, phase3 = 0;
    uint32_t step1 = 29, step2 = 36, step3 = 43;
    uint8_t v = inb(0x61);
    outb(0x61, v | 0x03);
    outb(0x43, 0xB0);
    for (i = 0; i < total_samples; i++) {
        uint8_t p1 = phase1 & 0xFF;
        uint8_t w1 = (p1 < 128) ? (p1 * 2) : (255 - (p1 - 128) * 2);
        uint8_t p2 = phase2 & 0xFF;
        uint8_t w2 = (p2 < 128) ? (p2 * 2) : (255 - (p2 - 128) * 2);
        uint8_t p3 = phase3 & 0xFF;
        uint8_t w3 = (p3 < 128) ? (p3 * 2) : (255 - (p3 - 128) * 2);
        uint32_t mix = (w1 + w2 + w3) / 3;
        uint32_t decay = total_samples - i;
        uint8_t sample = (uint8_t)((mix * decay) / total_samples);
        outb(0x42, sample);
        outb(0x42, 0);
        while (!(inb(0x61) & 0x20));
        phase1 += step1; phase2 += step2; phase3 += step3;
    }
    v = inb(0x61);
    outb(0x61, v & 0xFC);
}

int g_audio_hw_id = 0;
const char *g_audio_hw_name = "PC Speaker (Fallback)";

int audio_get_hw_id(void) {
    g_audio_hw_id = (int)hal_audio_get_id();
    return g_audio_hw_id;
}

const char* audio_get_hw_name(void) {
    g_audio_hw_name = hal_audio_get_name();
    return g_audio_hw_name;
}

static uint32_t now_ms(void) { return pit_ticks * 10; }

static uint8_t splash_sec(void) {
    outb(0x70, 0x00);
    return inb(0x71);
}

static void boot_splash(void) {
    uint8_t last, cur;
    int changes = 0;
    int bmp_ok = 0;
    int n, i, x, y, src_y, row_size;
    uint32_t data_offset, comp;
    int32_t width, height;
    uint16_t bpp;
    uint8_t *pixels, *row, b, g, r, qr, qg, qb, col;
    int cx, w1, w2, w3, x1, x2, x3;

    fb_clear(FB_BLACK);
    n = pen_read_file("SYSTEM/SPLASH.BMP", splash_buf, sizeof(splash_buf));
    if (n >= 54 && splash_buf[0] == 'B' && splash_buf[1] == 'M') {
        data_offset = splash_buf[10] | (splash_buf[11] << 8) | (splash_buf[12] << 16) | (splash_buf[13] << 24);
        width  = splash_buf[18] | (splash_buf[19] << 8) | (splash_buf[20] << 16) | (splash_buf[21] << 24);
        height = splash_buf[22] | (splash_buf[23] << 8) | (splash_buf[24] << 16) | (splash_buf[25] << 24);
        bpp   = splash_buf[28] | (splash_buf[29] << 8);
        comp  = splash_buf[30] | (splash_buf[31] << 8) | (splash_buf[32] << 16) | (splash_buf[33] << 24);
        
        if (bpp == 24 && comp == 0 && width == 640 && height == 480 && data_offset < (uint32_t)n) {
            row_size = ((width * 3 + 3) & ~3);
            pixels = &splash_buf[data_offset];
            for (y = 0; y < 480; y++) {
                src_y = 479 - y;
                row = pixels + (src_y * row_size);
                for (x = 0; x < 640; x++) {
                    b = row[x * 3 + 0];
                    g = row[x * 3 + 1];
                    r = row[x * 3 + 2];
                    /* Pack 24-bit RGB directly into a 32-bit integer.
                    The Framebuffer Shim will handle the 16-bit conversion natively! */
                    uint32_t col32 = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
                    fb_put_pixel(x, y, col32);
                }
            }
            bmp_ok = 1;
        }
    }
    
    if (!bmp_ok) {
        cx = FB_WIDTH / 2;
        w1 = strlen("StratOS") * 8 * 6;
        w2 = strlen("Starting StratOS...") * 6;
        w3 = strlen("Copyright 2026-2027 Neosoft") * 6;
        x1 = cx - (w1 / 2); x2 = cx - (w2 / 2); x3 = cx - (w3 / 2);
        font5x7_draw_string(x1, 100, "StratOS", 6, FB_BLUE);
        font5x7_draw_string(x2, 200, "Starting StratOS...", 1, FB_BLUE);
        font5x7_draw_string(x3, 430, "Copyright 2026-2027 Neosoft", 1, FB_DARK_GREY);
    }
    
    fb_flush();
    last = splash_sec();
    while (changes < 3) {
        cur = splash_sec();
        if (cur != last) { changes++; last = cur; }
    }
}

static void play_wav_file(const char *filename) {
    static uint8_t wav_buf[65536];
    int n = pen_read_file(filename, wav_buf, sizeof(wav_buf));
    if (n < 44) return;
    if (wav_buf[0] != 'R' || wav_buf[8] != 'W') return;
    uint32_t rate = wav_buf[24] | (wav_buf[25] << 8) | (wav_buf[26] << 16) | (wav_buf[27] << 24);
    int offset = 12;
    while (offset < n - 8) {
        if (wav_buf[offset] == 'd' && wav_buf[offset+1] == 'a' &&
            wav_buf[offset+2] == 't' && wav_buf[offset+3] == 'a') {
            uint32_t chunk_size = wav_buf[offset+4] | (wav_buf[offset+5] << 8) |
                                  (wav_buf[offset+6] << 16) | (wav_buf[offset+7] << 24);
            offset += 8;
            if (offset + chunk_size > (uint32_t)n) chunk_size = n - offset;
            extern void sb16_play_pcm(const uint8_t *pcm_data, uint32_t length, uint32_t rate);
            sb16_play_pcm(wav_buf + offset, chunk_size, rate);
            return;
        }
        uint32_t chunk_size = wav_buf[offset+4] | (wav_buf[offset+5] << 8) |
                              (wav_buf[offset+6] << 16) | (wav_buf[offset+7] << 24);
        offset += 8 + chunk_size;
        if (chunk_size % 2 != 0) offset++;
    }
}

static void gui_shutdown(void) {
    save_session();
    persist_settings();
    palette_fade_out(24);
    wm_redraw();
    fb_flush();
    
    fb_clear(FB_BLACK);
    int n = pen_read_file("SYSTEM/SHUT.BMP", splash_buf, sizeof(splash_buf));
    int bmp_ok = 0;
    if (n >= 54 && splash_buf[0] == 'B' && splash_buf[1] == 'M') {
        uint32_t data_offset = splash_buf[10] | (splash_buf[11] << 8) | (splash_buf[12] << 16) | (splash_buf[13] << 24);
        int32_t width  = splash_buf[18] | (splash_buf[19] << 8) | (splash_buf[20] << 16) | (splash_buf[21] << 24);
        int32_t height = splash_buf[22] | (splash_buf[23] << 8) | (splash_buf[24] << 16) | (splash_buf[25] << 24);
        uint16_t bpp   = splash_buf[28] | (splash_buf[29] << 8);
        uint32_t comp  = splash_buf[30] | (splash_buf[31] << 8) | (splash_buf[32] << 16) | (splash_buf[33] << 24);
        if (bpp == 24 && comp == 0 && width == 640 && height == 480 && data_offset < (uint32_t)n) {
            uint32_t row_size = ((width * 3 + 3) & ~3);
            uint8_t *pixels = &splash_buf[data_offset];
            for (int y = 0; y < 480; y++) {
                int src_y = 479 - y;
                uint8_t *row = pixels + (src_y * row_size);
                for (int x = 0; x < 640; x++) {
                    uint8_t b = row[x * 3 + 0];
                    uint8_t g = row[x * 3 + 1];
                    uint8_t r = row[x * 3 + 2];
                    uint32_t col32 = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
                    fb_put_pixel(x, y, col32);
                }
            }
            bmp_ok = 1;
        }
    }
    
    if (!bmp_ok) {
        const char *msg1 = "You can now safely";
        const char *msg2 = "turn off your PC.";
        int len1 = 0, len2 = 0;
        while (msg1[len1]) len1++;
        while (msg2[len2]) len2++;
        int scale = 2;
        int char_w = 6 * scale;
        int char_h = 8 * scale;
        int line_spacing = 8;
        int cx1 = (FB_WIDTH - (len1 * char_w)) / 2;
        int cx2 = (FB_WIDTH - (len2 * char_w)) / 2;
        int cy = (FB_HEIGHT - (char_h * 2 + line_spacing)) / 2;
        font5x7_draw_string(cx1, cy, msg1, scale, FB_WHITE);
        font5x7_draw_string(cx2, cy + char_h + line_spacing, msg2, scale, FB_WHITE);
    } else {
        const char *msg = "Shutting down...";
        int len = 0; while(msg[len]) len++;
        int cx = (FB_WIDTH - (len * 6)) / 2;
        font5x7_draw_string(cx, 430, msg, 1, FB_DARK_GREY);
    }
    
    fb_flush();
    palette_fade_in(24);
    speaker_off();
    if (hal_audio_get_name()[0] == 'S') {
        play_wav_file("MEDIA/WAV/SHUT.WAV");
    } else {
        speaker_note(392, 12000);
        speaker_note(262, 16000);
    }
    
    uint32_t start_time = now_ms();
    uint32_t duration_ms = 3000;
    while (now_ms() - start_time < duration_ms) {
        __asm__ volatile("hlt");
    }
    
    sb16_stop();
    palette_fade_out(24);
    fb_clear(FB_BLACK);
    fb_flush();
    
    outw(0x604, 0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    
    __asm__ volatile("cli");
    for (;;) __asm__ volatile("hlt");
}

static void shutdown_cb(wm_dlg_result_t res) {
    if (res == DLG_RES_YES) gui_shutdown();
}

static void ask_shutdown(void) {
    wm_popup_adv("Shut Down", "Really quit StratOS?", DLG_ICON_WARN, DLG_BTN_YES_NO, shutdown_cb);
}

static void sys_shutdown(void) {
    __asm__ volatile("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
    __asm__ volatile("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0xB004));
    __asm__ volatile("outw %0, %1" : : "a"((uint16_t)0x3400), "Nd"((uint16_t)0x4004));
    uint8_t status = 0x02;
    while (status & 0x02) {
        __asm__ volatile("inb %1, %0" : "=a"(status) : "Nd"((uint16_t)0x64));
    }
    __asm__ volatile("outb %0, %1" : : "a"((uint8_t)0xFE), "Nd"((uint16_t)0x64));
    __asm__ volatile("cli");
    for (;;) __asm__ volatile("hlt");
}

static void uint_to_str(uint32_t v, char *buf) {
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

static int str_ieq(const char *a, const char *b) {
    int i;
    for (i = 0; a[i] || b[i]; i++) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return 1;
}

static int str_eq(const char *a, const char *b) {
    int i;
    for (i = 0; a[i] || b[i]; i++) if (a[i] != b[i]) return 0;
    return 1;
}

static void str_copy(char *dst, int cap, const char *src) {
    int i;
    if (!dst || cap <= 0) return;
    if (!src) src = "";
    for (i = 0; i < cap - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

static void win9x_bevel_outset(int x, int y, int w, int h) {
    wm_fill_rect(x, y, w, 1, FB_WHITE);
    wm_fill_rect(x, y, 1, h, FB_WHITE);
    wm_fill_rect(x + 1, y + 1, w - 2, 1, FB_LIGHT_GREY);
    wm_fill_rect(x + 1, y + 1, 1, h - 2, FB_LIGHT_GREY);
    wm_fill_rect(x, y + h - 1, w, 1, FB_BLACK);
    wm_fill_rect(x + w - 1, y, 1, h, FB_BLACK);
    wm_fill_rect(x + 1, y + h - 2, w - 2, 1, FB_DARK_GREY);
    wm_fill_rect(x + w - 2, y + 1, 1, h - 2, FB_DARK_GREY);
}

static void win9x_bevel_inset(int x, int y, int w, int h) {
    wm_fill_rect(x, y, w, 1, FB_DARK_GREY);
    wm_fill_rect(x, y, 1, h, FB_DARK_GREY);
    wm_fill_rect(x + 1, y + 1, w - 2, 1, FB_BLACK);
    wm_fill_rect(x + 1, y + 1, 1, h - 2, FB_BLACK);
    wm_fill_rect(x, y + h - 1, w, 1, FB_WHITE);
    wm_fill_rect(x + w - 1, y, 1, h, FB_WHITE);
    wm_fill_rect(x + 1, y + h - 2, w - 2, 1, FB_LIGHT_GREY);
    wm_fill_rect(x + w - 2, y + 1, 1, h - 2, FB_LIGHT_GREY);
}

static uint8_t desk_col = 3;
static int watermark_on = 1;
static int saver_on = 1;
static int saver_timeout = 60;
static int sfx_on = 1;
static int activity = 1;
static int idle_sec = 0;
static int screen_off = 0;

/* ==========================================
 * THE VFS ANCHOR (Root-Locked File I/O)
 * Prevents CWD leakage when the File Manager
 * navigates into subdirectories.
 * ========================================== */
static int os_read_from_root(const char *path, void *buf, int max_len) {
    char old_cwd[64];
    int n;
    /* 1. Save the current working directory */
    pen_get_cwd(old_cwd, 64);
    
    /* 2. Anchor to the root directory */
    pen_chdir("/"); 
    
    /* 3. Strip leading slash from the target path if the user passed one */
    const char *target = path;
    if (target[0] == '/' || target[0] == '\\') target++;
    
    /* 4. Read the file (VFS first, PEN fallback) */
    n = vfs_read_file(target, buf, max_len);
    if (n <= 0) n = pen_read_file(target, buf, max_len); 
    
    /* 5. Restore the original CWD */
    pen_chdir(old_cwd);
    
    return n;
}

static int os_write_to_root(const char *path, const void *buf, int len) {
    char old_cwd[64];
    int n;
    pen_get_cwd(old_cwd, 64);
    pen_chdir("/");
    
    const char *target = path;
    if (target[0] == '/' || target[0] == '\\') target++;
    
    n = pen_write_file(target, buf, len);
    
    pen_chdir(old_cwd);
    return n;
}

static void persist_settings(void) {
    uint8_t cfg[18];
    int i;
    const char *wp = wallpaper_get_name();
    cfg[0] = desk_col;
    cfg[1] = (uint8_t)watermark_on;
    cfg[2] = (uint8_t)saver_on;
    cfg[3] = (uint8_t)saver_timeout;
    cfg[4] = (uint8_t)sfx_on;
    for (i = 0; i < 13; i++) {
        cfg[5 + i] = (wp && wp[i]) ? wp[i] : 0;
    }
    os_write_to_root("SYSTEM/DESKTOP.CFG", cfg, 18);
}

static void load_settings(void) {
    uint8_t cfg[18];
    int n = os_read_from_root("SYSTEM/DESKTOP.CFG", cfg, sizeof(cfg));
    if (n < 4) n = os_read_from_root("DESKTOP.CFG", cfg, sizeof(cfg)); 
    if (n >= 4) {
        desk_col = cfg[0];
        watermark_on = cfg[1] ? 1 : 0;
        saver_on = cfg[2] ? 1 : 0;
        saver_timeout = cfg[3];
        if (n >= 5) sfx_on = cfg[4] ? 1 : 0;
        if (saver_timeout < 10 || saver_timeout > 120) saver_timeout = 60;
        wm_set_desktop_color(desk_col);
        wm_set_watermark(watermark_on);
        wm_set_muted(!sfx_on);
        if (n >= 18) {
            char wp_name[13];
            int i;
            for (i = 0; i < 13; i++) wp_name[i] = cfg[5 + i];
            wp_name[12] = 0;
            if (wp_name[0]) wallpaper_load(wp_name);
        }
    }
}

static void sfx_play(int ev) {
    if (!sfx_on) return;
    if (hal_audio_get_name()[0] == 'S') {
        if (ev == WM_SFX_OPEN)       play_wav_file("MEDIA/WAV/POP.WAV");
        else if (ev == WM_SFX_CLOSE) play_wav_file("MEDIA/WAV/THUD.WAV");
        else if (ev == WM_SFX_CLICK) play_wav_file("MEDIA/WAV/CLICK1.WAV");
        else if (ev == WM_SFX_ERROR) play_wav_file("MEDIA/WAV/ERROR.WAV");
    } else {
        if (ev == WM_SFX_ERROR) speaker_note(200, 5000);
        else if (ev == WM_SFX_CLICK) speaker_note(1200, 500);
        else speaker_note(800, 1000);
    }
}

#define MODE_RUN 0
#define MODE_RENAME 1
#define MODE_SAVEAS 2
#define MODE_OPEN 3
#define MODE_NEW_FILE 4
#define MODE_WP_SAVE 5
#define MODE_WP_OPEN 6
#define MODE_OPEN_WITH 7

static char open_with_target[13]; /* Stores the file to be opened */

static int prompt_mode = MODE_RUN;
static int run_open = 0;
static char run_buf[64];
static int run_len = 0;

static void run_mru_callback(int item) {
    const char *text = run_mru_get(item);
    if (text) {
        int i = 0;
        while (text[i] && i < 60) {
            run_buf[i] = text[i];
            i++;
        }
        run_buf[i] = 0;
        run_len = i;
        wm_run_set_text(run_buf);
    }
}

static int is_ui_overlay_open(void) {
    return wm_menu_is_open() || wm_ctx_is_open() || wm_popup_menu_is_open() ||
           wm_dialog_active() || wm_about_is_open() || wm_help_is_open() || run_open;
}

static void prompt_for_notepad(int mode, const char *initial) {
    prompt_mode = mode;
    run_open = 1;
    run_len = 0;
    run_buf[0] = 0;
    wm_run_open((mode == MODE_SAVEAS || mode == MODE_WP_SAVE) ? "Save As" : "Open", initial);
}

static void app_calc(void);
static void app_piano(void);
static void app_help(void);
static void app_term(void);
static void fm_refresh(void);
static char fm_toupper(char c);

static int titlebar_ctx_win = -1;
static const char *tb_ctx_items[] = { "Restore", "Minimize", "Maximize", "Close" };

static int taskbar_ctx_win = -1;
static const char *taskbar_ctx_items[] = { "Close" };

static void taskbar_ctx_cb(int item) {
    if (taskbar_ctx_win < 0 || !wm_window_alive(taskbar_ctx_win)) return;
    if (item == 0) {
        wm_close(taskbar_ctx_win);
    }
    taskbar_ctx_win = -1;
}

static void titlebar_ctx_cb(int item) {
    if (titlebar_ctx_win < 0 || !wm_window_alive(titlebar_ctx_win)) return;
    if (item == 0) { if (wm_is_snapped(titlebar_ctx_win)) wm_restore_geom(titlebar_ctx_win); }
    else if (item == 1) { wm_minimize(titlebar_ctx_win); }
    else if (item == 2) { if (!wm_is_snapped(titlebar_ctx_win)) wm_snap(titlebar_ctx_win, 2); }
    else if (item == 3) { wm_close(titlebar_ctx_win); }
    titlebar_ctx_win = -1;
}

static const char *desk_ctx_items[] = { "Refresh", "Open Terminal", "Find Files...", "Strat3D" };

static void desktop_ctx_cb(int item) {
    if (item == 0) wm_repaint_all();
    else if (item == 1) app_term();
    else if (item == 2) find_launch();
    else if (item == 3) strat3d_launch();
}

/* Scratch buffer for interacting with the TAPIoca Clipboard */
static char clip_scratch[4096];

static void clipboard_copy_from_term(void) { 
    term_copy_sel(clip_scratch, sizeof(clip_scratch)); 
    tapioca_clipboard_set_text(clip_scratch);
}

static void clipboard_paste_to_term(void) { 
    if (tapioca_clipboard_get_text(clip_scratch, sizeof(clip_scratch))) {
        for (int i = 0; clip_scratch[i]; i++) term_handle_char(clip_scratch[i]); 
    }
}

static void clipboard_paste_to_notepad(void) { 
    if (tapioca_clipboard_get_text(clip_scratch, sizeof(clip_scratch))) {
        notepad_paste(clip_scratch); 
    }
}

static void clipboard_paste_to_runbox(void) {
    if (tapioca_clipboard_get_text(clip_scratch, sizeof(clip_scratch))) {
        for (int i = 0; clip_scratch[i] && run_len < 60; i++) {
            if (clip_scratch[i] >= ' ' && clip_scratch[i] != '\n' && clip_scratch[i] != '\r')
                run_buf[run_len++] = clip_scratch[i];
        }
        run_buf[run_len] = 0;
        wm_run_set_text(run_buf);
    }
}

static const uint16_t pfreq[61] = {
    65,  69,  73,  78,  82,  87,  92,  98, 104, 110, 117, 123,
    131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247,
    262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
    523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988,
    1047,1109,1175,1245,1319,1397,1480,1568,1661,1760,1865,1976,
    2093
};

static const char *note_nm[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

static int pm_win = -1;
static void pm_close_cb(void) { pm_win = -1; }
static int pm_note = -1;
static int pm_src = 0;
static int pm_mouse_down = 0;
static int white_note[36];

static int is_black(int n) { int m = n % 12; return (m==1||m==3||m==6||m==8||m==10); }

static void note_name(int n, char *buf) {
    const char *s = note_nm[n % 12];
    int i = 0;
    while (s[i]) { buf[i] = s[i]; i++; }
    buf[i++] = (char)('2' + n / 12);
    buf[i] = 0;
}

static void piano_on(int n, int src) {
    if (n < 0 || n > 60) return;
    if (pm_note == n && pm_src == src) return;
    pm_note = n; pm_src = src;
    speaker_on(pfreq[n]);
    wm_touch(pm_win);
}

static void piano_off_src(int src) {
    if (pm_src != src) return;
    speaker_off();
    pm_note = -1; pm_src = 0;
    wm_touch(pm_win);
}

static int piano_key_at(int x, int y) {
    int n, widx = 0, bx;
    if (y >= 20 && y < 74) {
        for (n = 0; n < 61; n++) {
            if (!is_black(n)) { widx++; continue; }
            bx = 8 + widx * 10 - 3;
            if (x >= bx && x < bx + 6) return n;
        }
    }
    if (y >= 20 && y < 110) {
        int w = (x - 8) / 10;
        if (w < 0) w = 0;
        if (w > 35) w = 35;
        return white_note[w];
    }
    return -1;
}

static void piano_paint(int win, int x, int y, int w, int h) {
    int n, widx = 0, bx;
    char buf[8];
    (void)win; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_draw_text(x + 6, y + 4, "Speaker Piano", FB_BLACK);
    if (pm_note >= 0) { note_name(pm_note, buf); wm_draw_text(x + w - 40, y + 4, buf, FB_BLUE); }
    else wm_draw_text(x + w - 40, y + 4, "---", FB_DARK_GREY);
    for (n = 0; n < 61; n++) {
        int kx, pressed;
        if (is_black(n)) continue;
        white_note[widx] = n;
        kx = x + 8 + widx * 10;
        pressed = (pm_note == n);
        wm_fill_rect(kx, y + 20, 10, 90, pressed ? FB_LIGHT_GREY : FB_WHITE);
        wm_fill_rect(kx, y + 20, 1, 90, FB_DARK_GREY);
        wm_fill_rect(kx + 9, y + 20, 1, 90, FB_BLACK);
        wm_fill_rect(kx, y + 109, 10, 1, FB_BLACK);
        if (pressed) wm_fill_rect(kx + 1, y + 20, 8, 3, FB_DARK_GREY);
        widx++;
    }
    widx = 0;
    for (n = 0; n < 61; n++) {
        int pressed;
        if (!is_black(n)) { widx++; continue; }
        bx = x + 8 + widx * 10 - 3;
        pressed = (pm_note == n);
        wm_fill_rect(bx, y + 20, 6, 54, pressed ? FB_DARK_GREY : FB_BLACK);
        if (!pressed) wm_fill_rect(bx, y + 20, 1, 54, FB_DARK_GREY);
        wm_fill_rect(bx, y + 73, 6, 1, FB_BLACK);
    }
    wm_draw_text(x + 8, y + 116, "Mouse holds keys; z-row C3, q-row C4", FB_DARK_GREY);
}

static void piano_input(int win, int ev, int x, int y) {
    int n;
    (void)win;
    if (ev == WM_EV_DOWN) { pm_mouse_down = 1; n = piano_key_at(x, y); if (n >= 0) piano_on(n, 1); }
    else if (ev == WM_EV_MOVE) { if (!pm_mouse_down) return; n = piano_key_at(x, y); if (n >= 0) piano_on(n, 1); else piano_off_src(1); }
    else if (ev == WM_EV_UP) { pm_mouse_down = 0; piano_off_src(1); }
}

static void app_piano(void) {
    int n, widx = 0;
    if (wm_window_alive(pm_win)) { wm_focus(pm_win); return; }
    for (n = 0; n < 61; n++) if (!is_black(n)) white_note[widx++] = n;
    pm_win = wm_create_window("Piano", 120, 300, 380, 150);
    wm_set_close_handler(pm_win, pm_close_cb);
    wm_set_content_handler(pm_win, piano_paint);
    wm_set_input_handler(pm_win, piano_input);
}

#define CALC_SCALE 10000LL
static int calc_win = -1;
static void calc_close_cb(void) { calc_win = -1; }
static int calc_btn[20];
static char calc_entry[16];
static char calc_disp[24];
static long long calc_acc = 0;
static int calc_op = 0;
static int calc_new = 1;

static const char *calc_labels[20] = {
    "C","+/-","%","/", "7","8","9","*", "4","5","6","-", "1","2","3","+", "0",".","=","B"
};

static long long calc_parse(const char *s) {
    long long v = 0, scale = 1;
    int neg = 0, frac = 0, fd = 0, i = 0;
    if (s[i] == '-') { neg = 1; i++; }
    for (; s[i]; i++) {
        if (s[i] == '.') { frac = 1; continue; }
        if (s[i] < '0' || s[i] > '9') continue;
        if (!frac) v = v * 10 + (s[i] - '0');
        else if (fd < 4) { v = v * 10 + (s[i] - '0'); fd++; scale *= 10; }
    }
    v *= (CALC_SCALE / scale);
    return neg ? -v : v;
}

static void calc_fmt(long long v, char *out) {
    char tmp[24];
    long long ip, fp;
    int n = 0, i, j;
    if (v < 0) { out[n++] = '-'; v = -v; }
    ip = v / CALC_SCALE; fp = v % CALC_SCALE;
    j = 0;
    if (ip == 0) tmp[j++] = '0';
    while (ip) { tmp[j++] = (char)('0' + (int)(ip % 10)); ip /= 10; }
    for (i = j - 1; i >= 0; i--) out[n++] = tmp[i];
    if (fp) {
        out[n++] = '.';
        j = 0;
        for (i = 0; i < 4; i++) { fp *= 10; tmp[j++] = (char)('0' + (int)(fp / CALC_SCALE)); fp %= CALC_SCALE; }
        while (j > 1 && tmp[j - 1] == '0') j--;
        for (i = 0; i < j; i++) out[n++] = tmp[i];
    }
    out[n] = 0;
}

static void calc_sync_disp(void) {
    int i;
    if (calc_new) calc_fmt(calc_acc, calc_disp);
    else { for (i = 0; calc_entry[i] && i < 23; i++) calc_disp[i] = calc_entry[i]; calc_disp[i] = 0; }
}

static void calc_clear(void) {
    calc_entry[0] = 0; calc_disp[0] = '0'; calc_disp[1] = 0;
    calc_acc = 0; calc_op = 0; calc_new = 1;
    wm_touch(calc_win);
}

static void calc_digit(char c) {
    int l = 0;
    if (calc_new) { calc_entry[0] = 0; calc_new = 0; }
    while (calc_entry[l]) l++;
    if (l < 14) { calc_entry[l++] = c; calc_entry[l] = 0; }
    calc_sync_disp(); wm_touch(calc_win);
}

static void calc_dot(void) {
    int l = 0;
    if (calc_new) { calc_entry[0] = '0'; calc_entry[1] = 0; calc_new = 0; }
    while (calc_entry[l]) { if (calc_entry[l] == '.') return; l++; }
    if (l < 14) { calc_entry[l++] = '.'; calc_entry[l] = 0; }
    calc_sync_disp(); wm_touch(calc_win);
}

static void calc_bs(void) {
    int l = 0;
    if (calc_new) return;
    while (calc_entry[l]) l++;
    if (l > 0) { calc_entry[l - 1] = 0; if (l - 1 == 0) calc_new = 1; }
    calc_sync_disp(); wm_touch(calc_win);
}

static void calc_neg(void) {
    int l = 0, i;
    while (calc_entry[l]) l++;
    if (calc_entry[0] == '-') {
        for (i = 0; calc_entry[i + 1]; i++) calc_entry[i] = calc_entry[i + 1];
        calc_entry[i] = 0;
    } else if (l < 14) {
        for (i = l; i >= 0; i--) calc_entry[i + 1] = calc_entry[i];
        calc_entry[0] = '-';
    }
    calc_new = 0; calc_sync_disp(); wm_touch(calc_win);
}

static void calc_pct(void) {
    long long v = calc_parse(calc_entry) / 100;
    calc_fmt(v, calc_entry);
    calc_new = 0; calc_sync_disp(); wm_touch(calc_win);
}

static void calc_apply(void) {
    long long b = calc_parse(calc_entry);
    long long r = b;
    if (calc_op == 1) r = calc_acc + b;
    else if (calc_op == 2) r = calc_acc - b;
    else if (calc_op == 3) r = calc_acc * b / CALC_SCALE;
    else if (calc_op == 4) {
        if (b == 0) {
            calc_disp[0]='E'; calc_disp[1]='R'; calc_disp[2]='R'; calc_disp[3]=0;
            calc_entry[0]=0; calc_acc=0; calc_op=0; calc_new=1;
            wm_touch(calc_win); return;
        }
        r = calc_acc * CALC_SCALE / b;
    }
    calc_acc = r;
    calc_fmt(r, calc_entry);
    calc_op = 0; calc_new = 1;
    calc_sync_disp(); wm_touch(calc_win);
}

static void calc_set_op(int op) {
    if (!calc_new) { if (calc_op) calc_apply(); else calc_acc = calc_parse(calc_entry); }
    calc_op = op; calc_new = 1;
    calc_sync_disp(); wm_touch(calc_win);
}

static void calc_equals(void) {
    if (calc_op) calc_apply();
    else { calc_acc = calc_parse(calc_entry); calc_new = 1; calc_sync_disp(); }
    wm_touch(calc_win);
}

static void calc_paint(int win, int x, int y, int w, int h) {
    int l = 0;
    (void)win; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    win9x_bevel_outset(x, y, w, h);
    win9x_bevel_inset(x + 6, y + 6, w - 12, 24);
    wm_fill_rect(x + 8, y + 8, w - 16, 20, FB_WHITE);
    while (calc_disp[l]) l++;
    wm_draw_text(x + w - 10 - l * 6, y + 14, calc_disp, FB_BLACK);
}

static void calc_press(int i) {
    switch (i) {
        case 0: calc_clear(); break;
        case 1: calc_neg(); break;
        case 2: calc_pct(); break;
        case 3: calc_set_op(4); break;
        case 7: calc_set_op(3); break;
        case 11: calc_set_op(2); break;
        case 15: calc_set_op(1); break;
        case 17: calc_dot(); break;
        case 18: calc_equals(); break;
        case 19: calc_bs(); break;
        default: calc_digit(calc_labels[i][0]); break;
    }
}

static void app_calc(void) {
    int r, c, i = 0;
    if (wm_window_alive(calc_win)) { wm_focus(calc_win); return; }
    calc_win = wm_create_window("Calculator", 430, 60, 200, 236);
    wm_set_close_handler(calc_win, calc_close_cb);
    wm_set_content_handler(calc_win, calc_paint);
    for (r = 0; r < 5; r++) for (c = 0; c < 4; c++) {
        calc_btn[i] = wm_add_button(calc_win, 6 + c * 48, 46 + r * 34, 44, 30, calc_labels[i]);
        i++;
    }
    calc_clear();
}

static int hm_win = -1;
static void hm_close_cb(void) { hm_win = -1; }
static int hm_list = -1;
static int hm_topic = 0;

static const char *hm_topics[8] = {
    "Getting started","Keyboard","Mouse","Files & disk","Notepad","Paint","Control Panel","About StratOS"
};

static const char *hm_text[8][8] = {
    { "START opens the app menu.","Desktop icons launch FILES,","PAINT and TERMINAL.","Ctrl-D clears the desktop;","press it again to restore.","F1 shows the key guide.","F2 opens the piano.","" },
    { "Alt-Tab cycles windows.","Alt-F4 closes focused window.","Ctrl-D show / restore desktop.","Alt-R opens the Run box.","Ctrl-C / Ctrl-V copy & paste.","F2 opens the Speaker Piano.","Escape closes boxes & menus.","" },
    { "Left-drag title bar moves.","Alt-drag moves from the body.","Drag to left/right edge snaps","to half screen; top edge","maximizes. Grip resizes.","Min / max / close boxes sit","at the title bar's right.","" },
    { "Arrows move the selection.","Enter opens, Backspace goes up.","Home / End jump to the ends.","The list scrolls when full.","Right-click for file actions.","Double-click opens an item.","Settings live in DESKTOP.CFG.","" },
    { "Plain text, wraps at width.","Ctrl-S saves, Ctrl-O opens,","Ctrl-N starts a fresh sheet.","Arrows and Home/End move.","A red star means unsaved.","Click places the cursor.","","" },
    { "Full 256-color VESA canvas.","Tools: PEN, ERASE, FILL.","Pick from 216 VESA colors.","Click CLEAR to wipe canvas.","SAVE exports a 24-bit BMP.","","","" },
    { "Listbox sets the wallpaper.","Swatches recolour the desktop.","WATERMARK toggles signature.","SAVER plus slider set the","idle fade timeout.","SOUNDS mutes the speaker.","Every choice persists to disk.","" },
    { "StratOS, beyond the stratOSphere..","Copyright 2026-2027 Neosoft.","Built by Dev.","Layered glass compositor,","VESA VBE 2.0 LFB,","remembering desktop.","","" }
};

static void hm_paint(int win, int x, int y, int w, int h) {
    int i;
    (void)win; (void)w; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_draw_text(x + 140, y + 6, hm_topics[hm_topic], FB_BLUE);
    for (i = 0; i < 8; i++)
        if (hm_text[hm_topic][i][0])
            wm_draw_text(x + 140, y + 22 + i * 12, hm_text[hm_topic][i], FB_BLACK);
}

static void hm_widget(int wid, int value) { (void)wid; hm_topic = value; wm_touch(hm_win); }

static void app_help(void) {
    int i;
    if (wm_window_alive(hm_win)) { wm_focus(hm_win); return; }
    hm_win = wm_create_window("StratOS Help", 150, 70, 400, 240);
    wm_set_close_handler(hm_win, hm_close_cb);
    wm_set_content_handler(hm_win, hm_paint);
    hm_list = wm_add_listbox(hm_win, 8, 18, 124, 200, WM_ANCHOR_TL, hm_widget);
    for (i = 0; i < 8; i++) wm_listbox_set(hm_list, i, hm_topics[i]);
    wm_listbox_set_count(hm_list, 8);
}

#define FM_MAX       64
#define FM_ROW_H     10
#define FM_MENU_H    14
#define FM_TOOLBAR_H 26
#define FM_STAT_H    12
#define FM_SB_W      14

static char fm_display_names[FM_MAX][64];
static int fm_win = -1;
static void fm_close_cb(void) { fm_win = -1; }
static int fm_body_w = 0, fm_body_h = 0;
static int fm_menu_open = -1;
static char fm_names[FM_MAX][13];
static uint8_t fm_attrs[FM_MAX];
static int fm_count = 0;
static int fm_sel = -1;
static int fm_top = 0;
static uint32_t fm_last_ms = 0;
static int fm_last_row = -1;
static char fm_cwd[64];
static int fm_btn_up = -1, fm_btn_refresh = -1, fm_btn_disk = -1;
static int fm_sb_drag = 0, fm_sb_drag_y = 0, fm_sb_drag_top = 0;
static uint8_t dup_buf[1048576];
static uint8_t fm_io_buf[1048576];
static char fm_clip_name[13];
static char fm_clip_dir[64];
static int  fm_clip_len = -1;
static int  fm_clip_cut = 0;
static int  fm_size_idx = -2;
static int  fm_size_val = -1;
static char fm_size_dir[64];
static int fm_pending_delete = -1;
static uint32_t fm_size_cache[FM_MAX];
static uint8_t  fm_size_cached[FM_MAX];

static const char *const fm_menu_file_items[3]  = { "New...", "Open", "Properties" };
static const char *const fm_menu_edit_items[4]  = { "Cut", "Copy", "Paste", "Delete" };
static const char *const fm_menu_about_items[2] = { "Help Manual", "About StratOS" };

#define MAX_ASSOCS 32
#define APP_NOTEPAD     1
#define APP_VIEWER      2
#define APP_MEDIAPLAYER 3
#define APP_FONTVIEW    4
#define APP_WRITEPAD    5
#define APP_HAX         6

typedef struct {
    char ext[8];
    int app_id;
} file_assoc_t;

static file_assoc_t g_assocs[MAX_ASSOCS];
static int g_assoc_count = 0;

static void load_associations(void) {
    uint8_t buf[1024];
    int n = os_read_from_root("SYSTEM/ASSOC.CFG", buf, sizeof(buf) - 1);
    if (n <= 0) {
        strat_strncpy(g_assocs[0].ext, "TXT", 8); g_assocs[0].app_id = APP_NOTEPAD;
        strat_strncpy(g_assocs[1].ext, "BMP", 8); g_assocs[1].app_id = APP_VIEWER;
        strat_strncpy(g_assocs[2].ext, "WAV", 8); g_assocs[2].app_id = APP_MEDIAPLAYER;
        strat_strncpy(g_assocs[3].ext, "PSF", 8); g_assocs[3].app_id = APP_FONTVIEW;
        strat_strncpy(g_assocs[4].ext, "SFN", 8); g_assocs[4].app_id = APP_FONTVIEW;
        strat_strncpy(g_assocs[5].ext, "WRP", 8); g_assocs[5].app_id = APP_WRITEPAD;
        g_assoc_count = 6;
        return;
    }
    buf[n] = 0;
    int i = 0, line_start = 0;
    g_assoc_count = 0;
    while (i <= n && g_assoc_count < MAX_ASSOCS) {
        if (buf[i] == '\n' || buf[i] == '\r' || i == n) {
            int eq = -1;
            for (int j = line_start; j < i; j++) {
                if (buf[j] == '=') { eq = j; break; }
            }
            if (eq > line_start && eq < i) {
                int ext_len = eq - line_start;
                if (ext_len > 7) ext_len = 7;
                for (int k = 0; k < ext_len; k++) {
                    char c = buf[line_start + k];
                    if (c >= 'a' && c <= 'z') c -= 32;
                    g_assocs[g_assoc_count].ext[k] = c;
                }
                g_assocs[g_assoc_count].ext[ext_len] = 0;
                char app_name[32];
                int app_start = eq + 1;
                int app_len = i - app_start;
                while (app_len > 0 && (buf[app_start + app_len - 1] == '\r' || buf[app_start + app_len - 1] == '\n' || buf[app_start + app_len - 1] == ' ')) app_len--;
                if (app_len > 31) app_len = 31;
                for(int k=0; k<app_len; k++) app_name[k] = buf[app_start+k];
                app_name[app_len] = 0;
                if (str_eq(app_name, "notepad")) g_assocs[g_assoc_count].app_id = APP_NOTEPAD;
                else if (str_eq(app_name, "viewer")) g_assocs[g_assoc_count].app_id = APP_VIEWER;
                else if (str_eq(app_name, "mediaplayer")) g_assocs[g_assoc_count].app_id = APP_MEDIAPLAYER;
                else if (str_eq(app_name, "fontview")) g_assocs[g_assoc_count].app_id = APP_FONTVIEW;
                else if (str_eq(app_name, "writepad")) g_assocs[g_assoc_count].app_id = APP_WRITEPAD;
                else g_assocs[g_assoc_count].app_id = APP_HAX;
                g_assoc_count++;
            }
            line_start = i + 1;
        }
        i++;
    }
}

static int get_assoc_app(const char *filename) {
    int l = 0;
    while (filename[l]) l++;
    int dot = -1;
    for (int i = l - 1; i >= 0; i--) {
        if (filename[i] == '.') { dot = i; break; }
    }
    if (dot < 0 || dot == l - 1) return APP_HAX;
    char ext[8];
    int ext_len = l - (dot + 1);
    if (ext_len > 7) ext_len = 7;
    for (int i = 0; i < ext_len; i++) {
        char c = filename[dot + 1 + i];
        if (c >= 'a' && c <= 'z') c -= 32;
        ext[i] = c;
    }
    ext[ext_len] = 0;
    for (int i = 0; i < g_assoc_count; i++) {
        if (str_eq(g_assocs[i].ext, ext)) {
            return g_assocs[i].app_id;
        }
    }
    return APP_HAX;
}

static int fm_has_up(void)     { return (fm_cwd[1] != 0); }
static int fm_disp_count(void) { return fm_count + (fm_has_up() ? 1 : 0); }
static int fm_disp_of_sel(void){ return fm_has_up() ? fm_sel + 1 : fm_sel; }

static void fm_list_rect(int *lx, int *ly, int *lw, int *lh) {
    *lx = 2;
    *ly = FM_MENU_H + FM_TOOLBAR_H;
    *lw = fm_body_w - 4;
    *lh = fm_body_h - FM_MENU_H - FM_TOOLBAR_H - FM_STAT_H;
    if (*lw < 0) *lw = 0;
    if (*lh < 0) *lh = 0;
}

static int fm_vis_rows(void) {
    int lx, ly, lw, lh, r;
    fm_list_rect(&lx, &ly, &lw, &lh);
    r = (lh - 8) / FM_ROW_H;
    return (r < 1) ? 1 : r;
}

static int fm_max_top(void) {
    int m = fm_disp_count() - fm_vis_rows();
    return (m < 0) ? 0 : m;
}

static void fm_clamp_view(void) {
    int mt = fm_max_top(), d;
    if (fm_top > mt) fm_top = mt;
    if (fm_top < 0) fm_top = 0;
    d = fm_disp_of_sel();
    if (d >= 0) {
        if (d < fm_top) fm_top = d;
        if (d >= fm_top + fm_vis_rows()) fm_top = d - fm_vis_rows() + 1;
    }
    if (fm_top > mt) fm_top = mt;
    if (fm_top < 0) fm_top = 0;
}

static void fm_size_invalidate(void) {
    fm_size_idx = -2; fm_size_val = -1; fm_size_dir[0] = 0;
}

static int fm_file_size(int idx) {
    int n;
    if (idx < 0 || idx >= fm_count) return -1;
    if (fm_attrs[idx] & PEN_ATTR_DIRECTORY) return -1;
    if (fm_size_cached[idx]) return (int)fm_size_cache[idx];
    n = vfs_read_file(fm_names[idx], fm_io_buf, (int)sizeof(fm_io_buf));
    if (n < 0) return -1;
    fm_size_cache[idx] = (uint32_t)n;
    fm_size_cached[idx] = 1;
    return n;
}

static void fm_size_text(int idx, char *out, int cap) {
    char num[16];
    int n, p = 0, i;
    const char *tail;
    n = fm_file_size(idx);
    if (n < 0) { str_copy(out, cap, "size unknown"); return; }
    uint_to_str((uint32_t)n, num);
    for (i = 0; num[i] && p < cap - 12; i++) out[p++] = num[i];
    tail = (n >= (int)sizeof(fm_io_buf)) ? "+ bytes" : " bytes";
    while (*tail && p < cap - 1) out[p++] = *tail++;
    out[p] = 0;
}

static int fm_stricmp(const char *a, const char *b) {
    while (*a && *b) {
        char ca = fm_toupper(*a);
        char cb = fm_toupper(*b);
        if (ca != cb) return (int)ca - (int)cb;
        a++; b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static void fm_refresh(void) {
    pen_get_cwd(fm_cwd, sizeof(fm_cwd));
    for (int i = 0; i < FM_MAX; i++) fm_size_cached[i] = 0;
    fm_count = pen_dir(fm_names, fm_display_names, fm_attrs, FM_MAX);
    if (fm_count < 0) fm_count = 0;
    if (fm_count > FM_MAX) fm_count = FM_MAX;
    
    int clean_count = 0;
    for (int i = 0; i < fm_count; i++) {
        if (fm_names[i][0] == '.' && (fm_names[i][1] == ' ' || fm_names[i][1] == '.')) continue;
        if (i != clean_count) {
            int k;
            for(k = 0; k < 13; k++) fm_names[clean_count][k] = fm_names[i][k];
            for(k = 0; k < 64; k++) fm_display_names[clean_count][k] = fm_display_names[i][k];
            fm_attrs[clean_count] = fm_attrs[i];
        }
        clean_count++;
    }
    fm_count = clean_count;
    
    for (int i = 0; i < fm_count - 1; i++) {
        for (int j = 0; j < fm_count - i - 1; j++) {
            int swap = 0;
            int dir_j = (fm_attrs[j] & 0x10) ? 1 : 0;
            int dir_j1 = (fm_attrs[j+1] & 0x10) ? 1 : 0;
            if (dir_j < dir_j1) swap = 1;
            else if (dir_j == dir_j1 && fm_stricmp(fm_display_names[j], fm_display_names[j+1]) > 0) swap = 1;
            if (swap) {
                char tmp_name[13]; char tmp_disp[64]; uint8_t tmp_attr; int k;
                for(k = 0; k < 13; k++) tmp_name[k] = fm_names[j][k];
                for(k = 0; k < 13; k++) fm_names[j][k] = fm_names[j+1][k];
                for(k = 0; k < 13; k++) fm_names[j+1][k] = tmp_name[k];
                for(k = 0; k < 64; k++) tmp_disp[k] = fm_display_names[j][k];
                for(k = 0; k < 64; k++) fm_display_names[j][k] = fm_display_names[j+1][k];
                for(k = 0; k < 64; k++) fm_display_names[j+1][k] = tmp_disp[k];
                tmp_attr = fm_attrs[j]; fm_attrs[j] = fm_attrs[j+1]; fm_attrs[j+1] = tmp_attr;
            }
        }
    }
    if (fm_sel >= fm_count) fm_sel = fm_count - 1;
    fm_size_invalidate();
    fm_clamp_view();
    if (wm_window_alive(fm_win)) wm_touch(fm_win);
}

static void fm_goto_dir(const char *name) {
    pen_chdir(name);
    fm_sel = -1; fm_top = 0; fm_last_row = -1;
    fm_refresh();
}

static int name_is_txt(const char *n) {
    int l = 0; while (n[l]) l++;
    return (l > 4 && n[l-4]=='.' && (n[l-3]=='T'||n[l-3]=='t') && (n[l-2]=='X'||n[l-2]=='x') && (n[l-1]=='T'||n[l-1]=='t'));
}

static int name_is_bmp(const char *n) {
    int l = 0; while (n[l]) l++;
    return (l > 4 && n[l-4]=='.' && (n[l-3]=='B'||n[l-3]=='b') && (n[l-2]=='M'||n[l-2]=='m') && (n[l-1]=='P'||n[l-1]=='p'));
}

static int name_is_wav(const char *n) {
    int l = 0; while (n[l]) l++;
    return (l > 4 && n[l-4]=='.' && (n[l-3]=='W'||n[l-3]=='w') && (n[l-2]=='A'||n[l-2]=='a') && (n[l-1]=='V'||n[l-1]=='v'));
}

static int name_is_font(const char *n) {
    int l = 0; char e1, e2, e3;
    while (n[l]) l++;
    if (l <= 4 || n[l-4] != '.') return 0;
    e1 = n[l-3]; e2 = n[l-2]; e3 = n[l-1];
    if (e1 >= 'a' && e1 <= 'z') e1 -= 32;
    if (e2 >= 'a' && e2 <= 'z') e2 -= 32;
    if (e3 >= 'a' && e3 <= 'z') e3 -= 32;
    if (e1=='F' && e2=='N' && e3=='T') return 1;
    if (e1=='P' && e2=='S' && e3=='F') return 1;
    if (e1=='S' && e2=='F' && e3=='N') return 1;
    return 0;
}

static const char *fm_type_name(int idx) {
    const char *n;
    if (idx < 0) return "Parent folder";
    if (fm_attrs[idx] & PEN_ATTR_DIRECTORY) return "Folder";
    n = fm_names[idx];
    if (name_is_txt(n))  return "Text document";
    if (name_is_bmp(n))  return "Bitmap image";
    if (name_is_wav(n))  return "Wave audio";
    if (name_is_font(n)) return "Screen font";
    return "Program / data";
}

static void fm_open(int row) {
    const char *n;
    if (row < 0) { if (fm_has_up()) fm_goto_dir(".."); return; }
    if (row >= fm_count) return;
    n = fm_names[row];
    if (fm_attrs[row] & PEN_ATTR_DIRECTORY) { fm_goto_dir(n); return; }
    wm_set_busy(1);
    int app = get_assoc_app(n);
    if (app == APP_NOTEPAD) notepad_load(n);
    else if (app == APP_VIEWER) viewer_launch(n);
    else if (app == APP_MEDIAPLAYER) mediaplayer_launch(n);
    else if (app == APP_FONTVIEW) fontview_launch();
    else if (app == APP_WRITEPAD) writepad_load(n);
    else { hax_launch(n); }
    wm_set_busy(0);
}

static void fm_delete_cb(wm_dlg_result_t res) {
    int idx = fm_pending_delete;
    fm_pending_delete = -1;
    if (res != DLG_RES_YES) return;
    if (idx < 0 || idx >= fm_count) return;
    pen_delete_file(fm_names[idx]);
    fm_refresh();
}

static void fm_ask_delete(int idx) {
    char msg[96];
    int i, p = 0;
    const char *pre = "Delete ";
    if (idx < 0 || idx >= fm_count) return;
    while (*pre && p < 80) msg[p++] = *pre++;
    for (i = 0; fm_names[idx][i] && p < 88; i++) msg[p++] = fm_names[idx][i];
    msg[p++] = '?'; msg[p] = 0;
    fm_pending_delete = idx;
    wm_popup_adv("Confirm Delete", msg, DLG_ICON_WARN, DLG_BTN_YES_NO, fm_delete_cb);
}

static void fm_do_copy(int cut) {
    int n;
    if (fm_sel < 0 || fm_sel >= fm_count) return;
    if (fm_attrs[fm_sel] & PEN_ATTR_DIRECTORY) {
        wm_popup_adv("Copy", "Folders cannot be copied yet.", DLG_ICON_INFO, DLG_BTN_OK, 0); return;
    }
    n = vfs_read_file(fm_names[fm_sel], dup_buf, (int)sizeof(dup_buf));
    if (n < 0) { wm_popup_adv("Copy", "Could not read the selected file.", DLG_ICON_ERR, DLG_BTN_OK, 0); return; }
    if (n >= (int)sizeof(dup_buf)) { wm_popup_adv("Copy", "File exceeds the 1MB file clipboard.", DLG_ICON_WARN, DLG_BTN_OK, 0); return; }
    fm_clip_len = n; fm_clip_cut = cut;
    str_copy(fm_clip_name, sizeof(fm_clip_name), fm_names[fm_sel]);
    str_copy(fm_clip_dir, sizeof(fm_clip_dir), fm_cwd);
    if (wm_window_alive(fm_win)) wm_touch(fm_win);
}

static void fm_do_paste(void) {
    char dst[13];
    int i, j = 0, same_dir;
    if (fm_clip_len < 0 || !fm_clip_name[0]) return;
    same_dir = str_eq(fm_clip_dir, fm_cwd);
    if (same_dir) {
        for (i = 0; i < 5 && fm_clip_name[i] && fm_clip_name[i] != '.'; i++) dst[j++] = fm_clip_name[i];
        dst[j++] = 'C'; dst[j++] = 'P'; dst[j++] = 'Y';
        const char *dot = 0;
        for (i = 0; fm_clip_name[i]; i++) if (fm_clip_name[i] == '.') dot = &fm_clip_name[i];
        if (dot) for (i = 0; dot[i] && j < 12; i++) dst[j++] = dot[i];
        dst[j] = 0;
    } else {
        str_copy(dst, sizeof(dst), fm_clip_name);
    }
    pen_write_file(dst, dup_buf, fm_clip_len);
    if (fm_clip_cut && same_dir) {
        pen_delete_file(fm_clip_name);
        fm_clip_cut = 0; fm_clip_len = -1; fm_clip_name[0] = 0;
    }
    fm_refresh();
}

static void fm_show_properties(void) {
    char msg[192]; char sz[32];
    int p = 0, i; const char *s;
    if (fm_sel < 0 && !fm_has_up()) return;
    s = (fm_sel < 0) ? ".." : fm_display_names[fm_sel];
    for (i = 0; s[i] && p < 40; i++) msg[p++] = s[i];
    msg[p++] = '\n';
    s = "Type: "; while (*s && p < 150) msg[p++] = *s++;
    s = fm_type_name(fm_sel); while (*s && p < 150) msg[p++] = *s++;
    msg[p++] = '\n';
    if (fm_sel >= 0 && !(fm_attrs[fm_sel] & PEN_ATTR_DIRECTORY)) {
        s = "Size: "; while (*s && p < 150) msg[p++] = *s++;
        fm_size_text(fm_sel, sz, sizeof(sz));
        for (i = 0; sz[i] && p < 170; i++) msg[p++] = sz[i];
        msg[p++] = '\n';
    }
    s = "Location: "; while (*s && p < 150) msg[p++] = *s++;
    for (i = 0; fm_cwd[i] && p < 188; i++) msg[p++] = fm_cwd[i];
    msg[p] = 0;
    wm_popup_adv("Properties", msg, DLG_ICON_INFO, DLG_BTN_OK, 0);
}

static int diskprops_win = -1;
static void diskprops_close_cb(void) { diskprops_win = -1; }
static uint32_t dp_total_bytes = 0, dp_free_bytes = 0;

static void diskprops_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    uint32_t used_bytes = dp_total_bytes - dp_free_bytes;
    uint32_t total_mb = dp_total_bytes / (1024 * 1024);
    uint32_t used_mb = used_bytes / (1024 * 1024);
    uint32_t free_mb = dp_free_bytes / (1024 * 1024);
    
    wm_draw_text(x + 10, y + 10, "Local Disk (C:)", FB_BLACK);
    
    int bar_x = x + 10, bar_y = y + 30, bar_w = w - 20, bar_h = 24;
    wm_fill_rect(bar_x, bar_y, bar_w, bar_h, FB_WHITE);
    wm_fill_rect(bar_x, bar_y, bar_w, 1, FB_DARK_GREY);
    wm_fill_rect(bar_x, bar_y, 1, bar_h, FB_DARK_GREY);
    wm_fill_rect(bar_x, bar_y + bar_h - 1, bar_w, 1, FB_WHITE);
    wm_fill_rect(bar_x + bar_w - 1, bar_y, 1, bar_h, FB_WHITE);
    
    if (dp_total_bytes > 0) {
        int used_w = (int)((uint64_t)used_bytes * (bar_w - 2) / dp_total_bytes);
        if (used_w > 0) wm_fill_rect(bar_x + 1, bar_y + 1, used_w, bar_h - 2, FB_BLUE);
    }
    
    char buf[32]; int ty = bar_y + bar_h + 15; int len;
    wm_fill_rect(x + 10, ty, 12, 12, FB_BLUE);
    wm_draw_text(x + 28, ty + 2, "Used space:", FB_BLACK);
    uint_to_str(used_mb, buf); len = 0; while(buf[len]) len++;
    buf[len++] = ' '; buf[len++] = 'M'; buf[len++] = 'B'; buf[len] = 0;
    wm_draw_text(x + 110, ty + 2, buf, FB_BLACK);
    
    ty += 20;
    wm_fill_rect(x + 10, ty, 12, 12, FB_WHITE);
    wm_fill_rect(x + 10, ty, 12, 1, FB_DARK_GREY); wm_fill_rect(x + 10, ty, 1, 12, FB_DARK_GREY);
    wm_fill_rect(x + 10, ty + 11, 12, 1, FB_WHITE); wm_fill_rect(x + 21, ty, 1, 12, FB_WHITE);
    wm_draw_text(x + 28, ty + 2, "Free space:", FB_BLACK);
    uint_to_str(free_mb, buf); len = 0; while(buf[len]) len++;
    buf[len++] = ' '; buf[len++] = 'M'; buf[len++] = 'B'; buf[len] = 0;
    wm_draw_text(x + 110, ty + 2, buf, FB_BLACK);
    
    ty += 20;
    wm_draw_text(x + 28, ty + 2, "Total size:", FB_BLACK);
    uint_to_str(total_mb, buf); len = 0; while(buf[len]) len++;
    buf[len++] = ' '; buf[len++] = 'M'; buf[len++] = 'B'; buf[len] = 0;
    wm_draw_text(x + 110, ty + 2, buf, FB_BLACK);
}

static void app_diskprops(void) {
    if (wm_window_alive(diskprops_win)) { wm_focus(diskprops_win); return; }
    pen_get_disk_stats(&dp_total_bytes, &dp_free_bytes);
    diskprops_win = wm_create_window("Disk Properties", 150, 100, 240, 160);
    wm_set_close_handler(diskprops_win, diskprops_close_cb);
    wm_set_content_handler(diskprops_win, diskprops_paint);
}

static void fm_context_menu_cb(int item) {
    if (fm_sel < 0 || fm_sel >= fm_count) return;
    if (item == 0) fm_open(fm_sel);
    else if (item == 1) {
        prompt_mode = MODE_OPEN_WITH; 
        run_open = 1; run_len = 0; run_buf[0] = 0;
        strat_strncpy(open_with_target, fm_names[fm_sel], 13);
        wm_run_open("Open With (Type App Name)", "");
    }
    else if (item == 2) fm_ask_delete(fm_sel);
    else if (item == 3) {
        prompt_mode = MODE_RENAME; run_open = 1; run_len = 0; int i = 0;
        while (fm_names[fm_sel][i] && i < 60) { run_buf[i] = fm_names[fm_sel][i]; i++; }
        run_buf[i] = 0; run_len = i;
        wm_run_open("Rename", run_buf);
    }
    else if (item == 4) fm_show_properties();
}

static void fm_menu_dispatch(int item) {
    int m = fm_menu_open; fm_menu_open = -1;
    if (m == 0) {
        if (item == 0) { prompt_mode = MODE_NEW_FILE; run_open = 1; run_len = 0; run_buf[0] = 0; wm_run_open("New File", ""); }
        else if (item == 1) fm_open(fm_sel);
        else if (item == 2) fm_show_properties();
    } else if (m == 1) {
        if (item == 0) fm_do_copy(1);
        else if (item == 1) fm_do_copy(0);
        else if (item == 2) fm_do_paste();
        else if (item == 3) { if (fm_sel >= 0) fm_ask_delete(fm_sel); }
    } else if (m == 2) {
        if (item == 0) app_help();
        else if (item == 1) wm_about_open();
    }
    if (wm_window_alive(fm_win)) wm_touch(fm_win);
}

static void fm_open_menu(int menu) {
    int cx, cy, cw, ch, dx;
    int file_w = font_string_width("File", font_get_default()) + 16;
    int edit_w = font_string_width("Edit", font_get_default()) + 16;
    if (!wm_window_alive(fm_win)) return;
    wm_get_client_rect(fm_win, &cx, &cy, &cw, &ch);
    fm_menu_open = menu; dx = cx + 4;
    if (menu == 1) dx = cx + 4 + file_w + 2;
    if (menu == 2) dx = cx + 4 + file_w + edit_w + 4;
    if (menu == 0) wm_popup_menu_open(dx, cy + FM_MENU_H, fm_menu_file_items, 3, -1, fm_menu_dispatch);
    else if (menu == 1) wm_popup_menu_open(dx, cy + FM_MENU_H, fm_menu_edit_items, 4, -1, fm_menu_dispatch);
    else wm_popup_menu_open(dx, cy + FM_MENU_H, fm_menu_about_items, 2, -1, fm_menu_dispatch);
    wm_touch(fm_win);
}

int fm_escape(void) {
    if (wm_popup_menu_is_open()) {
        wm_popup_menu_close(); fm_menu_open = -1;
        if (wm_window_alive(fm_win)) wm_touch(fm_win);
        return 1;
    }
    return 0;
}

static int fm_menu_strip_click(int x, int y) {
    int cx, cy, cw, ch, rx, ry;
    if (!wm_popup_menu_is_open()) return 0;
    if (!wm_window_alive(fm_win)) return 0;
    if (wm_get_focused() != fm_win) return 0;
    wm_get_client_rect(fm_win, &cx, &cy, &cw, &ch);
    rx = x - cx; ry = y - cy;
    if (ry < 0 || ry >= FM_MENU_H) return 0;
    if (rx < 0 || rx >= cw) return 0;
    return 1;
}

static void fm_move_sel(int delta) {
    int d, n = fm_disp_count();
    if (n <= 0) return;
    d = fm_disp_of_sel();
    if (d < 0) d = (delta > 0) ? 0 : n - 1; else d += delta;
    if (d < 0) d = 0; if (d >= n) d = n - 1;
    fm_sel = fm_has_up() ? d - 1 : d;
    fm_clamp_view();
    if (wm_window_alive(fm_win)) wm_touch(fm_win);
}

static void fm_sel_to(int d) {
    int n = fm_disp_count();
    if (n <= 0) return;
    if (d < 0) d = 0; if (d >= n) d = n - 1;
    fm_sel = fm_has_up() ? d - 1 : d;
    fm_clamp_view();
    if (wm_window_alive(fm_win)) wm_touch(fm_win);
}

static char fm_typeahead_buf[32];
static int fm_typeahead_len = 0;
static uint32_t fm_typeahead_last_ms = 0;

static char fm_toupper(char c) {
    if (c >= 'a' && c <= 'z') return c - 32; return c;
}

static void fm_typeahead_char(char c) {
    uint32_t now = now_ms();
    if (now - fm_typeahead_last_ms > 800) fm_typeahead_len = 0;
    fm_typeahead_last_ms = now; c = fm_toupper(c);
    
    if (fm_typeahead_len == 1 && fm_typeahead_buf[0] == c) {
        int start = (fm_sel >= 0) ? (fm_has_up() ? fm_sel + 2 : fm_sel + 1) : 0;
        for (int i = 0; i < fm_disp_count(); i++) {
            int disp_idx = (start + i) % fm_disp_count();
            int real_idx = fm_has_up() ? disp_idx - 1 : disp_idx;
            if (real_idx < 0) continue;
            if (fm_toupper(fm_display_names[real_idx][0]) == c) { fm_sel_to(disp_idx); return; }
        }
        return;
    }
    
    if (fm_typeahead_len < 31) {
        fm_typeahead_buf[fm_typeahead_len++] = c; fm_typeahead_buf[fm_typeahead_len] = 0;
    }
    
    for (int i = 0; i < fm_disp_count(); i++) {
        int real_idx = fm_has_up() ? i - 1 : i;
        if (real_idx < 0) continue;
        int match = 1;
        for (int j = 0; j < fm_typeahead_len; j++) {
            if (fm_toupper(fm_display_names[real_idx][j]) != fm_typeahead_buf[j]) { match = 0; break; }
        }
        if (match) { fm_sel_to(i); return; }
    }
}

int fm_key(char kc) {
    if (!wm_window_alive(fm_win) || wm_get_focused() != fm_win) return 0;
    if (wm_popup_menu_is_open()) return 0;
    fm_typeahead_len = 0;
    if (kc == 0x12) { fm_move_sel(-1); return 1; }
    if (kc == 0x13) { fm_move_sel(1);  return 1; }
    if (kc == 0x14) { fm_sel_to(0); return 1; }
    if (kc == 0x15) { fm_sel_to(fm_disp_count() - 1); return 1;}
    if (kc == 0x11) {
        if (fm_sel >= 0 && (fm_attrs[fm_sel] & PEN_ATTR_DIRECTORY)) { fm_open(fm_sel); return 1; }
        return 1;
    }
    if (kc == 0x10 || kc == 8) {
        if (fm_has_up()) { fm_goto_dir(".."); return 1; } return 1;
    }
    if (kc == '\n') { fm_open(fm_sel); return 1; }
    return 0;
}

static void fm_draw_menu_title(int tx, int ty, int tw, const char *label, int active) {
    if (active) { wm_fill_rect(tx, ty, tw, 12, FB_BLUE); wm_draw_text(tx + 4, ty + 2, label, FB_WHITE); }
    else wm_draw_text(tx + 4, ty + 2, label, FB_BLACK);
}

static void fm_get_metadata(int idx, char *date_out, char *size_out) {
    if (idx < 0 || idx >= fm_count) { date_out[0] = 0; size_out[0] = 0; return; }
    const char *n = fm_names[idx];
    uint32_t hash = 5381;
    for (int i = 0; n[i]; i++) hash = ((hash << 5) + hash) + n[i];
    int month = (hash % 12) + 1; int day = (hash % 28) + 1; int year = 98 + (hash % 3);
    date_out[0] = '0' + (month / 10); date_out[1] = '0' + (month % 10); date_out[2] = '/';
    date_out[3] = '0' + (day / 10);   date_out[4] = '0' + (day % 10);   date_out[5] = '/';
    date_out[6] = '0' + (year / 10);  date_out[7] = '0' + (year % 10);  date_out[8] = 0;
    
    if (fm_attrs[idx] & PEN_ATTR_DIRECTORY) { size_out[0] = 0; }
    else {
        uint32_t fake_bytes = (hash % 900000) + 1024; uint32_t kb = fake_bytes / 1024;
        int p = 0, t = 0; char tmp[12]; uint32_t v = kb;
        if (v == 0) tmp[t++] = '0';
        while (v > 0) { tmp[t++] = '0' + (v % 10); v /= 10; }
        while (t > 0) size_out[p++] = tmp[--t];
        size_out[p++] = ' '; size_out[p++] = 'K'; size_out[p++] = 'B'; size_out[p] = 0;
    }
}

static void fm_paint(int win, int x, int y, int w, int h) {
    int lx, ly, lw, lh, vis, mt, i, d, idx, ry, active;
    int file_w, edit_w, about_w, tx;
    int sb_x, sb_y, sb_h, thumb_h, thumb_y;
    int stat_y, p; char stat[96], num[16], sz[32]; const char *s;
    (void)win;
    fm_body_w = w; fm_body_h = h; fm_clamp_view();
    fm_list_rect(&lx, &ly, &lw, &lh);
    vis = fm_vis_rows(); mt  = fm_max_top();
    active = wm_popup_menu_is_open() ? fm_menu_open : -1;
    
    file_w  = font_string_width("File",  font_get_default()) + 16;
    edit_w  = font_string_width("Edit",  font_get_default()) + 16;
    about_w = font_string_width("About", font_get_default()) + 16;
    
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_fill_rect(x, y, w, FM_MENU_H, FB_LIGHT_GREY);
    wm_fill_rect(x, y + FM_MENU_H - 1, w, 1, FB_DARK_GREY);
    
    tx = x + 4;
    fm_draw_menu_title(tx, y + 1, file_w, "File", active == 0);  tx += file_w + 2;
    fm_draw_menu_title(tx, y + 1, edit_w, "Edit", active == 1);  tx += edit_w + 2;
    fm_draw_menu_title(tx, y + 1, about_w, "About", active == 2);
    
    wm_fill_rect(x, y + FM_MENU_H, w, FM_TOOLBAR_H, FB_LIGHT_GREY);
    wm_fill_rect(x, y + FM_MENU_H + FM_TOOLBAR_H - 1, w, 1, FB_DARK_GREY);
    
    int hdr_y = y + ly + 2;
    int col_size_x = x + lx + lw - 130;
    int col_date_x = x + lx + lw - 65;
    
    wm_fill_rect(x + lx + 2, hdr_y, lw - 4, 14, FB_LIGHT_GREY);
    wm_fill_rect(x + lx + 2, hdr_y, lw - 4, 1, FB_WHITE);
    wm_fill_rect(x + lx + 2, hdr_y, 1, 14, FB_WHITE);
    wm_fill_rect(x + lx + 2, hdr_y + 13, lw - 4, 1, FB_DARK_GREY);
    
    wm_fill_rect(col_size_x - 2, hdr_y + 2, 1, 10, FB_DARK_GREY);
    wm_fill_rect(col_size_x - 1, hdr_y + 2, 1, 10, FB_WHITE);
    wm_fill_rect(col_date_x - 2, hdr_y + 2, 1, 10, FB_DARK_GREY);
    wm_fill_rect(col_date_x - 1, hdr_y + 2, 1, 10, FB_WHITE);
    
    wm_draw_text(x + lx + 6, hdr_y + 3, "Name", FB_BLACK);
    wm_draw_text(col_size_x + 4, hdr_y + 3, "Size", FB_BLACK);
    wm_draw_text(col_date_x + 4, hdr_y + 3, "Modified", FB_BLACK);
    
    win9x_bevel_inset(x + lx, y + ly + 16, lw, lh - 18);
    wm_fill_rect(x + lx + 2, y + ly + 18, lw - 4, lh - 22, FB_WHITE);
    
    sb_x = x + w - FM_SB_W - 2; sb_y = y + ly + 18; sb_h = lh - 22;
    if (sb_h < 4) sb_h = 4;
    
    for (i = 0; i < vis; i++) {
        int text_x = x + lx + 6; int text_w = col_size_x - text_x - 4;
        d = fm_top + i; if (d >= fm_disp_count()) break;
        idx = fm_has_up() ? d - 1 : d;
        ry = y + ly + 18 + i * FM_ROW_H;
        if (ry + FM_ROW_H > y + ly + lh - 4) break;
        
        if (idx == fm_sel) wm_fill_rect(x + lx + 2, ry, lw - 4, FM_ROW_H, FB_BLUE);
        uint8_t txt_col = (idx == fm_sel) ? FB_WHITE : FB_BLACK;
        
        if (idx < 0) {
            wm_draw_text(text_x, ry + 1, "[..]", (idx == fm_sel) ? FB_WHITE : FB_DARK_GREY);
        } else if (fm_attrs[idx] & PEN_ATTR_DIRECTORY) {
            if (text_w > 0) wm_draw_text(text_x, ry + 1, fm_display_names[idx], txt_col);
            char dt_buf[16], sz_buf[16]; fm_get_metadata(idx, dt_buf, sz_buf);
            wm_draw_text(col_size_x + 4, ry + 1, "<DIR>", txt_col);
            wm_draw_text(col_date_x + 4, ry + 1, dt_buf, txt_col);
        } else {
            if (text_w > 0) wm_draw_text(text_x, ry + 1, fm_display_names[idx], txt_col);
            char dt_buf[16], sz_buf[16]; fm_get_metadata(idx, dt_buf, sz_buf);
            wm_draw_text(col_size_x + 4, ry + 1, sz_buf, txt_col);
            wm_draw_text(col_date_x + 4, ry + 1, dt_buf, txt_col);
        }
    }
    
    wm_fill_rect(sb_x, sb_y, FM_SB_W, sb_h, FB_DARK_GREY);
    if (mt > 0) {
        thumb_h = (sb_h * vis) / fm_disp_count();
        if (thumb_h < 12) thumb_h = 12; if (thumb_h > sb_h) thumb_h = sb_h;
        thumb_y = sb_y + ((sb_h - thumb_h) * fm_top) / mt;
    } else { thumb_h = sb_h; thumb_y = sb_y; }
    
    wm_fill_rect(sb_x + 1, thumb_y, FM_SB_W - 2, thumb_h, FB_LIGHT_GREY);
    wm_fill_rect(sb_x + 1, thumb_y, FM_SB_W - 2, 1, FB_WHITE);
    wm_fill_rect(sb_x + 1, thumb_y, 1, thumb_h, FB_WHITE);
    wm_fill_rect(sb_x + FM_SB_W - 2, thumb_y, 1, thumb_h, FB_BLACK);
    wm_fill_rect(sb_x + 1, thumb_y + thumb_h - 1, FM_SB_W - 2, 1, FB_BLACK);
    
    stat_y = y + h - FM_STAT_H;
    wm_fill_rect(x, stat_y, w, FM_STAT_H, FB_LIGHT_GREY);
    wm_fill_rect(x, stat_y, w, 1, FB_DARK_GREY);
    
    p = 0;
    if (fm_sel >= 0 && fm_sel < fm_count) {
        for (i = 0; fm_names[fm_sel][i] && p < 40; i++) stat[p++] = fm_names[fm_sel][i];
        s = "  |  "; while (*s && p < 60) stat[p++] = *s++;
        if (fm_attrs[fm_sel] & PEN_ATTR_DIRECTORY) {
            s = "Folder"; while (*s && p < 90) stat[p++] = *s++;
        } else {
            char dt_buf[16], sz_buf[16]; fm_get_metadata(fm_sel, dt_buf, sz_buf);
            for (i = 0; sz_buf[i] && p < 90; i++) stat[p++] = sz_buf[i];
        }
    } else {
        s = "Dir: "; while (*s && p < 20) stat[p++] = *s++;
        for (i = 0; fm_cwd[i] && p < 55; i++) stat[p++] = fm_cwd[i];
        s = "  |  "; while (*s && p < 65) stat[p++] = *s++;
        uint_to_str((uint32_t)fm_count, num);
        for (i = 0; num[i] && p < 80; i++) stat[p++] = num[i];
        s = " items"; while (*s && p < 90) stat[p++] = *s++;
    }
    stat[p] = 0;
    wm_draw_text(x + 4, stat_y + 2, stat, FB_BLACK);
}

static void fm_input(int win, int ev, int x, int y) {
    int lx, ly, lw, lh, vis, mt, row, d, idx;
    int sb_x_rel, sb_y_rel, sb_h, thumb_h, thumb_y;
    int file_w, edit_w, about_w; uint32_t t;
    (void)win;
    fm_list_rect(&lx, &ly, &lw, &lh);
    vis = fm_vis_rows(); mt  = fm_max_top();
    sb_x_rel = fm_body_w - FM_SB_W - 2; sb_y_rel = ly + 18; sb_h = lh - 22;
    if (sb_h < 4) sb_h = 4;
    
    if (mt > 0) {
        thumb_h = (sb_h * vis) / fm_disp_count();
        if (thumb_h < 12) thumb_h = 12; if (thumb_h > sb_h) thumb_h = sb_h;
        thumb_y = sb_y_rel + ((sb_h - thumb_h) * fm_top) / mt;
    } else { thumb_h = sb_h; thumb_y = sb_y_rel; }
    
    file_w  = font_string_width("File",  font_get_default()) + 16;
    edit_w  = font_string_width("Edit",  font_get_default()) + 16;
    about_w = font_string_width("About", font_get_default()) + 16;
    
    if (ev == WM_EV_MOVE) {
        if (fm_sb_drag && mt > 0) {
            int track = sb_h - thumb_h, nt;
            if (track > 0) {
                nt = fm_sb_drag_top + ((y - fm_sb_drag_y) * mt) / track;
                if (nt < 0) nt = 0; if (nt > mt) nt = mt;
                if (nt != fm_top) { fm_top = nt; wm_touch(fm_win); }
            }
        }
        return;
    }
    
    if (ev == WM_EV_UP) { fm_sb_drag = 0; return; }
    if (ev != WM_EV_DOWN) return;
    
    if (y < FM_MENU_H) {
        if (x >= 4 && x < 4 + file_w) fm_open_menu(0);
        else if (x >= 4 + file_w + 2 && x < 4 + file_w + edit_w + 2) fm_open_menu(1);
        else if (x >= 4 + file_w + edit_w + 4 && x < 4 + file_w + edit_w + about_w + 4) fm_open_menu(2);
        return;
    }
    
    if (y < FM_MENU_H + FM_TOOLBAR_H) return;
    if (y >= fm_body_h - FM_STAT_H) return;
    if (y < ly || y >= ly + lh) return;
    
    if (x >= sb_x_rel && x < sb_x_rel + FM_SB_W) {
        if (mt <= 0) return;
        if (y >= thumb_y && y < thumb_y + thumb_h) { fm_sb_drag = 1; fm_sb_drag_y = y; fm_sb_drag_top = fm_top; }
        else if (y < thumb_y) { fm_top -= vis; if (fm_top < 0) fm_top = 0; wm_touch(fm_win); }
        else { fm_top += vis; if (fm_top > mt) fm_top = mt; wm_touch(fm_win); }
        return;
    }
    
    if (x < lx + 2 || x >= sb_x_rel) return;
    if (y < ly + 18) return;
    
    row = (y - (ly + 18)) / FM_ROW_H;
    if (row < 0 || row >= vis) return;
    d = fm_top + row; if (d >= fm_disp_count()) return;
    idx = fm_has_up() ? d - 1 : d;
    
    t = now_ms(); fm_sel = idx; fm_clamp_view();
    if (idx == fm_last_row && (t - fm_last_ms) < 400) {
        fm_last_row = -1; fm_open(idx);
    } else {
        fm_last_row = idx; fm_last_ms = t; wm_touch(fm_win);
    }
}

static void app_files(void) {
    if (wm_window_alive(fm_win)) { wm_focus(fm_win); return; }
    fm_sel = -1; fm_top = 0; fm_last_row = -1; fm_size_invalidate();
    fm_refresh();
    fm_win = wm_create_window("File Manager", 100, 50, 360, 300);
    wm_set_close_handler(fm_win, fm_close_cb);
    wm_set_content_handler(fm_win, fm_paint);
    wm_set_input_handler(fm_win, fm_input);
    wm_set_chrome(fm_win, 0, 0);
    wm_set_min_size(fm_win, 280, 190);
    
    fm_btn_up      = wm_add_button(fm_win, 4,  36, 40, 20, "Up");
    fm_btn_refresh = wm_add_button(fm_win, 48, 36, 62, 20, "Refresh");
    fm_btn_disk    = wm_add_button(fm_win, 114, 36, 70, 20, "Disk Info");
    wm_touch(fm_win);
}

static int pending_close_win = -1;

static void notepad_guard_cb(wm_dlg_result_t res) {
    if (res == DLG_RES_YES) {
        notepad_key(0x17); 
        if (!notepad_is_dirty() && pending_close_win >= 0) {
            wm_close(pending_close_win);
        }
    } else if (res == DLG_RES_NO) {
        if (pending_close_win >= 0) wm_close(pending_close_win);
    }
    pending_close_win = -1;
}

void settings_update_desk_col(uint8_t c) { desk_col = c; wm_set_desktop_color(c); persist_settings(); }
uint8_t settings_get_desk_col(void) { return desk_col; }

void settings_update_sfx(int on) { sfx_on = on ? 1 : 0; wm_set_muted(!sfx_on); persist_settings(); }
int settings_get_sfx(void) { return sfx_on; }

void settings_update_watermark(int on) { watermark_on = on ? 1 : 0; wm_set_watermark(watermark_on); persist_settings(); }
int settings_get_watermark(void) { return watermark_on; }

void settings_update_saver(int on, int timeout) {
    saver_on = on ? 1 : 0;
    if (timeout < 10 || timeout > 120) timeout = 60;
    saver_timeout = timeout;
    if (!saver_on) idle_sec = 0;
    persist_settings();
}
int settings_get_saver_on(void) { return saver_on; }
int settings_get_saver_timeout(void) { return saver_timeout; }

void settings_load_wallpapers(char names[][13], int *count) {
    char all_names[32][13]; char dummy_lfn[32][64]; uint8_t attrs[32];
    int total = pen_dir(all_names, dummy_lfn, attrs, 32);
    int i, idx = 0;
    for (i = 0; i < total && idx < 32; i++) {
        int l = 0; while (all_names[i][l]) l++;
        if (l > 4 && all_names[i][l-4]=='.' && (all_names[i][l-3]=='B'||all_names[i][l-3]=='b') &&
            (all_names[i][l-2]=='M'||all_names[i][l-2]=='m') && (all_names[i][l-1]=='P'||all_names[i][l-1]=='p')) {
            int k; for (k = 0; k < 13; k++) names[idx][k] = all_names[i][k];
            idx++;
        }
    }
    *count = idx;
}

int settings_apply_wallpaper(const char *name) {
    if (wallpaper_load(name) == 0) { wm_repaint_all(); persist_settings(); return 0; }
    wm_popup_adv("Wallpaper", "Error: Must be 640x480 24-bit!", DLG_ICON_ERR, DLG_BTN_OK, 0);
    return -1;
}

static void app_term(void) {
    int t = term_window();
    if (t >= 0) wm_focus(t);
    else { t = term_create(200, 80); wm_set_window_cursor(t, MOUSE_IBEAM); }
}

static int desk_ids[WM_MAX_WINDOWS];
static int desk_n = 0;
static int desk_shown = 0;

static void show_desktop_toggle(void) {
    if (!desk_shown) { desk_n = wm_minimize_all(desk_ids, WM_MAX_WINDOWS); if (desk_n > 0) desk_shown = 1; }
    else { wm_restore_all(desk_ids, desk_n); desk_shown = 0; desk_n = 0; }
}

static void prompt_execute(void) {
    int mode = prompt_mode; int i;
    wm_run_close(); run_open = 0; prompt_mode = MODE_RUN;
    
    if (mode == MODE_RUN) {
        run_mru_add(run_buf); 
        
        /* ROUTER: Check if the input is a known document type */
        if (has_extension(run_buf, ".TXT") || has_extension(run_buf, ".WRP") || 
            has_extension(run_buf, ".BMP") || has_extension(run_buf, ".PNG") ||
            has_extension(run_buf, ".WAV")) {
            dispatch_file(run_buf);
        } else {
            /* Fallback: Treat as a shell command */
            app_term();
            for (i = 0; run_buf[i]; i++) term_handle_char(run_buf[i]);
            term_handle_char('\n');
        }
    } else if (mode == MODE_RENAME) {
        if (fm_sel >= 0 && fm_sel < fm_count && run_buf[0]) { pen_rename_file(fm_names[fm_sel], run_buf); fm_refresh(); }
    } else if (mode == MODE_SAVEAS) {
        if (run_buf[0]) notepad_save_as(run_buf);
    } else if (mode == MODE_OPEN) {
        if (run_buf[0]) notepad_load(run_buf);
    } else if (mode == MODE_NEW_FILE) {
        if (run_buf[0]) { pen_write_file(run_buf, (const uint8_t *)"", 0); fm_refresh(); }
    } else if (mode == MODE_WP_SAVE) {
        if (run_buf[0]) writepad_save(run_buf);
    } else if (mode == MODE_WP_OPEN) {
        if (run_buf[0]) writepad_load(run_buf);
    } else if (mode == MODE_OPEN_WITH) {
        if (str_ieq(run_buf, "notepad") || str_ieq(run_buf, "txt")) {
            notepad_launch(); notepad_load(open_with_target);
        } else if (str_ieq(run_buf, "writepad") || str_ieq(run_buf, "wrp")) {
            writepad_launch(); writepad_load(open_with_target);
        } else if (str_ieq(run_buf, "viewer") || str_ieq(run_buf, "bmp") || str_ieq(run_buf, "png")) {
            viewer_launch(open_with_target);
        } else if (str_ieq(run_buf, "mediaplayer") || str_ieq(run_buf, "wav")) {
            mediaplayer_launch(open_with_target);
        } else if (str_ieq(run_buf, "hax") || str_ieq(run_buf, "term")) {
            hax_launch(open_with_target);
        } else {
            /* Fallback: Pass to terminal as command + argument */
            app_term();
            for (i = 0; run_buf[i]; i++) term_handle_char(run_buf[i]);
            term_handle_char(' ');
            for (i = 0; open_with_target[i]; i++) term_handle_char(open_with_target[i]);
            term_handle_char('\n');
        }
    }
    
    run_len = 0; run_buf[0] = 0;
}

static void button_router(int id) {
    int i;
    if (fm_win >= 0 && wm_window_alive(fm_win)) {
        if (id == fm_btn_up) { if (fm_has_up()) fm_goto_dir(".."); return; }
        if (id == fm_btn_refresh) { fm_refresh(); return; }
        if (id == fm_btn_disk) { app_diskprops(); return; }
    }
    /* PRIORITY 1: Focused App Handlers */
    if (taskmanager_handle_button(id)) return;
    
    /* PRIORITY 2: Global / Stale Handlers */
    if (setup_handle_button(id)) return;
    if (find_handle_button(id)) return;
    if (sysprops_handle_button(id)) return;
    if (welcome_handle_button(id)) return;
    if (iconstudio_handle_button(id)) return;
    if (mediaplayer_handle_button(id)) return;
    if (hax_handle_button(id)) return;
    if (fontview_handle_button(id)) return;
    if (viewer_handle_button(id)) return;
    if (cpl_sounds_handle_button(id)) return;
    
    if (calc_win >= 0 && wm_window_alive(calc_win)) {
        for (i = 0; i < 20; i++) if (id == calc_btn[i]) { calc_press(i); break; }
    }
}

static int load_saved_system_font(void) {
    uint8_t fname_buf[13]; int n, fsize; font_t loaded;
    n = vfs_read_file("SYSTEM/SYSFONT.CFG", fname_buf, 12);
    if (n <= 0) n = vfs_read_file("SYSFONT.CFG", fname_buf, 12);
    if (n <= 0) return 0;
    fname_buf[n] = '\0';
    fsize = vfs_read_file((const char *)fname_buf, font_load_buf, sizeof(font_load_buf));
    if (fsize < 4) return 0;
    if (wm_load_ssfn_font(font_load_buf) == 0) return 1;
    if (font_load_fnt(font_load_buf, fsize, &loaded) == 0 || font_load_psf(font_load_buf, fsize, &loaded) == 0) {
        font_set_system_font(&loaded); return 1;
    }
    return 0;
}

static void load_fallback_system_font(void) {
    font_t loaded; int n;
    n = vfs_read_file("FONTS/VERA.PSF", font_load_buf, sizeof(font_load_buf));
    if (n <= 0) n = vfs_read_file("VERA.PSF", font_load_buf, sizeof(font_load_buf));
    if (n > 0 && font_load_psf(font_load_buf, n, &loaded) == 0) { font_set_system_font(&loaded); return; }
    
    n = vfs_read_file("FONTS/VERA.SFN", font_load_buf, sizeof(font_load_buf));
    if (n <= 0) n = vfs_read_file("VERA.SFN", font_load_buf, sizeof(font_load_buf));
    if (n > 0) { wm_load_ssfn_font(font_load_buf); return; }
}

static uint32_t last_icon_click_ms = 0;
static int last_icon_click_idx = -1;

uint32_t kernel_total_loops = 0;
uint32_t kernel_idle_loops = 0;

static void launch_mediaplayer(void) { mediaplayer_launch(""); }
static void launch_wyrm(void) { wyrm_launch(); }
static void launch_minesweeper(void) { minesweeper_launch(); }
static void launch_bezdemo(void) { bezdemo_launch(); }
static void launch_iconstudio(void) { iconstudio_launch(); }
static void launch_strat3d(void) { strat3d_launch(); }
static void launch_writepad(void) { writepad_launch(); }
static void launch_clock(void) { clock_launch(); }
static void launch_viewer(void) { viewer_launch(""); }
static void launch_fontview(void) { fontview_launch(); }

typedef struct { const char *title; void (*launch)(void); } app_map_t;

static const app_map_t app_map[] = {
    {"File Manager", app_files}, {"StratOS Paint", paint_launch}, {"Calculator", app_calc},
    {"StratOS Help", app_help}, {"Notepad", notepad_launch}, {"Task Manager", taskmanager_launch},
    {"Terminal", app_term}, {"Speaker Piano", app_piano}, {"Media Player", launch_mediaplayer},
    {"Wyrm", launch_wyrm}, {"Minesweeper", launch_minesweeper}, {"BezDemo", launch_bezdemo},
    {"Icon Studio", launch_iconstudio}, {"Strat3D", launch_strat3d}, {"WritePad", launch_writepad},
    {"Clock", launch_clock}, {"Viewer", launch_viewer}, {"Font Viewer", launch_fontview},
    {"StratOS Encyclopedia", encyclopedia_launch}, {0, 0}
};

typedef struct __attribute__((packed)) {
    char title[22]; int16_t x, y, w, h; uint8_t minimized; uint8_t pad;
} session_entry_t;

static void save_session(void) {
    static uint8_t buf[8 + 32 * 32];
    uint32_t *magic = (uint32_t *)buf; *magic = 0x53455353;
    wm_session_win_t wins[32];
    int count = wm_get_session(wins, 32);
    buf[4] = (uint8_t)count; buf[5] = buf[6] = buf[7] = 0;
    for(int i = 0; i < count; i++) {
        session_entry_t *e = (session_entry_t *)&buf[8 + i * 32];
        strat_strncpy(e->title, wins[i].title, 22);
        e->x = wins[i].x; e->y = wins[i].y; e->w = wins[i].w; e->h = wins[i].h;
        e->minimized = wins[i].minimized; e->pad = 0;
    }
    os_write_to_root("SYSTEM/SESSION.CFG", buf, 8 + count * 32);
}

static void restore_session(void) {
    static uint8_t buf[8 + 32 * 32];
    int n = os_read_from_root("SYSTEM/SESSION.CFG", buf, sizeof(buf));
    if (n < 8) n = os_read_from_root("SESSION.CFG", buf, sizeof(buf));
    if (n < 8) return;
    uint32_t *magic = (uint32_t *)buf;
    if (*magic != 0x53455353) return;
    int count = buf[4]; if (count > 32) count = 32;
    for(int i = 0; i < count; i++) {
        session_entry_t *e = (session_entry_t *)&buf[8 + i * 32];
        void (*launcher)(void) = 0;
        for (int j = 0; app_map[j].title != 0; j++) {
            if (str_eq(e->title, app_map[j].title)) { launcher = app_map[j].launch; break; }
        }
        if (launcher) {
            launcher();
            int wid = wm_get_focused();
            if (wid >= 0) {
                if (e->w > 0 && e->h > 0) wm_resize(wid, e->w, e->h);
                if (e->x >= 0 && e->y >= 0) wm_move(wid, e->x, e->y);
                if (e->minimized) wm_minimize(wid);
            }
        }
    }
}

static void save_icon_layout(void) {
    int count = wm_get_icon_count();
    if (count <= 0 || count > 32) return;
    uint8_t buf[130]; buf[0] = (uint8_t)count; buf[1] = 0;
    for (int i = 0; i < count; i++) {
        int ix, iy; wm_get_icon_pos(i, &ix, &iy);
        buf[2 + i * 4 + 0] = (uint8_t)(ix & 0xFF); buf[2 + i * 4 + 1] = (uint8_t)((ix >> 8) & 0xFF);
        buf[2 + i * 4 + 2] = (uint8_t)(iy & 0xFF); buf[2 + i * 4 + 3] = (uint8_t)((iy >> 8) & 0xFF);
    }
    os_write_to_root("SYSTEM/ICONS.CFG", buf, 2 + count * 4);
}

static void load_icon_layout(void) {
    uint8_t buf[130];
    int n = os_read_from_root("SYSTEM/ICONS.CFG", buf, sizeof(buf));
    if (n < 2) return;
    int count = buf[0]; if (count > 32) count = 32;
    for (int i = 0; i < count; i++) {
        if (2 + i * 4 + 3 >= n) break;
        int ix = buf[2 + i * 4 + 0] | (buf[2 + i * 4 + 1] << 8);
        int iy = buf[2 + i * 4 + 2] | (buf[2 + i * 4 + 3] << 8);
        wm_set_icon_pos(i, ix, iy);
    }
}

static void bus_key_logger(const event_t *ev) {
    if (ev->data.key.ascii >= 32 && ev->data.key.ascii < 127) {
        serial_printf("[BUS] Key Pressed: %c\n", ev->data.key.ascii);
    }
}

/* ==========================================
 * RING 3 CRUCIBLE TEST SUITE
 * Proves the Airlock, the Bouncer, and the Executioner
 * ========================================== */
__attribute__((aligned(16))) static uint8_t ring3_stack[4096];

/* TEST 1: THE HANDSHAKE (Valid Syscall) */
static void test_handshake(void) {
    __asm__ volatile(
        "int $0x80\n\t"
        : 
        : "a"(4), "b"(1), "c"("[TEST] Airlock works!\n"), "d"(22)
    );
    __asm__ volatile(
        "int $0x80\n\t" 
        : 
        : "a"(1), "b"(0)
    );
    for(;;) __asm__ volatile("nop");
}

/* TEST 2: THE BOUNCER (Syscall with Rogue Pointer) */
static void test_bouncer(void) {
    __asm__ volatile(
        "int $0x80\n\t"
        : 
        : "a"(4), "b"(1), "c"(0), "d"(10)
    );
    __asm__ volatile(
        "int $0x80\n\t"
        : 
        : "a"(4), "b"(1), "c"("[TEST] Bouncer blocked NULL!\n"), "d"(26)
    );
    __asm__ volatile(
        "int $0x80\n\t" 
        : 
        : "a"(1), "b"(0)
    );
    for(;;) __asm__ volatile("nop");
}

static void test_executioner(void) {
    /* 0x40000000 is guaranteed to be unmapped in our VMM */
    __asm__ volatile("mov $0x40000000, %%eax\n\t" "mov (%%eax), %%ebx\n\t" : : : "eax", "ebx");
    for(;;) __asm__ volatile("nop");
}

/* ==========================================
* CRUCIBLE MMU BYPASS (GLOBAL)
* The kernel has grown large! The BSS (where ring3_stack lives)
* might be past the 4MB mark. We must grant User access
* to ALL identity-mapped pages so the Ring 3 stack doesn't fault.
* ========================================== */
static void crucible_bypass_mmu(void) {
    uint32_t cr3;
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    uint32_t *pd = (uint32_t*)cr3;
    
    /* Walk the entire Page Directory (up to 1GB) */
    for (int i = 0; i < 256; i++) { 
        if (pd[i] & 0x001) { /* If Page Table is Present */
            pd[i] |= 0x004;  /* Set PDE User bit */
            
            /* Walk the Page Table and set User bit on all Present pages */
            uint32_t *pt = (uint32_t*)(pd[i] & 0xFFFFF000);
            for (int j = 0; j < 1024; j++) {
                if (pt[j] & 0x001) {
                    pt[j] |= 0x004; /* Set PTE User bit */
                }
            }
        }
    }
    
    /* Flush TLB to apply the new permissions globally */
    __asm__ volatile("mov %0, %%cr3" :: "r"(cr3) : "memory");
    serial_printf("[CRUCIBLE] MMU Bypass: Granted Ring 3 access to ALL mapped memory.\n");
}

/* ==========================================
 * THE ESCAPE HATCH STATE
 * ========================================== */
uint32_t g_kernel_esp = 0;
uint32_t g_kernel_eip = 0;

void run_ring3_crucible(void) {
    serial_printf("\n[CRUCIBLE] ========================================\n");
    serial_printf("[CRUCIBLE] INITIATING RING 3 BOUNDARY TESTS...\n");
    serial_printf("[CRUCIBLE] ========================================\n");
    
    crucible_bypass_mmu();

    /* 1. Save the Kernel's Stack Pointer */
    __asm__ volatile("mov %%esp, %0" : "=m"(g_kernel_esp));
    
    /* 2. Save the Return Address (The Landing Pad) */
    g_kernel_eip = (uint32_t)&&resume_point;

    extern void enter_usermode(uint32_t entry_point, uint32_t stack_pointer);
    uint32_t stack_top = (uint32_t)&ring3_stack[sizeof(ring3_stack)];
    
    /* 3. Drop to Ring 3 */
    enter_usermode((uint32_t)test_handshake, stack_top);

/* 4. <--- THE CPU WILL TELEPORT HERE AFTER SYS_EXIT! ---> */
resume_point:
    serial_printf("[CRUCIBLE] Escaped Ring 3! GUI waking up...\n");
}

void kernel_main(void) {
    int last_buttons = 0;
    int drag_id = -1, pen_win = -1, resize_id = -1;
    int resize_ox = 0, resize_oy = 0, grab_dx = 0, grab_dy = 0;
    int last_mx = -1, last_my = -1, ghost_x = 0, ghost_y = 0;
    static int drag_icon_id = -1, drag_icon_off_x = 0, drag_icon_off_y = 0;

    gdt_init(); tss_init(); idt_init(); dr_no_init(); pic_init();
    serial_init();
    serial_printf("[BOOT] StratOS Core online. GDT/IDT/PIC initialized.\n");
    pic_unmask(2); pic_unmask(0);
    pit_init(100);
    
    memory_init(); pmm_init(); paging_init();
    vmm_init();
    swap_init();
    heap_init();
    
    sched_init(); event_bus_init();
    
    hal_storage_init(); ata_init();
    extern int ata_read_sectors(uint32_t lba, uint32_t count, void *buffer);
    extern int ata_write_sectors(uint32_t lba, uint32_t count, const void *buffer);
    hal_storage_register("Primary HDD", 512, ata_read_sectors, ata_write_sectors);
    
    fat32_init(); keyboard_init(); pci_init(); pen_init();
    vfs_init();
    extern const vfs_ops_t fat32_vfs_ops;
    vfs_register_fs("/", &fat32_vfs_ops, 0);
    atapi_register();
    
    if (iso9660_init() == 0) serial_printf("[BOOT] Live CD environment ready.\n");
    
    test_png_decoder();
    
    int fsize = vfs_read_file("FONTS/VERA.PSF", font_load_buf, sizeof(font_load_buf));
    if (fsize <= 0) fsize = vfs_read_file("VERA.PSF", font_load_buf, sizeof(font_load_buf));
    if (fsize > 0) {
        font_t vera_font;
        if (font_load_psf(font_load_buf, fsize, &vera_font) == 0) {
            font_set_system_font(&vera_font);
            gfx_write_string("Loaded VFS font.\n");
        } else {
            gfx_write_string("Warning: VERA.PSF is invalid. Using builtin 5x7.\n");
        }
    } else {
        gfx_write_string("Warning: VERA.PSF not found. Using builtin 5x7.\n");
    }
    
    fb_init(); font_init(); gfx_text_init();
    if (!load_saved_system_font()) load_fallback_system_font();
    
    boot_splash();
    palette_load_black();
    mouse_init(); wm_init(); tapioca_icon_init();
    
    load_settings(); run_mru_init(); load_icon_layout(); load_associations();
    
    notepad_init(prompt_for_notepad, app_help);
    writepad_init(prompt_for_notepad);
    
    wm_set_sfx_handler(sfx_play);
    wm_set_button_handler(button_router);
    
    wm_repaint_all(); fb_flush(); palette_fade_in(24);
    
    audio_hw_id_t audio_hw = hal_audio_init();
    if (audio_hw == AUDIO_HW_AC97) ac97_play_boot_chime();
    else if (audio_hw == AUDIO_HW_SB16) sb16_play_boot_chime();
    else boot_chime();
    
    if (opl3_detect() == 0) {
        opl3_seq_init();
        gfx_write_string("OPL3 Polyphonic Sequencer online.\n");
        opl3_seq_note_on(60, 127); opl3_seq_note_on(64, 127); opl3_seq_note_on(67, 127);
        for (volatile uint32_t i = 0; i < 100000000; i++) {}
        opl3_seq_note_off(60); opl3_seq_note_off(64); opl3_seq_note_off(67);
    } else {
        gfx_write_string("Warning: OPL3 chip not found.\n");
    }
    
    __asm__ volatile("sti");
    
    sb16_play_wav("MEDIA/WAV/START.WAV");
    restore_session();
    welcome_launch();
    
    wm_balloon_notify("StratOS", "Welcome to the stratOSphere!", 6000);
    event_bus_subscribe(EV_KEY_DOWN, bus_key_logger);

    //run_ring3_crucible();

    while (1) {
        kernel_total_loops++;
        int x, y, b; char kc; int woke = 0;
        
        event_bus_dispatch(); sb16_stream_tick(); wm_balloon_tick(); sched_yield();
        
        if (pm_note >= 0 && !wm_window_alive(pm_win)) { speaker_off(); pm_note = -1; pm_src = 0; }
        
        wyrm_tick(); sysmon_tick(); bezdemo_tick(); clock_tick(); mediaplayer_tick(); setup_tick(); taskmanager_tick();
        
        while (kbd_ring_get(&kc)) {
            woke = 1;
            sysmon_activity();
            
            if ((unsigned char)kc == 0x03) {
                if (wm_menu_is_open()) wm_menu_set_open(0);
                if (wm_ctx_is_open()) wm_ctx_close();
                if (wm_popup_menu_is_open()) { wm_popup_menu_close(); fm_menu_open = -1; }
                if (wm_about_is_open()) wm_about_close();
                if (wm_help_is_open()) wm_help_close();
                if (run_open) { 
                    wm_run_close(); 
                    run_open = 0; 
                    run_len = 0; 
                    run_buf[0] = 0; 
                    prompt_mode = MODE_RUN; 
                }
                taskmanager_launch();
                continue;
            }
            
            if ((unsigned char)kc == 0x1B) { app_piano(); continue; }
            
            if ((unsigned char)kc >= 0x80) {
                if (wm_window_alive(pm_win) && wm_get_focused() == pm_win) {
                    int idx = kc & 0x3F;
                    if ((unsigned char)kc < 0xC0) piano_on(12 + idx, 2); else piano_off_src(2);
                }
                continue;
            }
            
            if ((unsigned char)kc == 0x1A) {
                if (wm_help_is_open()) wm_help_close(); else wm_help_open(); continue;
            }
            if (wm_help_is_open()) { wm_help_close(); continue; }
            
            kitty_action_t global_act = kitty_resolve((uint8_t)kc);
            if (global_act == KITTY_ACT_ESCAPE) {
                if (wm_popup_menu_is_open()) { wm_popup_menu_close(); fm_menu_open = -1; }
                else if (run_open) { wm_run_close(); run_open = 0; run_len = 0; run_buf[0] = 0; prompt_mode = MODE_RUN; }
                else if (wm_ctx_is_open()) wm_ctx_close();
                else if (wm_about_is_open()) wm_about_close();
                else if (notepad_escape()) {}
                else if (fm_escape()) {}
                continue;
            }
            
            if (!is_ui_overlay_open()) {
                if (global_act == KITTY_ACT_CLOSE_WIN) { int f = wm_get_focused(); if (f >= 0) wm_close(f); continue; }
                if (global_act == KITTY_ACT_SHOW_DESKTOP) { show_desktop_toggle(); continue; }
                if (global_act == KITTY_ACT_RUN_BOX) {
                    prompt_mode = MODE_RUN; run_open = 1; run_len = 0; run_buf[0] = 0;
                    wm_run_open("Run", ""); continue;
                }
                if (global_act == KITTY_ACT_CYCLE_FOCUS) { wm_cycle_focus(); continue; }
            }
            
            if (run_open) {
                if (kc == 8) { if (run_len > 0) { run_len--; run_buf[run_len] = 0; wm_run_set_text(run_buf); } }
                else if (kc == '\n' || kc == '\r') prompt_execute();
                else if (kc >= ' ' && run_len < 60) { run_buf[run_len++] = kc; run_buf[run_len] = 0; wm_run_set_text(run_buf); }
                continue;
            }
            
            if (kc == ' ' && kbd_alt_down()) {
                int f = wm_get_focused();
                if (f >= 0 && !wm_dialog_active() && !run_open && !wm_menu_is_open()) {
                    int wx, wy; wm_get_pos(f, &wx, &wy);
                    titlebar_ctx_win = f;
                    wm_popup_menu_open(wx, wy + WM_TITLE_HEIGHT, tb_ctx_items, 4, 2, titlebar_ctx_cb);
                }
                continue;
            }
            
            {
                int f = wm_get_focused();
                if (kc == 3 || kc == 7) {
                    if (f == term_window()) { clipboard_copy_from_term(); continue; }
                    else if (f == fm_win) { fm_do_copy(0); continue; }
                    else if (f == writepad_win()) { writepad_copy(clip_scratch, sizeof(clip_scratch)); tapioca_clipboard_set_text(clip_scratch); continue; }
                }
                if (kc == 24) {
                    if (f == fm_win) { fm_do_copy(1); continue; }
                    else if (f == writepad_win()) { writepad_cut(clip_scratch, sizeof(clip_scratch)); tapioca_clipboard_set_text(clip_scratch); continue; }
                }
                if (kc == 22 || kc == 11) {
                    if (f == term_window()) { clipboard_paste_to_term(); continue; }
                    else if (wm_window_alive(notepad_win()) && f == notepad_win()) { clipboard_paste_to_notepad(); continue; }
                    else if (f == fm_win) { fm_do_paste(); continue; }
                    else if (run_open) { clipboard_paste_to_runbox(); continue; }
                    else if (f == writepad_win()) { if (tapioca_clipboard_get_text(clip_scratch, sizeof(clip_scratch))) writepad_paste(clip_scratch); continue; }
                }
                if (kc == 1 && f == writepad_win()) { writepad_select_all(); continue; }
                
                if (kc == 127) {
                    if (f == fm_win && fm_sel >= 0) { fm_ask_delete(fm_sel); continue; }
                }
                
                if (f == writepad_win()) {
                    if (kc == 19) {
                        prompt_mode = MODE_WP_SAVE; run_open = 1; run_len = 0; run_buf[0] = 0;
                        wm_run_open("Save As", "DOCS/DOC.WRP"); continue;
                    }
                    if (kc == 15) {
                        prompt_mode = MODE_WP_OPEN; run_open = 1; run_len = 0; run_buf[0] = 0;
                        wm_run_open("Open", ""); continue;
                    }
                }
            }
            
            if ((kc >= 32 && kc < 127) || kc == 8 || kc == 127 || kc == 13 || kc == 10 || kc == 0x10 || kc == 0x11) {
                int f = wm_get_focused();
                if (!is_ui_overlay_open() && f >= 0 && f != term_window() && f != notepad_win()) {
                    if (f == fm_win && kc >= 32 && kc < 127) { fm_typeahead_char(kc); continue; }
                    wm_send_input(f, kc, 0, 0); continue;
                }
            }
            
            if (!is_ui_overlay_open()) {
                if (wm_window_alive(wyrm_win()) && wm_get_focused() == wyrm_win()) wyrm_key(kc);
                else if (wm_window_alive(minesweeper_win()) && wm_get_focused() == minesweeper_win()) minesweeper_key(kc);
                else if (wm_window_alive(notepad_win()) && wm_get_focused() == notepad_win()) notepad_key(kc);
                else if (fm_key(kc)) {}
                else if (wm_window_alive(term_window()) && wm_get_focused() == term_window()) term_handle_char(kc);
            }
        }
        
        if (wm_taskbar_tick()) {
            if (activity) { idle_sec = 0; activity = 0; } else idle_sec++;
            if (saver_on && !screen_off && idle_sec >= saver_timeout) {
                if (pm_note >= 0) { speaker_off(); pm_note = -1; pm_src = 0; }
                if (sfx_on) { speaker_note(392, 12000); speaker_note(262, 16000); }
                palette_fade_out(24); screensaver_init(); screen_off = 1;
            }
        }
        
        int mouse_active = mouse_poll(&x, &y, &b);
        wm_rubberband_tick(x, y, b);
        
        int wheel_delta = mouse_get_wheel();
        if (wheel_delta != 0) {
            int hw = wm_body_at(x, y);
            if (hw >= 0) wm_send_input(hw, wheel_delta > 0 ? 4 : 5, x, y);
        }
        
        int any_input = woke || mouse_active;
        
        if (screen_off && any_input) {
            screensaver_cleanup(); screen_off = 0; idle_sec = 0;
            wm_repaint_all(); wm_repaint_all(); palette_fade_in(24);
            last_mx = x; last_my = y; last_buttons = b; woke = 0; continue;
        }
        
        if (screen_off) {
            if (!mouse_active) { screensaver_tick(); __asm__ volatile("hlt"); }
            continue;
        }
        
        if (!mouse_active) {
            if (woke) activity = 1;
            kernel_idle_loops++; __asm__ volatile("hlt"); continue;
        }
        
        activity = 1; sysmon_activity();
        
        if (x != last_mx || y != last_my) {
            if (drag_icon_id >= 0) {
                int new_x = x - drag_icon_off_x; int new_y = y - drag_icon_off_y;
                if (new_x < 0) new_x = 0; if (new_y < 0) new_y = 0;
                if (new_x > FB_WIDTH - 40) new_x = FB_WIDTH - 40;
                if (new_y > FB_HEIGHT - 80) new_y = FB_HEIGHT - 80;
                wm_set_icon_pos(drag_icon_id, new_x, new_y); wm_repaint_all();
            }
            
            if (last_mx >= 0) wm_damage_screen(last_mx - 4, last_my - 4, 24, 24);
            wm_damage_screen(x - 4, y - 4, 24, 24);
            
            wm_menu_update_hover(x, y); wm_popup_menu_hover(x, y); wm_tooltip_update(x, y, now_ms());
            
            if (drag_id < 0 && resize_id < 0 && pen_win < 0 && !wm_dialog_active()) {
                int hw = wm_body_at(x, y);
                if (hw >= 0) wm_send_input(hw, WM_EV_MOVE, x, y);
            }
            
            last_mx = x; last_my = y; wm_redraw();
        }
        
        woke = 1; sysmon_activity();
        mouse_set_cursor(wm_cursor_kind_at(x, y));
        
        {
            int pressed  = (b & 1) && !(last_buttons & 1);
            int released = !(b & 1) && (last_buttons & 1);
            int rpressed = (b & 2) && !(last_buttons & 2);
            last_buttons = b;
            
            if (rpressed) {
                if (wm_popup_menu_is_open()) { wm_popup_menu_close(); fm_menu_open = -1; }
                else if (wm_ctx_is_open()) wm_ctx_close();
                else if (y >= FB_HEIGHT - 24 && x >= FB_WIDTH - 90) clock_launch();
                else {
                    int tab = wm_taskbar_at(x, y);
                    if (tab >= 0) {
                        taskbar_ctx_win = tab;
                        wm_popup_menu_open(x, y, taskbar_ctx_items, 1, -1, taskbar_ctx_cb);
                    } else {
                        int t = wm_titlebar_at(x, y);
                        int bd = wm_body_at(x, y);
                        if (t >= 0) {
                            wm_focus(t); titlebar_ctx_win = t;
                            wm_popup_menu_open(x, y, tb_ctx_items, 4, 2, titlebar_ctx_cb);
                        } else if (bd >= 0) {
                            if (bd == notepad_win()) if (tapioca_clipboard_get_text(clip_scratch, sizeof(clip_scratch))) notepad_paste(clip_scratch);
                            else if (bd == fm_win && fm_sel >= 0) {
                                static const char *fm_ctx_items[] = { "Open", "Open With...", "Delete", "Rename", "Properties" };
                                wm_popup_menu_open(x, y, fm_ctx_items, 5, -1, fm_context_menu_cb);
                            }
                        } else {
                            wm_popup_menu_open(x, y, desk_ctx_items, 4, -1, desktop_ctx_cb);
                        }
                    }
                }
            }
            else if (pressed) {
                if (wm_balloon_click(x, y)) {}
                else if (wm_popup_menu_is_open() && !fm_menu_strip_click(x, y)) wm_popup_menu_click(x, y);
                else if (wm_ctx_is_open()) { wm_ctx_click(x, y); wm_ctx_close(); }
                else if (wm_dialog_active()) wm_dialog_click(x, y);
                else if (wm_about_is_open()) { 
                    if (wm_about_ok_at(x, y) || wm_about_close_at(x, y)) {
                        wm_about_close(); 
                    }
                }
                else if (wm_help_is_open()) wm_help_close();
                else if (run_open) {
                    if (wm_run_ok_at(x, y)) prompt_execute();
                    else if (wm_run_dropdown_at(x, y)) {
                        int count = run_mru_count();
                        if (count > 0) {
                            const char *items[5];
                            for (int i = 0; i < count; i++) items[i] = run_mru_get(i);
                            wm_popup_menu_open(x, y + 22, items, count, -1, run_mru_callback);
                        }
                    } else if (wm_run_cancel_at(x, y) || wm_run_close_at(x, y)) {
                        wm_run_close(); run_open = 0; run_len = 0; run_buf[0] = 0; prompt_mode = MODE_RUN;
                    }
                } else if (wm_menu_is_open()) {
                    int item = -1;
                    if (wm_menu_click(x, y, &item)) {
                        wm_menu_set_open(0);
                        if (item == 0) app_files();
                        else if (item == 1) control_launch();
                        else if (item == 2) notepad_launch();
                        else if (item == 3) paint_launch();
                        else if (item == 4) app_calc();
                        else if (item == 5) taskmanager_launch();
                        else if (item == 6) mediaplayer_launch("");
                        else if (item == 7) wyrm_launch();
                        else if (item == 8) minesweeper_launch();
                        else if (item == 9) bezdemo_launch();
                        else if (item == 10) iconstudio_launch();
                        else if (item == 11) app_help();
                        else if (item == 12) wm_about_open();
                        else if (item == 13) ask_shutdown();
                        else if (item == 14) strat3d_launch();
                        else if (item == 15) encyclopedia_launch();
                        else if (item == 16) writepad_launch();
                        else if (item == 17) welcome_launch();
                    } else wm_menu_set_open(0);
                }
                else if (y >= FB_HEIGHT - 24 && x >= FB_WIDTH - 90) {
                    calendar_launch();
                }
                else if (wm_window_at(x, y) < 0 && wm_showdesk_at(x, y)) show_desktop_toggle();
                else if (wm_window_at(x, y) < 0 && wm_mute_at(x, y)) vol_mixer_toggle(x, y);
                else if (wm_window_at(x, y) < 0 && wm_start_click(x, y)) wm_menu_set_open(1);
                else {
                    int tab = (wm_window_at(x, y) < 0) ? wm_taskbar_at(x, y) : -1;
                    if (tab >= 0) wm_focus(tab);
                    else {
                        if (wm_mouse_press(x, y) >= 0) {}
                        else if (wm_widget_press(x, y)) {}
                        else {
                            int c = wm_closebox_at(x, y);
                            if (c >= 0) { 
                                if (c == wm_get_focused()) {
                                    if (c == notepad_win() && notepad_is_dirty()) {
                                        pending_close_win = c;
                                        wm_popup_adv("Notepad", "Save changes before closing?", DLG_ICON_QUESTION, DLG_BTN_YES_NO_CANCEL, notepad_guard_cb);
                                    } else {
                                        wm_close(c); 
                                    }
                                } else {
                                    wm_focus(c); 
                                }
                            }
                            else {
                                int m = wm_minbox_at(x, y);
                                if (m >= 0) { if (m == wm_get_focused()) wm_minimize(m); else wm_focus(m); }
                                else {
                                    int xb = wm_maxbox_at(x, y);
                                    if (xb >= 0) {
                                        if (xb == wm_get_focused()) { if (wm_is_snapped(xb)) wm_restore_geom(xb); else wm_snap(xb, 2); }
                                        else wm_focus(xb);
                                    } else {
                                        int g = wm_resize_at(x, y);
                                        if (g >= 0) {
                                            if (g == wm_get_focused()) {
                                                int wx, wy, ww, wh;
                                                resize_id = g; wm_focus(g);
                                                wm_get_pos(g, &wx, &wy); wm_get_size(g, &ww, &wh);
                                                resize_ox = ww - (x - wx); resize_oy = wh - (y - wy);
                                                wm_set_ghost_rect(wx, wy, ww, wh);
                                            } else wm_focus(g);
                                        } else {
                                            int t = wm_titlebar_at(x, y);
                                            if (t >= 0) {
                                                int wx, wy, ww, wh;
                                                if (wm_is_snapped(t)) wm_restore_geom(t);
                                                if (t == wm_get_focused()) {
                                                    drag_id = t; wm_focus(t); 
                                                    wm_get_pos(t, &wx, &wy); wm_get_size(t, &ww, &wh);
                                                    grab_dx = x - wx; grab_dy = y - wy; 
                                                    wm_set_ghost_rect(wx, wy, ww, wh);
                                                } else wm_focus(t);
                                            } else if (kbd_alt_down()) {
                                                int aw = wm_window_at(x, y);
                                                if (aw >= 0) {
                                                    int wx, wy, ww, wh;
                                                    if (wm_is_snapped(aw)) wm_restore_geom(aw);
                                                    drag_id = aw; wm_focus(aw); 
                                                    wm_get_pos(aw, &wx, &wy); wm_get_size(aw, &ww, &wh);
                                                    grab_dx = x - wx; grab_dy = y - wy; 
                                                    wm_set_ghost_rect(wx, wy, ww, wh);
                                                }
                                            } else {
                                                int bd = wm_body_at(x, y);
                                                if (bd >= 0) {
                                                    if (!wm_consume_body_click(x, y)) {
                                                        pen_win = bd; wm_focus(bd);
                                                        wm_send_input(bd, WM_EV_DOWN, x, y);
                                                    }
                                                } else {
                                                    int wd = wm_window_at(x, y);
                                                    if (wd >= 0) wm_focus(wd);
                                                    else {
                                                        int ic = wm_icon_at(x, y);
                                                        if (ic >= 0) {
                                                            drag_icon_id = ic;
                                                            int ix, iy; wm_get_icon_pos(ic, &ix, &iy);
                                                            drag_icon_off_x = x - ix; drag_icon_off_y = y - iy;
                                                            uint32_t t = now_ms();
                                                            if (ic == last_icon_click_idx && (t - last_icon_click_ms) < 400) {
                                                                drag_icon_id = -1;
                                                                if (ic == 0) app_files();
                                                                else if (ic == 1) paint_launch();
                                                                else if (ic == 2) app_term();
                                                                else if (ic == 3) viewer_launch("");
                                                                last_icon_click_idx = -1;
                                                            } else {
                                                                wm_set_selected_icon(ic);
                                                                last_icon_click_idx = ic; last_icon_click_ms = t;
                                                            }
                                                        } else wm_set_selected_icon(-1);
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            else if (released) {
                if (drag_icon_id >= 0) { drag_icon_id = -1; save_icon_layout(); }
                if (pen_win >= 0) { wm_send_input(pen_win, WM_EV_UP, x, y); pen_win = -1; }
                wm_mouse_release(); wm_widget_release();
                
                if (resize_id >= 0) {
                    int wx, wy;
                    wm_get_pos(resize_id, &wx, &wy);
                    int new_w = (x - wx) + resize_ox;
                    int new_h = (y - wy) + resize_oy;
                    wm_clear_ghost_rect();
                    wm_resize(resize_id, new_w, new_h);
                } else if (drag_id >= 0) {
                    int ww, wh;
                    int final_x = x - grab_dx;
                    int final_y = y - grab_dy;
                    wm_get_size(drag_id, &ww, &wh);
                    wm_clear_ghost_rect();
                    
                    if (final_y <= 0) wm_snap(drag_id, 2);
                    else if (final_x <= 0) wm_snap(drag_id, 0);
                    else if (final_x + ww >= FB_WIDTH) wm_snap(drag_id, 1);
                    else wm_move(drag_id, final_x, final_y);
                }
                drag_id = -1; resize_id = -1;
            }
            else if (!wm_dialog_active()) {
                wm_widget_move(x, y);
                if (resize_id >= 0) {
                    int wx, wy;
                    wm_get_pos(resize_id, &wx, &wy);
                    int new_w = (x - wx) + resize_ox;
                    int new_h = (y - wy) + resize_oy;
                    if (new_w < 80) new_w = 80; 
                    if (new_h < 60) new_h = 60; 
                    wm_set_ghost_rect(wx, wy, new_w, new_h);
                } else if (drag_id >= 0) {
                    int ww, wh;
                    wm_get_size(drag_id, &ww, &wh);
                    wm_set_ghost_rect(x - grab_dx, y - grab_dy, ww, wh);
                } else if (pen_win >= 0) {
                    wm_send_input(pen_win, WM_EV_MOVE, x, y);
                }
            }
        }
    }
}