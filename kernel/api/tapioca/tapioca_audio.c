#include <api/tapioca/tapioca_audio.h>
#include <hal/audio.h>
#include "../drivers/sb16.h"
#include <drivers/opl3_seq.h>
#include <arch/x86/io.h>
#include <fs/vfs.h>
#include <lib/libstrat.h>

/* Internal buffer for loading WAV files from the VFS */
static uint8_t g_wav_buf[65536];

/* ==========================================
 * DEVICE TELEMETRY
 * ========================================== */
const char* strat_audio_get_device_name(void) {
    return hal_audio_get_name();
}

/* ==========================================
 * DIGITAL AUDIO (WAV/PCM)
 * ========================================== */
int strat_audio_play_wav(const char* filepath) {
    int n = vfs_read_file(filepath, g_wav_buf, sizeof(g_wav_buf));
    if (n < 44) return -1; /* Too small for WAV header */
    if (g_wav_buf[0] != 'R' || g_wav_buf[8] != 'W') return -1; /* Not a WAV */

    uint32_t rate = g_wav_buf[24] | (g_wav_buf[25] << 8) | (g_wav_buf[26] << 16) | (g_wav_buf[27] << 24);
    int offset = 12;
    
    while (offset < n - 8) {
        if (g_wav_buf[offset] == 'd' && g_wav_buf[offset+1] == 'a' &&
            g_wav_buf[offset+2] == 't' && g_wav_buf[offset+3] == 'a') {
            
            uint32_t chunk_size = g_wav_buf[offset+4] | (g_wav_buf[offset+5] << 8) |
                                  (g_wav_buf[offset+6] << 16) | (g_wav_buf[offset+7] << 24);
            offset += 8;
            if (offset + chunk_size > (uint32_t)n) chunk_size = n - offset;

            /* Route to Sound Blaster 16 if present */
            if (hal_audio_get_name()[0] == 'S') {
                extern void sb16_play_pcm(const uint8_t *pcm_data, uint32_t length, uint32_t rate);
                sb16_play_pcm(g_wav_buf + offset, chunk_size, rate);
            }
            return 0; /* Success */
        }
        
        /* Skip non-data chunks */
        uint32_t chunk_size = g_wav_buf[offset+4] | (g_wav_buf[offset+5] << 8) |
                              (g_wav_buf[offset+6] << 16) | (g_wav_buf[offset+7] << 24);
        offset += 8 + chunk_size;
        if (chunk_size % 2 != 0) offset++;
    }
    return -1; /* Data chunk not found */
}

void strat_audio_stop_wav(void) {
    if (hal_audio_get_name()[0] == 'S') {
        sb16_stop();
    }
}

/* ==========================================
 * FM SYNTHESIS / MIDI (OPL3)
 * ========================================== */
void strat_audio_midi_on(uint8_t note, uint8_t velocity) {
    opl3_seq_note_on(note, velocity);
}

void strat_audio_midi_off(uint8_t note) {
    opl3_seq_note_off(note);
}

/* ==========================================
 * PC SPEAKER (FALLBACK / BEEPS)
 * ========================================== */
void strat_audio_speaker_on(uint32_t freq_hz) {
    uint32_t div;
    uint8_t p;
    if (freq_hz == 0) freq_hz = 1;
    div = 1193182 / freq_hz;
    
    outb(0x43, 0xB6);
    outb(0x42, (uint8_t)(div & 0xFF));
    outb(0x42, (uint8_t)((div >> 8) & 0xFF));
    
    p = inb(0x61);
    outb(0x61, (uint8_t)(p | 3));
}

void strat_audio_speaker_off(void) {
    uint8_t p = inb(0x61);
    outb(0x61, (uint8_t)(p & 0xFC));
}