#include <drivers/serial.h>
#include <arch/x86/io.h>
#include <stdarg.h>

/* ==========================================
 * COM1 I/O PORTS (Base 0x3F8)
 * ========================================== */
#define COM1_PORT 0x3F8

/* ==========================================
 * INITIALIZATION (The UART 16550 Handshake)
 * ========================================== */
void serial_init(void) {
    /* 1. Disable all interrupts */
    outb(COM1_PORT + 1, 0x00);
    
    /* 2. Enable DLAB (Divisor Latch Access Bit) to set baud rate */
    outb(COM1_PORT + 3, 0x80);
    
    /* 3. Set divisor to 1 (115200 baud). Low byte = 0x01, High byte = 0x00 */
    outb(COM1_PORT + 0, 0x01);
    outb(COM1_PORT + 1, 0x00);
    
    /* 4. 8 bits, no parity, one stop bit (8N1) and disable DLAB */
    outb(COM1_PORT + 3, 0x03);
    
    /* 5. Enable FIFO, clear TX/RX buffers, 14-byte threshold */
    outb(COM1_PORT + 2, 0xC7);
    
    /* 6. Set Modem Control: DTR + RTS + OUT2 (OUT2 is required for IRQs on PC) */
    outb(COM1_PORT + 4, 0x0B);
}

/* ==========================================
 * CORE TRANSMISSION
 * ========================================== */
void serial_write_char(char c) {
    /* Terminals expect \r\n for newlines. Handle the translation automatically. */
    if (c == '\n') {
        while ((inb(COM1_PORT + 5) & 0x20) == 0); /* Wait for TX buffer empty */
        outb(COM1_PORT, '\r');
    }
    
    /* Wait until the Transmitter Holding Register is Empty (Bit 5 of Line Status) */
    while ((inb(COM1_PORT + 5) & 0x20) == 0);
    outb(COM1_PORT, c);
}

void serial_write_string(const char* str) {
    if (!str) return;
    while (*str) {
        serial_write_char(*str);
        str++;
    }
}

/* ==========================================
 * LIGHTWEIGHT FORMATTER (No libc dependency)
 * ========================================== */
static void print_dec(int val) {
    char buf[12];
    int i = 0;
    int neg = 0;
    if (val < 0) { neg = 1; val = -val; }
    if (val == 0) buf[i++] = '0';
    while (val > 0) { buf[i++] = '0' + (val % 10); val /= 10; }
    if (neg) buf[i++] = '-';
    while (i > 0) serial_write_char(buf[--i]);
}

static void print_hex(uint32_t val) {
    const char *hex = "0123456789ABCDEF";
    serial_write_char('0'); 
    serial_write_char('x');
    for (int i = 28; i >= 0; i -= 4) {
        serial_write_char(hex[(val >> i) & 0xF]);
    }
}

void serial_printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    
    while (*fmt) {
        if (*fmt == '%') {
            fmt++;
            if (*fmt == 'd') {
                print_dec(va_arg(args, int));
            } else if (*fmt == 'x' || *fmt == 'p') {
                print_hex((uint32_t)va_arg(args, uint32_t));
            } else if (*fmt == 's') {
                serial_write_string(va_arg(args, const char*));
            } else if (*fmt == 'c') {
                serial_write_char((char)va_arg(args, int));
            } else if (*fmt == '%') {
                serial_write_char('%');
            }
        } else {
            serial_write_char(*fmt);
        }
        fmt++;
    }
    va_end(args);
}