#include <core/irq.h>
#include <core/sched.h> /* CRITICAL: Wakes the Temporal Engine */
#include <types.h>
#include <arch/x86/pic.h>
#include "../drivers/sb16.h"

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static irq_handler_t irq_handlers[16] = {0};

void irq_register_handler(uint8_t irq, irq_handler_t handler) {
    if (irq < 16) irq_handlers[irq] = handler;
}

void irq_handler(int int_no) {
    int irq = int_no - 32;
    
    if (int_no == 37) sb16_irq_handler();
    
    if (irq >= 0 && irq < 16 && irq_handlers[irq] != 0) {
        irq_handlers[irq]();
    }
    
    if (int_no >= 40) outb(0xA0, 0x20);
    outb(0x20, 0x20);

    /* THE TEMPORAL ENGINE STRIKES */
    if (irq == 0) {
        sched_yield();
    }
}