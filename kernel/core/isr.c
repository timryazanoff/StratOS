#include <types.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

/* Bypass header curtains to link directly to the swap engine */
extern int swap_handle_page_fault(uint32_t cr2);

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
        
        /* ATTEMPT VMM SWAP-IN */
        if (swap_handle_page_fault(cr2)) {
            /* Success! The page is mapped. Return to resume the CPU. */
            return; 
        }
        
        /* If we reach here, it's a fatal protection violation or null pointer */
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("\n*** FATAL PAGE FAULT ***\n");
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