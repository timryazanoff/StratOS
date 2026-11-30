#ifndef RIGA_SCREENSAVER_H
#define RIGA_SCREENSAVER_H

#include <types.h>

/* Initializes the starfield and clears the screen to black */
void screensaver_init(void);

/* Calculates and draws the next frame. Call this in the idle loop. */
void screensaver_tick(void);

/* Stops the animation engine. Call this on any wake-up event. */
void screensaver_cleanup(void);

#endif /* RIGA_SCREENSAVER_H */