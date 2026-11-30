#ifndef RIGA_IDT_H
#define RIGA_IDT_H

#include <types.h>

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  type_attr;
    uint16_t offset_high;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

void idt_init(void);
void idt_set_gate_user(uint8_t num, uint32_t base, uint16_t sel);

#endif /* RIGA_IDT_H */