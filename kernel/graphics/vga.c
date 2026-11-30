#include <graphics/vga.h>

#define VGA_MEMORY ((volatile uint16_t *)0xB8000)
#define VGA_ROWS 25
#define VGA_COLS 80

static uint8_t row;
static uint8_t col;
static uint8_t current_color;

static void vga_put_entry(char c, uint8_t attr, uint8_t x, uint8_t y)
{
    uint16_t entry = (uint16_t)((uint16_t)attr << 8) | (uint8_t)c;
    VGA_MEMORY[y * VGA_COLS + x] = entry;
}

static void vga_scroll(void)
{
    uint8_t y;
    uint8_t x;

    for (y = 1; y < VGA_ROWS; y++) {
        for (x = 0; x < VGA_COLS; x++) {
            VGA_MEMORY[(y - 1) * VGA_COLS + x] =
                VGA_MEMORY[y * VGA_COLS + x];
        }
    }

    for (x = 0; x < VGA_COLS; x++) {
        vga_put_entry(' ', current_color, x, VGA_ROWS - 1);
    }

    row = VGA_ROWS - 1;
}

void vga_init(void)
{
    row = 0;
    col = 0;
    current_color = (VGA_COLOR_BLACK << 4) | (VGA_COLOR_WHITE & 0x0F);
    vga_clear();
}

void vga_clear(void)
{
    uint32_t i;

    for (i = 0; i < VGA_ROWS * VGA_COLS; i++) {
        VGA_MEMORY[i] = (uint16_t)((uint16_t)current_color << 8) | ' ';
    }

    row = 0;
    col = 0;
}

void vga_set_color(uint8_t fg, uint8_t bg)
{
    current_color = (bg << 4) | (fg & 0x0F);
}

void vga_putchar(char c)
{
    if (c == '\n') {
        col = 0;
        row++;
    } else if (c == '\r') {
        col = 0;
    } else if (c == '\b') {
        /* Backspace: move cursor back and erase */
        if (col > 0) {
            col--;
            vga_put_entry(' ', current_color, col, row);
        }
    } else {
        vga_put_entry(c, current_color, col, row);
        col++;

        if (col == VGA_COLS) {
            col = 0;
            row++;
        }
    }

    if (row >= VGA_ROWS) {
        vga_scroll();
    }
}

void vga_write_string(const char *s)
{
    while (*s) {
        vga_putchar(*s);
        s++;
    }
}