#ifndef RIGA_KEYBOARD_H
#define RIGA_KEYBOARD_H

void keyboard_init(void);
const char *keyboard_get_buffer(void);

int  kbd_alt_down(void);

#endif /* RIGA_KEYBOARD_H */