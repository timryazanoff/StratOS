#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/wallpaper.h>
#include <fs/pen.h>
#include "../lib/string.h"

/* Bumped to 3MB to safely hold 1024x768 24-bit wallpapers */
#define MAX_BMP_SIZE (3 * 1024 * 1024)
static uint8_t bmp_buf[MAX_BMP_SIZE];

static int vw = -1;
static int img_w = 0;
static int img_h = 0;
static int disp_w = 0; /* The actual rendered width */
static int disp_h = 0; /* The actual rendered height */
static int img_off = 0;
static int top_down = 0;
static char err_msg[48] = "";
static char viewer_filename[13] = "";
static int vbtn_wp = -1;

struct bmp_file_hdr {
    uint16_t type;
    uint32_t size;
    uint16_t r1;
    uint16_t r2;
    uint32_t off;
} __attribute__((packed));

struct bmp_info_hdr {
    uint32_t size;
    int32_t w;
    int32_t h;
    uint16_t planes;
    uint16_t bpp;
    uint32_t comp;
} __attribute__((packed));

static uint8_t match_color(uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t qr = (uint16_t)r * 5 / 255;
    uint8_t qg = (uint16_t)g * 5 / 255;
    uint8_t qb = (uint16_t)b * 5 / 255;
    return 16 + (36 * qr) + (6 * qg) + qb;
}

static void viewer_paint(int win, int x, int y, int w, int h)
{
    int row, col, px, py, row_size, idx, src_row;
    int step_x, step_y, pos_y, pos_x, src_col, src_row_off;
    (void)win;
    (void)w;
    (void)h;
    
    wm_fill_rect(x, y, w, h, FB_DARK_GREY);
    
    if (err_msg[0]) {
        wm_draw_text(x + 10, y + 20, err_msg, FB_WHITE);
        return;
    }
    
    px = x + 10;
    py = y + 10;
    wm_fill_rect(px - 2, py - 2, disp_w + 4, disp_h + 4, FB_BLACK);
    
    row_size = ((img_w * 3 + 3) & ~3);
    
    /* FIXED-POINT DOWNSAMPLING ENGINE */
    /* We use 16.16 fixed-point math to avoid slow division in the render loop */
    step_x = (img_w << 16) / disp_w;
    step_y = (img_h << 16) / disp_h;
    pos_y = 0;
    
    for (row = 0; row < disp_h; row++) {
        src_row = top_down ? (pos_y >> 16) : (img_h - 1 - (pos_y >> 16));
        src_row_off = img_off + src_row * row_size;
        pos_x = 0;
        
        for (col = 0; col < disp_w; col++) {
            src_col = pos_x >> 16;
            idx = src_row_off + src_col * 3;
            
            if (idx + 2 < MAX_BMP_SIZE) {
                uint8_t b = bmp_buf[idx];
                uint8_t g = bmp_buf[idx + 1];
                uint8_t r = bmp_buf[idx + 2];
                fb_put_pixel(px + col, py + row, match_color(r, g, b));
            }
            pos_x += step_x;
        }
        pos_y += step_y;
    }
}

int viewer_handle_button(int id)
{
    if (id == vbtn_wp) {
        if (viewer_filename[0]) {
            if (wallpaper_load(viewer_filename) == 0) {
                uint8_t cfg[18];
                int n = pen_read_file("DESKTOP.CFG", cfg, 18);
                int k;
                if (n < 18) {
                    for (k = 0; k < 18; k++) cfg[k] = 0;
                    cfg[0] = 3;   cfg[1] = 1;   cfg[2] = 1;
                    cfg[3] = 60;  cfg[4] = 1;
                }
                for (k = 0; k < 13; k++) {
                    cfg[5 + k] = viewer_filename[k];
                }
                pen_write_file("DESKTOP.CFG", cfg, 18);
                wm_repaint_all();
            } else {
                wm_popup_adv("Wallpaper", "Error: Must be 640x480 24-bit!", DLG_ICON_ERR, DLG_BTN_OK, 0);
            }
        }
        return 1; 
    }
    return 0; 
}

void viewer_launch(const char *filename)
{
    int n, k;
    struct bmp_file_hdr *fh;
    struct bmp_info_hdr *ih;
    
    if (wm_window_alive(vw)) {
        wm_close(vw);
    }
    
    for (k = 0; k < 12 && filename && filename[k]; k++) {
        viewer_filename[k] = filename[k];
    }
    viewer_filename[k] = 0;
    
    if (!filename || !filename[0]) {
        strcpy(err_msg, "Open a .BMP from Files");
        img_w = 0; img_h = 0; disp_w = 0; disp_h = 0;
    } else {
        n = pen_read_file(filename, bmp_buf, MAX_BMP_SIZE);
        if (n < 54) {
            strcpy(err_msg, "Error: File too small or missing");
            img_w = 0; img_h = 0; disp_w = 0; disp_h = 0;
        } else {
            fh = (struct bmp_file_hdr *)bmp_buf;
            ih = (struct bmp_info_hdr *)(bmp_buf + 14);
            if (fh->type != 0x4D42 || ih->bpp != 24 || ih->comp != 0) {
                strcpy(err_msg, "Error: Only 24-bit uncompressed BMP");
                img_w = 0; img_h = 0; disp_w = 0; disp_h = 0;
            } else {
                err_msg[0] = 0;
                img_w = ih->w;
                top_down = (ih->h < 0);
                img_h = top_down ? -ih->h : ih->h;
                img_off = fh->off;
                
                /* DOWNSAMPLING LOGIC: Fit to max 580x400 bounding box */
                disp_w = img_w;
                disp_h = img_h;
                int max_w = 580;
                int max_h = 400;
                
                if (disp_w > max_w || disp_h > max_h) {
                    if (disp_w * max_h > disp_h * max_w) {
                        disp_h = (disp_h * max_w) / disp_w;
                        disp_w = max_w;
                    } else {
                        disp_w = (disp_w * max_h) / disp_h;
                        disp_h = max_h;
                    }
                }
            }
        }
    }
    
    vw = wm_create_window(
        "Viewer",
        150,
        80,
        disp_w > 0 ? disp_w + 24 : 220,
        disp_h > 0 ? disp_h + 68 : 104
    );
    wm_set_content_handler(vw, viewer_paint);
    vbtn_wp = wm_add_button_anchor(vw, 8, 8, 100, 20, "Set as WP", WM_ANCHOR_BL);
    wm_touch(vw);
}

int viewer_win(void)
{
    return vw;
}