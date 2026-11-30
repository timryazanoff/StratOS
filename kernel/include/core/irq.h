#ifndef RIGA_IRQ_H
#define RIGA_IRQ_H

#include <types.h>

typedef void (*irq_handler_t)(void);

void irq_register_handler(uint8_t irq, irq_handler_t handler);

#endif /* RIGA_IRQ_H */