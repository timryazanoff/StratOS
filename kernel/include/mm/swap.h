#ifndef STRATOS_SWAP_H
#define STRATOS_SWAP_H

#include <types.h>

void swap_init(void);
int  swap_alloc_slot(void);
void swap_free_slot(int slot);
void swap_write_page(int slot, void *phys_addr);
void swap_read_page(int slot, void *phys_addr);
void swap_get_stats(uint32_t *hits, uint32_t *faults);

#endif