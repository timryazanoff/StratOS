#ifndef RIGA_HEAP_H
#define RIGA_HEAP_H

#include <types.h>

#define KHEAP_START        0x02000000  /* 32 MB virtual address */
#define KHEAP_INITIAL_SIZE 0x00100000  /* 1 MB initial heap size */

void heap_init(void);
void heap_get_stats(uint32_t *total_bytes, uint32_t *used_bytes);
void *kmalloc(uint32_t size);
void kfree(void *ptr);

#endif /* RIGA_HEAP_H */