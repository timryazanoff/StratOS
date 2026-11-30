#ifndef RIGA_CORE_FAULT_H
#define RIGA_CORE_FAULT_H

#include <types.h>

/* Install the net: rewrite IDT gates 0..31 to the trampolines,
 * bring up the COM1 mirror.  Call once, right after idt_init(). */
void fault_net_install(void);

/* C end of the trampoline (called with a pointer to the pusha block) */
void fault_handler_c(const uint32_t *frame);

/* Deliberate divide-by-zero, for testing the net on command */
void fault_selftest(void);

#endif /* RIGA_CORE_FAULT_H */