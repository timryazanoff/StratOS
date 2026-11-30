#ifndef RIGA_CANVAS_H
#define RIGA_CANVAS_H

#include <types.h>

#define CANVAS_BG          3   /* Desktop field: TEAL depth */
#define CANVAS_WATERMARK   15  /* BONE signature */

void canvas_init(void);
void canvas_draw_watermark(void);

#endif /* RIGA_CANVAS_H */