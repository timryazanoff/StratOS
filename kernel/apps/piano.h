#ifndef RIGA_APP_PIANO_H
#define RIGA_APP_PIANO_H

#include <types.h>

typedef void (*piano_on_fn)(uint32_t freq);
typedef void (*piano_off_fn)(void);

void piano_init(piano_on_fn on, piano_off_fn off);
void piano_launch(void);
int  piano_win(void);
void piano_kb_on(int note);
void piano_kb_off(void);
void piano_mute(void);
void piano_safety(void);

#endif /* RIGA_APP_PIANO_H */