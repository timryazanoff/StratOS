#ifndef RIGA_GDT_H
#define RIGA_GDT_H

#include <types.h>

void gdt_init(void);
void gdt_set_entry(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran);

#endif /* RIGA_GDT_H */