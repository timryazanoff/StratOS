#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>
#include <fs/pen.h>
#include "../drivers/sb16.h"
#include "wavplayer.h"

#define MAX_WAV_SIZE (512 * 1024)

#define BTN_PLAY_X 10
#define BTN_PLAY_Y 50
#define BTN_PLAY_W 60
#define BTN_PLAY_H 24

#define BTN_STOP_X 80
#define BTN_STOP_Y 50
#define BTN_STOP_W 60
#define BTN_STOP_H 24

static uint8_t wav_buf[MAX_WAV_SIZE];
static int ww = -1;
static char wav_name[13];
static char status_msg[64] = "";
static uint32_t p_sample_rate = 0;
static uint32_t p_data_offset = 0;
static uint32_t p_data_size = 0;
static int file_loaded = 0;

/* ---------- WAV Parser ---------- */
static int parse_wav(const uint8_t *buf, uint32_t size,
                     uint32_t *sample_rate, uint32_t *data_offset,
                     uint32_t *data_size)
{
    uint32_t offset = 12;
    int found_fmt = 0;
    int found_data = 0;

    if (size < 12) return -1;
    if (buf[0] != 'R' || buf[1] != 'I' || buf[2] != 'F' || buf[3] != 'F') return -1;
    if (buf[8] != 'W' || buf[9] != 'A' || buf[10] != 'V' || buf[11] != 'E') return -1;

    while (offset + 8 <= size) {
        const char *id = (const char *)&buf[offset];
        uint32_t c_size = *(uint32_t *)&buf[offset + 4];

        if (id[0] == 'f' && id[1] == 'm' && id[2] == 't' && id[3] == ' ') {
            if (offset + 8 + 16 > size) return -1;
            uint16_t audio_format = *(uint16_t *)&buf[offset + 8];
            uint16_t channels     = *(uint16_t *)&buf[offset + 10];
            *sample_rate          = *(uint32_t *)&buf[offset + 12];
            uint16_t bps          = *(uint16_t *)&buf[offset + 22];
            if (audio_format != 1 || channels != 1 || bps != 8) return -1;
            found_fmt = 1;
        }
        else if (id[0] == 'd' && id[1] == 'a' && id[2] == 't' && id[3] == 'a') {
            *data_offset = offset + 8;
            *data_size = c_size;
            if (*data_offset + *data_size > size) *data_size = size - *data_offset;
            found_data = 1;
            break;
        }
        offset += 8 + c_size;
        if (c_size % 2 != 0) offset++;
    }
    return (found_fmt && found_data) ? 0 : -1;
}

/* ---------- UI Painter ---------- */
static void wavplayer_paint(int win, int x, int y, int w, int h)
{
    int btn_text_x, btn_text_y;
    const font_t *f = font_get_default();
    (void)win; (void)w; (void)h;

    wm_draw_text(x + 10, y + 10, "STRATOS MEDIA PLAYER:", FB_BLACK);
    wm_draw_text(x + 10, y + 24, wav_name, FB_BLUE);
    wm_draw_text(x + 10, y + 70, status_msg, FB_DARK_GREY);

    /* PLAY Button */
    wm_fill_rect(x + BTN_PLAY_X, y + BTN_PLAY_Y, BTN_PLAY_W, BTN_PLAY_H, FB_LIGHT_GREY);
    wm_fill_rect(x + BTN_PLAY_X, y + BTN_PLAY_Y, BTN_PLAY_W, 1, FB_WHITE);
    wm_fill_rect(x + BTN_PLAY_X, y + BTN_PLAY_Y, 1, BTN_PLAY_H, FB_WHITE);
    wm_fill_rect(x + BTN_PLAY_X, y + BTN_PLAY_Y + BTN_PLAY_H - 1, BTN_PLAY_W, 1, FB_BLACK);
    wm_fill_rect(x + BTN_PLAY_X + BTN_PLAY_W - 1, y + BTN_PLAY_Y, 1, BTN_PLAY_H, FB_BLACK);
    btn_text_x = x + BTN_PLAY_X + (BTN_PLAY_W - font_string_width("PLAY", f)) / 2;
    btn_text_y = y + BTN_PLAY_Y + (BTN_PLAY_H - f->height) / 2;
    wm_draw_text(btn_text_x, btn_text_y, "PLAY", FB_BLACK);

    /* STOP Button */
    wm_fill_rect(x + BTN_STOP_X, y + BTN_STOP_Y, BTN_STOP_W, BTN_STOP_H, FB_LIGHT_GREY);
    wm_fill_rect(x + BTN_STOP_X, y + BTN_STOP_Y, BTN_STOP_W, 1, FB_WHITE);
    wm_fill_rect(x + BTN_STOP_X, y + BTN_STOP_Y, 1, BTN_STOP_H, FB_WHITE);
    wm_fill_rect(x + BTN_STOP_X, y + BTN_STOP_Y + BTN_STOP_H - 1, BTN_STOP_W, 1, FB_BLACK);
    wm_fill_rect(x + BTN_STOP_X + BTN_STOP_W - 1, y + BTN_STOP_Y, 1, BTN_STOP_H, FB_BLACK);
    btn_text_x = x + BTN_STOP_X + (BTN_STOP_W - font_string_width("STOP", f)) / 2;
    btn_text_y = y + BTN_STOP_Y + (BTN_STOP_H - f->height) / 2;
    wm_draw_text(btn_text_x, btn_text_y, "STOP", FB_BLACK);
}

