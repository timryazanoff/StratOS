#ifndef SYSCALL_H
#define SYSCALL_H

#include <types.h>

/* The StratOS Syscall Numbers */
#define SYS_EXIT    0
#define SYS_WRITE   1
#define SYS_READ    2
#define SYS_YIELD   3
#define SYS_GETPID  4

/* The Register State pushed by the Assembly Stub */
typedef struct {
    /* Pushed by 'pusha' (EDI is at the lowest address, EAX at the highest) */
    uint32_t edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
    /* Pushed by our segment saves */
    uint32_t ds, es, fs, gs;
} __attribute__((packed)) pt_regs_t;

/* The C Dispatcher */
void syscall_dispatcher(pt_regs_t *regs);

#endif