#include <arch/x86/tss.h>
#include <arch/x86/gdt.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>
#include <string.h>

/* The TSS entry */
static tss_entry_t tss;

/* Kernel stack for Ring 0 */
static uint8_t kernel_stack[4096] __attribute__((aligned(16)));

/* External assembly function */
extern void tss_flush(uint16_t selector);

void tss_init(void)
{
    /* Clear the TSS structure manually (no memset available) */
    uint8_t *p = (uint8_t *)&tss;
    uint32_t i;
    for (i = 0; i < sizeof(tss_entry_t); i++) {
        p[i] = 0;
    }
    
    /* Set up kernel stack */
    tss.ss0 = 0x10;  /* Kernel data segment selector */
    tss.esp0 = (uint32_t)&kernel_stack[sizeof(kernel_stack)];
    
    /* Set I/O map base to point past the end of the TSS (no I/O permissions) */
    tss.iomap_base = sizeof(tss_entry_t);
    
    /* Add TSS descriptor to GDT */
    gdt_set_entry(5, (uint32_t)&tss, sizeof(tss_entry_t) - 1, 0x89, 0x00);
    
    /* Load the TSS selector into TR */
    /* Selector 0x28 = (5 << 3) | 0 = index 5, RPL 0 */
    tss_flush(0x28);
}

void tss_set_kernel_stack(uint32_t esp0)
{
    tss.esp0 = esp0;
}