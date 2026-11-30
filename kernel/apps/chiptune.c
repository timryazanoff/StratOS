#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>

static int ct_win = -1;
static char ct_song_name[13];

/* ---------- Port I/O ---------- */
static uint8_t spk_inb(uint16_t port) {
    uint8_t val;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}
static void spk_outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* ---------- Note Frequencies (Hz) ---------- */
/* C, C#, D, D#, E, F, F#, G, G#, A, A#, B for Octaves 3 to 6 */
static const uint16_t note_freqs[4][12] = {
    {131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247}, /* Oct 3 */
    {262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494}, /* Oct 4 */
    {523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988}, /* Oct 5 */
    {1046,1109,1175,1245,1319,1397,1480,1568,1661,1760,1865,1976} /* Oct 6 */
};

static void play_note(uint16_t freq, uint32_t duration_ms) {
    uint32_t div;
    uint8_t v;
    volatile uint32_t i;
    
    if (freq == 0) {
        /* Rest (Silence) */
        v = spk_inb(0x61);
        spk_outb(0x61, v & 0xFC);
        for (i = 0; i < duration_ms * 1000; i++); /* Crude delay */
        return;
    }

    div = 1193182 / freq;
    spk_outb(0x43, 0xB6);
    spk_outb(0x42, (uint8_t)(div & 0xFF));
    spk_outb(0x42, (uint8_t)((div >> 8) & 0xFF));
    
    v = spk_inb(0x61);
    spk_outb(0x61, v | 0x03); /* Turn on */
    
    for (i = 0; i < duration_ms * 1000; i++); /* Crude delay */
    
    v = spk_inb(0x61);
    spk_outb(0x61, v & 0xFC); /* Turn off */
}

/* ---------- MML Parser ---------- */
static void parse_and_play(uint8_t *data, int size) {
    int i = 0;
    int octave = 4;
    int tempo = 120;
    int default_len = 4; /* Quarter note */
    
    while (i < size) {
        char c = data[i++];
        
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        
        if (c == 'O' || c == 'o') {
            if (i < size && data[i] >= '0' && data[i] <= '9') {
                octave = data[i++] - '0';
                if (octave < 3) octave = 3;
                if (octave > 6) octave = 6;
            }
        } 
        else if (c == 'T' || c == 't') {
            /* Tempo parsing (simplified) */
            tempo = 0;
            while (i < size && data[i] >= '0' && data[i] <= '9') {
                tempo = tempo * 10 + (data[i++] - '0');
            }
            if (tempo == 0) tempo = 120;
        }
        else if (c == 'L' || c == 'l') {
            default_len = 0;
            while (i < size && data[i] >= '0' && data[i] <= '9') {
                default_len = default_len * 10 + (data[i++] - '0');
            }
            if (default_len == 0) default_len = 4;
        }
        else if (c == 'P' || c == 'p') {
            /* Pause/Rest */
            int len = default_len;
            if (i < size && data[i] >= '0' && data[i] <= '9') {
                len = data[i++] - '0';
            }
            uint32_t ms = (60000 * 4) / (tempo * len);
            play_note(0, ms);
        }
        else if (c >= 'A' && c <= 'G') {
            int note_idx = -1;
            if (c == 'C') note_idx = 0;
            else if (c == 'D') note_idx = 2;
            else if (c == 'E') note_idx = 4;
            else if (c == 'F') note_idx = 5;
            else if (c == 'G') note_idx = 7;
            else if (c == 'A') note_idx = 9;
            else if (c == 'B') note_idx = 11;
            
            if (note_idx >= 0) {
                if (i < size && (data[i] == '#' || data[i] == '+')) {
                    note_idx++;
                    i++;
                } else if (i < size && data[i] == '-') {
                    note_idx--;
                    i++;
                }
                
                int len = default_len;
                if (i < size && data[i] >= '0' && data[i] <= '9') {
                    len = data[i++] - '0';
                }
                
                uint16_t freq = note_freqs[octave - 3][note_idx % 12];
                uint32_t ms = (60000 * 4) / (tempo * len);
                
                play_note(freq, ms);
            }
        }
    }
}

/* ---------- UI Painter ---------- */
static void ct_paint(int win, int x, int y, int w, int h) {
    (void)win; (void)w; (void)h;
    
    /* GameBoy Green Chassis */
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREEN);
    wm_fill_rect(x, y, w, 1, FB_WHITE);
    wm_fill_rect(x, y, 1, h, FB_WHITE);
    wm_fill_rect(x + w - 1, y, 1, h, FB_DARK_GREY);
    wm_fill_rect(x, y + h - 1, w, 1, FB_DARK_GREY);
    
    /* Screen */
    wm_fill_rect(x + 10, y + 10, w - 20, 40, FB_DARK_GREY);
    wm_draw_text(x + 15, y + 15, "CHIPTUNE PLAYER", FB_LIGHT_GREEN);
    wm_draw_text(x + 15, y + 30, ct_song_name, FB_YELLOW);
    
    wm_draw_text(x + 10, y + 60, "FORMAT: MML (MUSIC MACRO LANG)", FB_BLACK);
    wm_draw_text(x + 10, y + 72, "O4 C4 D4 E4 F4 G4 A4 B4 C5", FB_DARK_GREY);
    wm_draw_text(x + 10, y + 90, "NOTE: CPU HALTS DURING PLAYBACK", FB_RED);
}

/* ---------- Launcher ---------- */
void chiptune_launch(const char *filename) {
    uint8_t buf[4096];
    int fsize, k;
    
    if (wm_window_alive(ct_win)) {
        wm_focus(ct_win);
        return;
    }
    
    for (k = 0; k < 12 && filename[k]; k++) ct_song_name[k] = filename[k];
    ct_song_name[k] = 0;
    
    ct_win = wm_create_window("CHIPTUNE", 180, 150, 240, 120);
    wm_set_content_handler(ct_win, ct_paint);
    wm_touch(ct_win);
    wm_redraw();
    fb_flush();
    
    fsize = pen_read_file(filename, buf, sizeof(buf));
    
    /* Fallback: If launched from Start Menu or file missing, play hardcoded demo */
    if (fsize <= 0 || filename[0] == '\0') {
        const char *demo = "T160 O5 L8 E E E C E G G O4 G O5 C G E A B A# A G E G A F G E C D B O4 A# A G";
        int k;
        for (k = 0; demo[k]; k++) buf[k] = demo[k];
        fsize = k;
    }
    
    parse_and_play(buf, fsize);
}