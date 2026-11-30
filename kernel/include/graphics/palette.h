#ifndef RIGA_PALETTE_H
#define RIGA_PALETTE_H

#include <types.h>

/* Load the RIGA palette immediately */
void palette_load_riga(void);

/* Load all-black palette (scene becomes invisible) */
void palette_load_black(void);

/* Fade the DAC from black up to the RIGA palette */
void palette_fade_in(int steps);

void palette_fade_out(int steps);

#endif /* RIGA_PALETTE_H */