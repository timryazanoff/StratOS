#include <arch/x86/idt.h>
#include <drivers/serial.h>

static struct idt_entry idt_entries[256];
static struct idt_pointer idt_pointer;

extern uint32_t isr_stub_table[];
extern uint32_t irq_stub_table[];

/* External declaration of the Assembly entry point */
extern void syscall_entry(void);

/* ==========================================
 * IDT GATE SETTER
 * ========================================== */
static void idt_set_gate(
    uint8_t index,
    uint32_t offset,
    uint16_t selector,
    uint8_t type_attr
)
{
    idt_entries[index].offset_low = (uint16_t)(offset & 0xFFFF);
    idt_entries[index].offset_high = (uint16_t)((offset >> 16) & 0xFFFF);
    idt_entries[index].selector = selector;
    idt_entries[index].zero = 0;
    idt_entries[index].type_attr = type_attr;
}

/* Allows Ring 3 user-space to trigger this interrupt without a #GP */
void idt_set_gate_user(uint8_t num, uint32_t base, uint16_t sel) {
    /* 0xEE = Present (1), DPL 3 (11), 0, 32-bit Interrupt (1110) */
    idt_set_gate(num, base, sel, 0xEE);
}

/* ==========================================
 * IDT INITIALIZATION
 * ========================================== */
void idt_init(void)
{
    uint32_t i;
    
    /* Clear out the entire IDT */
    for (i = 0; i < 256; i++) {
        idt_set_gate(i, 0, 0, 0);
    }

    /* CPU exceptions: 0-31 */
    for (i = 0; i < 32; i++) {
        idt_set_gate(i, isr_stub_table[i], 0x08, 0x8E);
    }

    /* Hardware IRQs: 32-47 */
    for (i = 0; i < 16; i++) {
        idt_set_gate(32 + i, irq_stub_table[i], 0x08, 0x8E);
    }

    /* ==========================================
     * WIRE THE SYSCALL AIRLOCK (INT 0x80)
     * ========================================== */
    /* 
     * 0xEE = 11101110 in binary:
     * - Present (1)
     * - DPL (Ring 3 = 11)
     * - 0 (Fixed)
     * - Type (32-bit Interrupt Gate = 1110)
     */
    idt_set_gate(0x80, (uint32_t)syscall_entry, 0x08, 0xEE);
    serial_printf("[IDT] Syscall Airlock (0x80) wired with DPL=3.\n");

    /* Load the IDT pointer and activate */
    idt_pointer.limit = (uint16_t)(sizeof(idt_entries) - 1);
    idt_pointer.base = (uint32_t)&idt_entries;
    
    __asm__ volatile("lidt %0" :: "m"(idt_pointer));
}