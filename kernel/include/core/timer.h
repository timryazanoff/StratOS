#ifndef RIGA_TIMER_H
#define RIGA_TIMER_H

#include <types.h>

void timer_tick(void);
void timer_check_schedule(void);
uint32_t timer_get_seconds(void);

#endif /* RIGA_TIMER_H */