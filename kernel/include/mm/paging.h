#ifndef RIGA_PAGING_H
#define RIGA_PAGING_H

#include <types.h>

#define PAGE_SIZE       4096
#define PAGE_DIR_SIZE   1024
#define PAGE_TABLE_SIZE 1024

#define IDENTITY_MAP_TABLES 4   /* 4 × 4 MB = 16 MB identity mapped */
#define DYNAMIC_MAP_TABLES  8   /* 8 additional tables for dynamic mapping */

/* Page flags */
#define PAGE_PRESENT   0x01
#define PAGE_WRITABLE  0x02
#define PAGE_USER      0x04

void paging_init(void);
int paging_is_enabled(void);

void paging_map_page(uint32_t virtual_addr, uint32_t physical_addr, uint32_t flags);
void paging_unmap_page(uint32_t virtual_addr);

#endif /* RIGA_PAGING_H */