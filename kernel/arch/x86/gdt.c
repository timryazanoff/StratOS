#include <arch/x86/gdt.h>
#include <types.h>

typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t base_middle;
    uint8_t access;
    uint8_t granularity;
    uint8_t base_high;
} __attribute__((packed)) gdt_entry_t;

typedef struct {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) gdt_ptr_t;

static gdt_entry_t gdt_entries[6];  /* Increased from 5 to 6 for TSS */
static gdt_ptr_t gdt_ptr;

extern void gdt_flush(uint32_t);

void gdt_set_entry(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran)
{
    gdt_entries[num].base_low = base & 0xFFFF;
    gdt_entries[num].base_middle = (base >> 16) & 0xFF;
    gdt_entries[num].base_high = (base >> 24) & 0xFF;
    
    gdt_entries[num].limit_low = limit & 0xFFFF;
    gdt_entries[num].granularity = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    
    gdt_entries[num].access = access;
}

void gdt_init(void)
{
    gdt_ptr.limit = (sizeof(gdt_entry_t) * 6) - 1;
    gdt_ptr.base = (uint32_t)&gdt_entries;
    
    /* Null descriptor */
    gdt_set_entry(0, 0, 0, 0, 0);
    
    /* Kernel code segment: base=0, limit=0xFFFFF, 4KB granularity, 32-bit */
    gdt_set_entry(1, 0, 0xFFFFF, 0x9A, 0xCF);
    
    /* Kernel data segment: base=0, limit=0xFFFFF, 4KB granularity, 32-bit */
    gdt_set_entry(2, 0, 0xFFFFF, 0x92, 0xCF);
    
    /* User code segment: base=0, limit=0xFFFFF, 4KB granularity, 32-bit, Ring 3 */
    gdt_set_entry(3, 0, 0xFFFFF, 0xFA, 0xCF);
    
    /* User data segment: base=0, limit=0xFFFFF, 4KB granularity, 32-bit, Ring 3 */
    gdt_set_entry(4, 0, 0xFFFFF, 0xF2, 0xCF);
    
    /* TSS descriptor will be added by tss_init() at index 5 */
    
    gdt_flush((uint32_t)&gdt_ptr);
}

// void gdt_set_entry(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran);