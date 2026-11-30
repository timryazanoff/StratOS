#ifndef ARCH_X86_IO_H
#define ARCH_X86_IO_H

#include <types.h>

/* ==========================================
 * x86 PORT I/O PRIMITIVES
 * Centralized hardware communication layer
 * ========================================== */

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}

/* ==========================================
 * BUS DELAY
 * Wastes ~1 microsecond on the ISA bus by
 * pinging the unused POST diagnostic port 0x80.
 * Safe to use before interrupts (sti) are enabled.
 * ========================================== */
static inline void io_delay(void) {
    __asm__ volatile("outb %0, $0x80" : : "a"((uint8_t)0));
}

#endif /* ARCH_X86_IO_H */