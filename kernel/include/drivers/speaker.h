#ifndef RIGA_DRV_SPEAKER_H
#define RIGA_DRV_SPEAKER_H

#include <types.h>

void speaker_on(uint32_t freq);
void speaker_off(void);
void speaker_note(uint32_t freq, int loops);

#endif /* RIGA_DRV_SPEAKER_H */