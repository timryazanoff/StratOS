#ifndef SERIAL_H
#define SERIAL_H

#include <types.h>

/* Initializes COM1 (0x3F8) at 115200 baud, 8N1 */
void serial_init(void);

/* Core I/O */
void serial_write_char(char c);
void serial_write_string(const char* str);

/* The OSDEV Lifesaver: Formatted printing over serial */
void serial_printf(const char* fmt, ...);

#endif /* SERIAL_H */