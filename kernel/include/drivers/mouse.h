#ifndef RIGA_MOUSE_H
#define RIGA_MOUSE_H

#include <types.h>

/* Initialize PS/2 mouse and draw the cursor at screen center */
void mouse_init(void);

/* If the mouse moved since last call: redraw cursor, fill outputs, return 1 */
int mouse_poll(int *x, int *y, int *buttons);

/* Step aside / reappear without moving (for full-scene redraws) */
void mouse_hide(void);
void mouse_show(void);

/* Cursor sprites */
#define MOUSE_ARROW 0
#define MOUSE_CROSS 1
#define MOUSE_HAND  2
#define MOUSE_IBEAM 3

void mouse_set_cursor(int kind);
int mouse_get_wheel(void);

#endif /* RIGA_MOUSE_H */