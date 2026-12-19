#ifndef STRATOS_HAL_AUDIO_H
#define STRATOS_HAL_AUDIO_H

#include <types.h>

/* ==========================================
 * AUDIO HARDWARE IDENTIFIERS
 * ========================================== */
typedef enum {
    AUDIO_HW_NONE = 0,
    AUDIO_HW_SB16 = 1,
    AUDIO_HW_AC97 = 2,
    AUDIO_HW_PC_SPEAKER = 3
} audio_hw_id_t;

/* ==========================================
 * THE UNIFIED AUDIO API
 * ========================================== */
 
/* Initialize all audio hardware. Returns the ID of the best available device. */
audio_hw_id_t hal_audio_init(void);

/* Get the enum ID of the currently active hardware */
audio_hw_id_t hal_audio_get_id(void);

/* Get human-readable name of current audio hardware */
const char* hal_audio_get_name(void);

/* Play raw 8-bit unsigned PCM data */
void hal_audio_play_pcm(const uint8_t *data, uint32_t length, uint32_t rate);

/* Stop all audio playback immediately */
void hal_audio_stop(void);

/* Set master volume (0-100) */
void hal_audio_set_volume(uint8_t percent);

/* Get current amplitude for visualizer (0-255) */
uint8_t hal_audio_get_amplitude(void);

/* Play the boot chime through the active backend */
void hal_audio_play_boot_chime(void);

/* Safe shutdown hook */
void hal_audio_cleanup(void);

#endif /* STRATOS_HAL_AUDIO_H */