#ifndef STRATOS_VMM_H
#define STRATOS_VMM_H

#include <types.h>

/* Page Table Entry Flags */
#define PTE_PRESENT   0x001
#define PTE_WRITABLE  0x002
#define PTE_USER      0x004
#define PTE_PWT       0x008
#define PTE_PCD       0x010
#define PTE_ACCESSED  0x020
#define PTE_DIRTY     0x040

typedef struct {
    uint32_t page_dirs_created;
    uint32_t page_dirs_destroyed;
    uint32_t pages_mapped;
    uint32_t pages_unmapped;
    uint32_t context_switches;
} vmm_stats_t;

void      vmm_init(void);
uint32_t *vmm_create_page_directory(void);
void      vmm_destroy_page_directory(uint32_t *pd);
int       vmm_map_page(uint32_t *pd, uint32_t virt, uint32_t phys, uint32_t flags);
int       vmm_unmap_page(uint32_t *pd, uint32_t virt);
uint32_t  vmm_get_physical(uint32_t *pd, uint32_t virt);
void      vmm_switch_page_directory(uint32_t *pd);
void      vmm_invalidate_page(uint32_t virt_addr);
void      vmm_flush_tlb(void);
const vmm_stats_t *vmm_get_stats(void);

#endif /* STRATOS_VMM_H */