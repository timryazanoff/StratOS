#include <types.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>
#include <drivers/serial.h> /* Added for Executioner telemetry */

/* Bypass header curtains to link directly to the swap engine */
extern int swap_handle_page_fault(uint32_t cr2);

/* ==========================================
 * RING 3 ESCAPE HATCH STATE
 * Defined HERE so the Page Fault handler owns the memory.
 * ========================================== */
typedef struct {
    uint32_t eip;
    uint32_t esp;
    uint32_t ebp;
    uint32_t ebx;
    uint32_t esi;
    uint32_t edi;
} kernel_state_t;

kernel_state_t g_kernel_state; /* THE ACTUAL STORAGE ALLOCATION */

static void print_hex32(uint32_t value)
{
    char buf[9];
    int i;
    for (i = 7; i >= 0; i--) {
        int nibble = (value >> (i * 4)) & 0xF;
        buf[7 - i] = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
    }
    buf[8] = 0;
    gfx_write_string(buf);
}

void isr_handler(uint32_t int_no, uint32_t err_code)
{
    if (int_no == 0x80) {
        gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
        gfx_write_string("\n[SYSCALL] INT 0x80 received from Ring 3!\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        return;
    }

    /* ==========================================
     * PAGE FAULT INTERCEPTOR (ISR 14)
     * ========================================== */
    if (int_no == 14) {
        uint32_t cr2;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));

        /* 1. ATTEMPT VMM SWAP-IN (Demand Paging) */
        if (swap_handle_page_fault(cr2)) {
            return; /* Success! The page is mapped. Resume the CPU. */
        }

        /* 2. RING 3 TRIAGE: Check Bit 2 of the Error Code (User/Supervisor) */
        int is_user_mode = (err_code & 0x4);

        if (is_user_mode) {
            /* A Ring 3 process touched bad memory. DO NOT PANIC. */
            serial_printf("\n[EXECUTIONER] Ring 3 Segfault at 0x%x! Swinging the axe...\n", cr2);
            
            /* ==========================================
             * THE ESCAPE HATCH
             * Kill the rogue process and teleport back to 
             * the kernel's GUI loop in main.c.
             * ========================================== */
            __asm__ volatile(
                "mov %0, %%edi\n\t"
                "mov %1, %%esi\n\t"
                "mov %2, %%ebx\n\t"
                "mov %3, %%ebp\n\t"
                "mov %4, %%esp\n\t"
                "jmp *%5\n\t"
                : 
                : "m"(g_kernel_state.edi), "m"(g_kernel_state.esi), 
                  "m"(g_kernel_state.ebx), "m"(g_kernel_state.ebp),
                  "m"(g_kernel_state.esp), "m"(g_kernel_state.eip)
                : "memory"
            );
            __builtin_unreachable();
        }

        /* 3. RING 0 KERNEL PANIC (The bedrock has cracked) */
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("\n*** FATAL KERNEL PAGE FAULT ***\n");
        gfx_write_string("Address (CR2): ");
        print_hex32(cr2);
        gfx_write_string("\nError code: ");
        print_hex32(err_code);
        gfx_write_string("\nSystem halted.\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        while (1) { __asm__("hlt"); }
    }

    /* Real exception (Non-Page Fault) */
    gfx_set_color(FB_LIGHT_RED, FB_BLACK);
    gfx_write_string("\n*** CPU EXCEPTION ***\n");
    gfx_write_string("Interrupt #: ");
    print_hex32(int_no);
    gfx_write_string("\nError code: ");
    print_hex32(err_code);
    gfx_write_string("\nSystem halted.\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
    while (1) { __asm__("hlt"); }
}