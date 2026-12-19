#include <hal/audio.h>
#include "../drivers/sb16.h"
#include <drivers/ac97.h>
#include <arch/x86/io.h>
#include <graphics/gfx_text.h>

/* ==========================================
 * BACKEND PROTOTYPES (Bridging the HAL to the Silicon)
 * These bypass the outdated headers and link directly 
 * to the bare-metal driver object files.
 * ========================================== */
extern void sb16_play_pcm(const uint8_t *pcm_data, uint32_t length, uint32_t rate);
extern void sb16_set_master_volume(uint8_t percent);
extern void ac97_set_master_volume(uint8_t percent);
/* ==========================================
 * INTERNAL STATE
 * ========================================== */
static audio_hw_id_t g_active_hw = AUDIO_HW_NONE;

static const char *g_hw_names[] = {
    "No Audio",
    "Sound Blaster 16",
    "AC97 PCI Audio",
    "PC Speaker (Fallback)"
};

/* ==========================================
 * PC SPEAKER FALLBACK ENGINE
 * Only used when ALL other hardware fails
 * ========================================== */
static void speaker_play_chime(void) {
    uint32_t i, div;
    uint8_t p;
    /* Simple 440Hz triangle wave for 0.2 seconds */
    div = 1193182 / 440;
    outb(0x43, 0xB6);
    outb(0x42, (uint8_t)(div & 0xFF));
    outb(0x42, (uint8_t)((div >> 8) & 0xFF));
    p = inb(0x61);
    outb(0x61, (uint8_t)(p | 3));
    for (i = 0; i < 2000000; i++) __asm__ volatile("nop");
    p = inb(0x61);
    outb(0x61, (uint8_t)(p & 0xFC));
}

/* ==========================================
 * THE UNIFIED API IMPLEMENTATION
 * ========================================== */
audio_hw_id_t hal_audio_init(void) {
    gfx_write_string("[HAL] Probing audio hardware...\n");
    
    /* Priority 1: AC'97 PCI */
    if (ac97_init() == 0) {
        g_active_hw = AUDIO_HW_AC97;
        gfx_write_string("[HAL] AC'97 PCI Audio online.\n");
        return g_active_hw;
    }
    
    /* Priority 2: Sound Blaster 16 ISA */
    if (sb16_init() == 0) {
        g_active_hw = AUDIO_HW_SB16;
        gfx_write_string("[HAL] Sound Blaster 16 online.\n");
        return g_active_hw;
    }
    
    /* Priority 3: PC Speaker Fallback */
    g_active_hw = AUDIO_HW_PC_SPEAKER;
    gfx_write_string("[HAL] WARNING: No dedicated audio. Using PC Speaker.\n");
    return g_active_hw;
}

audio_hw_id_t hal_audio_get_id(void) {
    return g_active_hw;
}

const char* hal_audio_get_name(void) {
    if (g_active_hw <= AUDIO_HW_PC_SPEAKER) return g_hw_names[g_active_hw];
    return g_hw_names[0];
}

void hal_audio_play_pcm(const uint8_t *data, uint32_t length, uint32_t rate) {
    switch (g_active_hw) {
        case AUDIO_HW_AC97:
            /* AC'97 expects 16-bit stereo frames. 
               For simplicity in V1, we only play the boot chime natively.
               Future: Add 8-to-16 bit conversion here. */
            break;
            
        case AUDIO_HW_SB16:
            sb16_play_pcm(data, length, rate);
            break;
            
        case AUDIO_HW_PC_SPEAKER:
            /* PC Speaker cannot play PCM. Just beep. */
            speaker_play_chime();
            break;
            
        default: break;
    }
}

void hal_audio_stop(void) {
    switch (g_active_hw) {
        case AUDIO_HW_AC97: ac97_stop(); break;
        case AUDIO_HW_SB16: sb16_stop(); break;
        case AUDIO_HW_PC_SPEAKER: {
            uint8_t p = inb(0x61);
            outb(0x61, (uint8_t)(p & 0xFC));
            break;
        }
        default: break;
    }
}

void hal_audio_set_volume(uint8_t percent) {
    switch (g_active_hw) {
        case AUDIO_HW_AC97: ac97_set_master_volume(percent); break;
        case AUDIO_HW_SB16: sb16_set_master_volume(percent); break;
        default: break; /* PC Speaker has no volume control */
    }
}

uint8_t hal_audio_get_amplitude(void) {
    switch (g_active_hw) {
        case AUDIO_HW_SB16: return sb16_get_amplitude();
        /* AC'97 amplitude requires reading DMA buffer position. Deferred. */
        default: return 0;
    }
}

void hal_audio_cleanup(void) {
    hal_audio_stop();
    if (g_active_hw == AUDIO_HW_SB16) {
        sb16_cleanup();
    }
    g_active_hw = AUDIO_HW_NONE;
}

void hal_audio_play_boot_chime(void) {
    switch (g_active_hw) {
        case AUDIO_HW_AC97: ac97_play_boot_chime(); break;
        case AUDIO_HW_SB16: sb16_play_boot_chime(); break;
        case AUDIO_HW_PC_SPEAKER: speaker_play_chime(); break;
        default: break;
    }
}