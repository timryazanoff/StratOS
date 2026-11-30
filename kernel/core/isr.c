#include <types.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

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
        /* System call from user mode - success! */
        gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
        gfx_write_string("\n[SYSCALL] INT 0x80 received from Ring 3!\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        return; /* Return to user mode */
    }

    /* Real exception */
    gfx_set_color(FB_LIGHT_RED, FB_BLACK);
    gfx_write_string("\n*** CPU EXCEPTION ***\n");
    gfx_write_string("Interrupt #: ");
    print_hex32(int_no);
    gfx_write_string("\n");
    gfx_write_string("Error code: ");
    print_hex32(err_code);
    gfx_write_string("\n");
    
    if (int_no == 14) {
        uint32_t cr2;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        gfx_write_string("CR2: ");
        print_hex32(cr2);
        gfx_write_string("\n");
    }
    
    gfx_write_string("System halted.\n");
    gfx_set_color(FB_WHITE, FB_BLACK);

    while (1) {
        __asm__("hlt");
    }
}