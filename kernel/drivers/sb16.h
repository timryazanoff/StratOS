#ifndef SB16_H
#define SB16_H

#include <types.h>

int  sb16_init(void);
void sb16_play(const uint8_t *samples, uint32_t count, uint32_t sample_rate);
void sb16_play_16bit(const int16_t* buffer, uint32_t samples, uint32_t rate);
void sb16_stop(void);
void sb16_play_boot_chime(void);
void sb16_play_wav(const char* filename);
uint8_t sb16_get_amplitude(void);
void sb16_irq_handler(void);
void sb16_cleanup(void);

/* Call this in the main.c while(1) loop to feed long-form audio */
void sb16_stream_tick(void);

#endif /* SB16_H */