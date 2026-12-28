#include <types.h>
#include <mm/vmm.h>
#include <mm/pmm.h>
#include <mm/paging.h>
#include <arch/x86/io.h>
#include <lib/libstrat.h>
#include <drivers/serial.h>

/* ==========================================
 * VMM GLOBAL STATE
 * ========================================== */
static uint32_t *kernel_page_dir = 0;
static vmm_stats_t g_vmm_stats = {0};

/* ==========================================
 * TLB MANAGEMENT
 * ========================================== */
void vmm_invalidate_page(uint32_t virt_addr) {
    __asm__ volatile("invlpg (%0)" :: "r"(virt_addr) : "memory");
}

void vmm_flush_tlb(void) {
    uint32_t cr3;
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile("mov %0, %%cr3" :: "r"(cr3) : "memory");
}

/* ==========================================
 * PAGE DIRECTORY ALLOCATION
 * ========================================== */
uint32_t *vmm_create_page_directory(void) {
    uint32_t *pd = (uint32_t *)pmm_alloc_page();
    if (!pd) return 0;
    
    /* Zero-initialize the new page directory */
    for (int i = 0; i < 1024; i++) pd[i] = 0;
    
    /* Map kernel space (upper 1GB) identically so interrupts/syscalls work */
    if (kernel_page_dir) {
        for (int i = 768; i < 1024; i++) {
            pd[i] = kernel_page_dir[i];
        }
    }
    
    g_vmm_stats.page_dirs_created++;
    serial_printf("[VMM] Created new page directory at 0x%x\n", (uint32_t)pd);
    return pd;
}

void vmm_destroy_page_directory(uint32_t *pd) {
    if (!pd || pd == kernel_page_dir) return;
    
    /* Free all user-space page tables (entries 0-767) */
    for (int i = 0; i < 768; i++) {
        if (pd[i] & PTE_PRESENT) {
            uint32_t pt_addr = pd[i] & 0xFFFFF000;
            pmm_free_page((void *)pt_addr);
        }
    }
    
    /* Free the page directory itself */
    pmm_free_page(pd);
    g_vmm_stats.page_dirs_destroyed++;
    serial_printf("[VMM] Destroyed page directory at 0x%x\n", (uint32_t)pd);
}

/* ==========================================
 * PAGE MAPPING (WITH HARDWARE ENFORCER)
 * ========================================== */
int vmm_map_page(uint32_t *pd, uint32_t virt, uint32_t phys, uint32_t flags) {
    uint32_t pd_index = virt >> 22;         /* Top 10 bits */
    uint32_t pt_index = (virt >> 12) & 0x3FF; /* Middle 10 bits */

    /* ==========================================
     * THE HARDWARE ENFORCER SAFETY VALVE
     * If the virtual address is in Kernel Space (>= 3GB),
     * we mathematically STRIP the PTE_USER bit.
     * Ring 3 can NEVER touch kernel memory.
     * ========================================== */
    if (virt >= 0xC0000000) {
        flags &= ~PTE_USER; 
    }

    /* Allocate page table if not present */
    if (!(pd[pd_index] & PTE_PRESENT)) {
        uint32_t *new_pt = (uint32_t *)pmm_alloc_page();
        if (!new_pt) return -1;
        for (int i = 0; i < 1024; i++) new_pt[i] = 0;
        
        /* PDE Flags: If mapping user space, PDE must also have USER bit */
        uint32_t pde_flags = PTE_PRESENT | PTE_WRITABLE;
        if (virt < 0xC0000000) pde_flags |= PTE_USER; 
        
        pd[pd_index] = (uint32_t)new_pt | pde_flags;
    } else if (virt < 0xC0000000 && (flags & PTE_USER)) {
        /* Ensure existing PDE gets USER bit if we are mapping user space */
        pd[pd_index] |= PTE_USER;
    }

    /* Get the page table and map the page */
    uint32_t *pt = (uint32_t *)(pd[pd_index] & 0xFFFFF000);
    pt[pt_index] = (phys & 0xFFFFF000) | (flags & 0xFFF);

    /* Invalidate TLB for this specific page */
    vmm_invalidate_page(virt);
    g_vmm_stats.pages_mapped++;
    return 0;
}

/* ==========================================
 * USER-SPACE MEMORY MAPPER
 * Called by the REXF Loader to map Ring 3 payloads
 * ========================================== */
int vmm_map_user_page(uint32_t *pd, uint32_t virt, uint32_t phys) {
    /* Force Present, Writable, and User-accessible */
    uint32_t flags = PTE_PRESENT | PTE_WRITABLE | PTE_USER;
    return vmm_map_page(pd, virt, phys, flags);
}
int vmm_unmap_page(uint32_t *pd, uint32_t virt) {
    uint32_t pd_index = virt >> 22;
    uint32_t pt_index = (virt >> 12) & 0x3FF;
    
    if (!(pd[pd_index] & PTE_PRESENT)) return -1;
    
    uint32_t *pt = (uint32_t *)(pd[pd_index] & 0xFFFFF000);
    if (!(pt[pt_index] & PTE_PRESENT)) return -1;
    
    /* Clear the page table entry */
    pt[pt_index] = 0;
    
    /* Invalidate TLB */
    vmm_invalidate_page(virt);
    
    g_vmm_stats.pages_unmapped++;
    return 0;
}

/* ==========================================
 * ADDRESS TRANSLATION (For Debug/Fault Handler)
 * ========================================== */
uint32_t vmm_get_physical(uint32_t *pd, uint32_t virt) {
    uint32_t pd_index = virt >> 22;
    uint32_t pt_index = (virt >> 12) & 0x3FF;
    uint32_t offset = virt & 0xFFF;
    
    if (!(pd[pd_index] & PTE_PRESENT)) return 0xFFFFFFFF;
    
    uint32_t *pt = (uint32_t *)(pd[pd_index] & 0xFFFFF000);
    if (!(pt[pt_index] & PTE_PRESENT)) return 0xFFFFFFFF;
    
    return (pt[pt_index] & 0xFFFFF000) | offset;
}

/* ==========================================
 * CONTEXT SWITCHING
 * ========================================== */
void vmm_switch_page_directory(uint32_t *pd) {
    if (!pd) return;
    __asm__ volatile("mov %0, %%cr3" :: "r"((uint32_t)pd) : "memory");
    g_vmm_stats.context_switches++;
}

/* ==========================================
 * INITIALIZATION
 * ========================================== */
void vmm_init(void) {
    /* Capture the current (kernel) page directory */
    __asm__ volatile("mov %%cr3, %0" : "=r"(kernel_page_dir));
    
    serial_printf("[VMM] Virtual Memory Manager initialized.\n");
    serial_printf("[VMM] Kernel PD at 0x%x\n", (uint32_t)kernel_page_dir);
    serial_printf("[VMM] Ready for demand paging & swap.\n");
}

/* ==========================================
 * TELEMETRY
 * ========================================== */
const vmm_stats_t *vmm_get_stats(void) {
    return &g_vmm_stats;
}