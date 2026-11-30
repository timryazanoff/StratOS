#ifndef AC97_H
#define AC97_H

#include <types.h>

int  ac97_init(void);
void ac97_play_pcm(const int16_t *buffer, uint32_t frames, uint32_t sample_rate);
void ac97_stop(void);
void ac97_tick(void);
void ac97_play_boot_chime(void);

#endif /* AC97_H */