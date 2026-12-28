#include <mm/paging.h>
#include <mm/pmm.h>      /* ADDED: Resolves pmm_alloc_page implicit declaration */
#include <mm/swap.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

#define PTE_PRESENT  0x001
#define PTE_WRITABLE 0x002 /* ADDED: Resolves undeclared identifier */
#define PTE_USER     0x004 /* ADDED: Resolves undeclared identifier */
#define PTE_SWAPPED  0x200 /* Bit 9: OS-defined flag for Swapped Pages */

static uint32_t page_directory[PAGE_DIR_SIZE] __attribute__((aligned(4096)));
static uint32_t page_tables[IDENTITY_MAP_TABLES][PAGE_TABLE_SIZE] __attribute__((aligned(4096)));
static uint32_t dynamic_tables[DYNAMIC_MAP_TABLES][PAGE_TABLE_SIZE] __attribute__((aligned(4096)));
static uint32_t dynamic_table_count = 0;

static uint32_t *allocate_dynamic_table(void)
{
    int i;
    if (dynamic_table_count >= DYNAMIC_MAP_TABLES) {
        return 0;
    }
    uint32_t *table = dynamic_tables[dynamic_table_count];
    dynamic_table_count++;
    for (i = 0; i < PAGE_TABLE_SIZE; i++) {
        table[i] = 0;
    }
    return table;
}

void paging_init(void)
{
    int t, p;
    
    /* 1. Clear the Page Directory */
    for (t = 0; t < PAGE_DIR_SIZE; t++) {
        page_directory[t] = 0;
    }
    
    /* 2. Identity map the first N megabytes of RAM (Kernel space) */
    for (t = 0; t < IDENTITY_MAP_TABLES; t++) {
        for (p = 0; p < PAGE_TABLE_SIZE; p++) {
            uint32_t addr = (t * PAGE_TABLE_SIZE + p) * PAGE_SIZE;
            page_tables[t][p] = addr | PAGE_PRESENT | PAGE_WRITABLE;
        }
        page_directory[t] = ((uint32_t)page_tables[t]) | PAGE_PRESENT | PAGE_WRITABLE;
    }
    
    /* ============================================
     * 3. VESA VBE Linear Framebuffer (LFB) Mapping
     * ============================================ */
    uint32_t *phys_ptr = (uint32_t *)(0x7E00 + 40);
    uint16_t *xres_ptr = (uint16_t *)(0x7E00 + 18);
    uint16_t *yres_ptr = (uint16_t *)(0x7E00 + 20);
    uint8_t  *bpp_ptr  = (uint8_t  *)(0x7E00 + 25);
    uint32_t lfb_phys = *phys_ptr;
    
    if (lfb_phys != 0) {
        uint32_t xres = *xres_ptr;
        uint32_t yres = *yres_ptr;
        uint32_t bpp  = *bpp_ptr;
        if (bpp == 0) bpp = 8; /* Fallback to 8bpp if BPP is missing */
        uint32_t lfb_size = xres * yres * (bpp / 8);
        if (lfb_size == 0) lfb_size = 640 * 480; /* Ultimate fallback */
        
        /* Calculate the exact 4KB page boundaries */
        uint32_t start_page = lfb_phys & 0xFFFFF000;
        uint32_t end_page = (lfb_phys + lfb_size + 0xFFF) & 0xFFFFF000;
        
        /* Identity-map every 4KB page that covers the GPU's VRAM */
        for (uint32_t addr = start_page; addr < end_page; addr += 4096) {
            paging_map_page(addr, addr, PAGE_PRESENT | PAGE_WRITABLE);
        }
    }
    
    /* 4. Load the Page Directory into CR3 */
    __asm__ volatile("mov %0, %%cr3" :: "r"(page_directory) : "memory");
    
    /* 5. Enable Paging by setting the PG bit in CR0 */
    uint32_t cr0;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000;
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr0) : "memory");
}