/* ---------- Input Handler ---------- */
static void wavplayer_input(int win, int ev, int x, int y)
{
    int i;
    (void)win;
    if (ev == WM_EV_DOWN) {
        /* PLAY Button */
        if (file_loaded && x >= BTN_PLAY_X && x < BTN_PLAY_X + BTN_PLAY_W &&
            y >= BTN_PLAY_Y && y < BTN_PLAY_Y + BTN_PLAY_H) {
            const char *s = "PLAYING AUDIO...";
            for (i = 0; s[i]; i++) status_msg[i] = s[i]; status_msg[i] = 0;
            wm_touch(ww);
            
            /* Fire the Sound Blaster 16 Asynchronously! */
            sb16_play(wav_buf + p_data_offset, p_data_size, p_sample_rate);
            return;
        }
        
        /* STOP Button */
        if (x >= BTN_STOP_X && x < BTN_STOP_X + BTN_STOP_W &&
            y >= BTN_STOP_Y && y < BTN_STOP_Y + BTN_STOP_H) {
            const char *s = "STOPPED.";
            for (i = 0; s[i]; i++) status_msg[i] = s[i]; status_msg[i] = 0;
            wm_touch(ww);
            
            sb16_stop();
            return;
        }
    }
}

/* ---------- Launcher ---------- */
void wavplayer_launch(const char *filename)
{
    int n, i;
    if (wm_window_alive(ww)) wm_close(ww);
    file_loaded = 0;

    n = pen_read_file(filename, wav_buf, MAX_WAV_SIZE);
    if (n < 44) {
        const char *e = "ERR: FILE TOO SMALL";
        for (i = 0; e[i]; i++) status_msg[i] = e[i]; status_msg[i] = 0;
        ww = wm_create_window("MEDIA PLAYER", 150, 100, 260, 110);
        wm_set_content_handler(ww, wavplayer_paint);
        return;
    }

    if (parse_wav(wav_buf, n, &p_sample_rate, &p_data_offset, &p_data_size) != 0) {
        const char *e = "ERR: NOT 8-BIT MONO PCM";
        for (i = 0; e[i]; i++) status_msg[i] = e[i]; status_msg[i] = 0;
        ww = wm_create_window("MEDIA PLAYER", 150, 100, 260, 110);
        wm_set_content_handler(ww, wavplayer_paint);
        return;
    }

    for (i = 0; filename[i] && i < 12; i++) wav_name[i] = filename[i];
    wav_name[i] = 0;

    const char *s = "READY. CLICK PLAY.";
    for (i = 0; s[i]; i++) status_msg[i] = s[i]; status_msg[i] = 0;
    file_loaded = 1;

    ww = wm_create_window("MEDIA PLAYER", 150, 100, 260, 110);
    wm_set_content_handler(ww, wavplayer_paint);
    wm_set_input_handler(ww, wavplayer_input);
    wm_touch(ww);
}

int wavplayer_win(void) { return ww; }
void wavplayer_stop(void) { sb16_stop(); }