#ifndef RIGA_PMM_H
#define RIGA_PMM_H

#include <types.h>

#define PAGE_SIZE 4096

void pmm_init(void);
void *pmm_alloc_page(void);
void pmm_free_page(void *addr);
uint32_t pmm_get_free_page_count(void);
uint32_t pmm_get_total_page_count(void);

uint32_t pmm_get_total_pages(void);
uint32_t pmm_get_free_pages(void);
uint32_t pmm_get_used_pages(void);

#endif /* RIGA_PMM_H */