#include <core/syscall.h>
#include <core/sched.h>
#include <core/term.h>
#include <graphics/gfx_text.h>
#include <lib/libstrat.h>
#include <drivers/serial.h> /* THE MISSING HEADER */

/* ==========================================
 * KERNEL STATE ESCAPE HATCH DEFINITIONS
 * Must perfectly match the struct defined in main.c
 * ========================================== */
typedef struct {
    uint32_t eip;
    uint32_t esp;
    uint32_t ebp;
    uint32_t ebx;
    uint32_t esi;
    uint32_t edi;
} kernel_state_t;

/* Tell the compiler this variable is allocated in main.c */
extern kernel_state_t g_kernel_state;

extern uint32_t g_kernel_esp;
extern uint32_t g_kernel_eip;

/* ==========================================
* SECURITY: THE PARANOID POINTER CHECKER
* ========================================== */
static int is_valid_user_ptr(const void *ptr, uint32_t len) {
    uint32_t addr = (uint32_t)ptr;
    if (addr == 0) return 0;
    if (addr + len < addr) return 0; 
    return 1; 
}

void syscall_dispatcher(pt_regs_t *regs) {
    uint32_t syscall_num = regs->eax;
    uint32_t arg1 = regs->ebx;
    uint32_t arg2 = regs->ecx;
    uint32_t arg3 = regs->edx;

    switch (syscall_num) {
        case SYS_EXIT:
            serial_printf("[SYSCALL] SYS_EXIT caught. Rewriting IRET frame to Ring 0.\n");
            
            /* 1. Restore the kernel's callee-saved registers into the pusha block 
             * so that syscall_entry.asm's 'popa' instruction restores them correctly. */
            regs->edi = g_kernel_state.edi;
            regs->esi = g_kernel_state.esi;
            regs->ebx = g_kernel_state.ebx;
            regs->ebp = g_kernel_state.ebp;
            
            /* 2. Locate the CPU-pushed IRET frame on the stack.
             * pt_regs_t contains 12 uint32_t's (48 bytes).
             * The CPU-pushed frame sits exactly 12 words (48 bytes) above it.
             * Layout: [0]=EIP, [1]=CS, [2]=EFLAGS, [3]=ESP, [4]=SS 
             */
            uint32_t *cpu_frame = (uint32_t *)regs + 12;
            
            /* 3. Rewrite the frame to point back to Ring 0 */
            cpu_frame[0] = g_kernel_state.eip; /* EIP: resume_point in main.c */
            cpu_frame[1] = 0x08;               /* CS: Kernel Code Segment */
            cpu_frame[2] = 0x202;              /* EFLAGS: Interrupts Enabled (IF=1)! */
            cpu_frame[3] = g_kernel_state.esp; /* ESP: Original Kernel Stack */
            cpu_frame[4] = 0x10;               /* SS: Kernel Data Segment */
            
            /* 4. Let syscall_entry.asm finish normally!
             * It will popa, pop segments, and execute iret.
             * The CPU will read our modified frame and seamlessly teleport 
             * back to Ring 0 with hardware interrupts ENABLED!
             */
            break;

        case SYS_WRITE:
            if (arg1 == 1) { /* STDOUT */
                const char *buf = (const char *)arg2;
                
                /* THE BOUNCER: Reject NULL pointers */
                if (!is_valid_user_ptr(buf, arg3)) {
                    serial_printf("[SYSCALL] BOUNCER: Rejected invalid pointer 0x%x\n", (uint32_t)buf);
                    regs->eax = -1;
                    break;
                }

                /* THE TELEMETRY MIRROR */
                serial_printf("\n[AIRLOCK] Ring 3 SYS_WRITE intercepted! Message: ");
                for (uint32_t i = 0; i < arg3; i++) {
                    serial_write_char(buf[i]); 
                    gfx_putchar(buf[i]);
                }
                serial_printf("\n[AIRLOCK] Ring 3 payload executed successfully!\n");
                
                regs->eax = arg3;
            } else {
                regs->eax = -1;
            }
            break;

        case SYS_YIELD:
            sched_yield();
            regs->eax = 0;
            break;

        case SYS_GETPID:
            regs->eax = 1;
            break;

        default:
            regs->eax = -1;
            break;
    }
}