int paging_is_enabled(void)
{
    uint32_t cr0;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    return (cr0 & 0x80000000) != 0;
}

void paging_map_page(uint32_t virtual_addr, uint32_t physical_addr, uint32_t flags)
{
    uint32_t pd_index = virtual_addr >> 22;
    uint32_t pt_index = (virtual_addr >> 12) & 0x3FF;
    
    if (!(page_directory[pd_index] & PAGE_PRESENT)) {
        uint32_t *new_table = allocate_dynamic_table();
        if (new_table == 0) {
            return;
        }
        /* CRITICAL FIX: Propagate USER flag to PDE if needed */
        uint32_t pde_flags = PAGE_PRESENT | PAGE_WRITABLE;
        if (flags & PAGE_USER) {
            pde_flags |= PAGE_USER;
        }
        page_directory[pd_index] = ((uint32_t)new_table) | pde_flags;
    } else if (flags & PAGE_USER) {
        /* PDE exists but needs USER bit */
        page_directory[pd_index] |= PAGE_USER;
    }
    
    uint32_t pt_phys = page_directory[pd_index] & 0xFFFFF000;
    uint32_t *pt = (uint32_t *)pt_phys;
    pt[pt_index] = (physical_addr & 0xFFFFF000) | flags;
    
    /* Invalidate the TLB entry for this page */
    __asm__ volatile("invlpg (%0)" :: "r"(virtual_addr) : "memory");
}

void paging_unmap_page(uint32_t virtual_addr)
{
    uint32_t pd_index = virtual_addr >> 22;
    uint32_t pt_index = (virtual_addr >> 12) & 0x3FF;
    
    if (!(page_directory[pd_index] & PAGE_PRESENT)) {
        return;
    }
    
    uint32_t pt_phys = page_directory[pd_index] & 0xFFFFF000;
    uint32_t *pt = (uint32_t *)pt_phys;
    pt[pt_index] = 0;
    
    __asm__ volatile("invlpg (%0)" :: "r"(virtual_addr) : "memory");
}

/* ==========================================
 * SWAP ENGINE PAGE FAULT HANDLER
 * ========================================== */

/* Call this from your ISR 14 Page Fault Handler */
int swap_handle_page_fault(uint32_t cr2) {
    uint32_t pd_index = cr2 >> 22;
    uint32_t pt_index = (cr2 >> 12) & 0x3FF;
    
    /* 1. Get the current Page Directory (from CR3) */
    uint32_t *pd;
    __asm__ volatile("mov %%cr3, %0" : "=r"(pd));
    
    if (!(pd[pd_index] & PTE_PRESENT)) return 0; /* Not mapped at all -> Real Fault */
    
    uint32_t *pt = (uint32_t *)(pd[pd_index] & 0xFFFFF000);
    uint32_t pte = pt[pt_index];
    
    /* 2. Check if the page is marked as SWAPPED (Present=0, Swapped=1) */
    if (!(pte & PTE_PRESENT) && (pte & PTE_SWAPPED)) {
        int slot = (pte >> 12) & 0xFFFFF; /* The swap slot index is stored in the PFN bits! */
        
        /* 3. Allocate a fresh physical page */
        void *new_phys = pmm_alloc_page();
        if (!new_phys) return 0; /* Out of RAM and Swap is full -> Doom */
        
        /* 4. Read the data back from the Raw Silicon Vault */
        swap_read_page(slot, new_phys);
        swap_free_slot(slot);
        
        /* 5. Update the PTE: Mark Present, Clear Swapped, Set new Physical Address */
        pt[pt_index] = ((uint32_t)new_phys & 0xFFFFF000) | PTE_PRESENT | PTE_WRITABLE | PTE_USER;
        
        /* 6. Invalidate the TLB for this specific address */
        __asm__ volatile("invlpg (%0)" :: "r"(cr2) : "memory");
        
        return 1; /* Success! Tell the ISR to resume the CPU. */
    }
    
    return 0; /* Not a swap fault. It's a protection violation or null pointer. */
}