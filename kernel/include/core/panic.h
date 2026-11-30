#ifndef RIGA_PANIC_H
#define RIGA_PANIC_H

#include <types.h>

/* 
 * Halts the kernel safely after printing a fatal error message.
 * Disables interrupts to prevent further hardware events.
 */
void panic(const char *message);

#endif /* RIGA_PANIC_H */