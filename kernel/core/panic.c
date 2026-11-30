#include <core/panic.h>
#include <graphics/vga.h>

void panic(const char *message)
{
    /* 1. Disable all hardware interrupts immediately. */
    __asm__ volatile("cli");

    /* 2. Change color to White text on Red background. */
    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_RED);

    /* 3. Print the panic banner and message. */
    vga_write_string("\n\n");
    vga_write_string("*** KERNEL PANIC ***\n\n");
    
    /* Reset to standard text color for the message itself, or keep it red. */
    /* Let's keep it red for maximum visibility. */
    vga_write_string("Reason: ");
    vga_write_string(message);
    vga_write_string("\n\n");
    vga_write_string("System halted.\n");

    /* 4. Halt the CPU safely forever. */
    while (1) {
        __asm__ volatile("hlt");
    }
}