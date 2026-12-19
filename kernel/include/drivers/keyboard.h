#ifndef RIGA_KEYBOARD_H
#define RIGA_KEYBOARD_H

void keyboard_init(void);
const char *keyboard_get_buffer(void);

int  kbd_alt_down(void);

int kbd_caps_lock(void);
int kbd_num_lock(void);

#endif /* RIGA_KEYBOARD_H */