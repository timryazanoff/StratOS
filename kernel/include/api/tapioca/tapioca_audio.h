#ifndef API_TAPIOCA_AUDIO_H
#define API_TAPIOCA_AUDIO_H

#include <types.h>

/* ==========================================
 * STRATAPIOCA AUDIO MODULE
 * Abstracts SB16, OPL3, and PC Speaker into 
 * a unified, hardware-agnostic SDK.
 * ========================================== */

/* Device Telemetry */
const char* strat_audio_get_device_name(void);

/* Digital Audio (WAV/PCM) */
int  strat_audio_play_wav(const char* filepath);
void strat_audio_stop_wav(void);

/* FM Synthesis / MIDI (OPL3) */
void strat_audio_midi_on(uint8_t note, uint8_t velocity);
void strat_audio_midi_off(uint8_t note);

/* PC Speaker (Fallback / Beeps) */
void strat_audio_speaker_on(uint32_t freq_hz);
void strat_audio_speaker_off(void);

#endif /* API_TAPIOCA_AUDIO_H */