#ifndef CORE_SYSCALL_H
#define CORE_SYSCALL_H

#include <types.h>

/* ==========================================
 * SYSCALL IDs (The ABI Contract)
 * ========================================== */
#define SYS_EXIT   1
#define SYS_WRITE  4
#define SYS_GETPID 20
#define SYS_YIELD  24

/* ==========================================
 * THE REGISTER STATE STRUCT
 * Must perfectly mirror the stack layout 
 * forged in syscall_entry.asm.
 * 
 * Stack grows DOWN. 
 * 1. We pushed GS, FS, ES, DS (They sit at the highest addresses)
 * 2. We executed 'pusha'. It pushes EAX first (highest addr of 
 *    the pusha block) and EDI last (lowest addr, which is current ESP).
 * 
 * Therefore, reading from lowest memory address (ESP) to highest:
 * EDI, ESI, EBP, ESP, EBX, EDX, ECX, EAX, DS, ES, FS, GS
 * ========================================== */
typedef struct {
    /* Pusha registers (Lowest memory address to highest) */
    uint32_t edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
    
    /* Segment registers */
    uint32_t ds, es, fs, gs;
} __attribute__((packed)) pt_regs_t;

/* The Master Dispatcher (Called directly by syscall_entry.asm) */
void syscall_dispatcher(pt_regs_t *regs);

#endif /* CORE_SYSCALL_H */