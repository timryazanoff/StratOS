#include <core/syscall.h>
#include <core/sched.h>
#include <core/term.h>
#include <graphics/gfx_text.h>
#include <lib/libstrat.h>

void syscall_dispatcher(pt_regs_t *regs) {
    uint32_t syscall_num = regs->eax;
    uint32_t arg1 = regs->ebx;
    uint32_t arg2 = regs->ecx;
    uint32_t arg3 = regs->edx;

    switch (syscall_num) {
        case SYS_EXIT:
            /* TODO: Wire to sched_exit_current() when Ring 3 tasks exist */
            regs->eax = 0; 
            break;

        case SYS_WRITE:
            /* arg1 = fd, arg2 = buffer pointer, arg3 = length */
            if (arg1 == 1) { /* STDOUT */
                /* For now, just dump to the kernel terminal/serial as a proof of concept */
                const char *buf = (const char *)arg2;
                for (uint32_t i = 0; i < arg3; i++) {
                    gfx_putchar(buf[i]);
                }
                regs->eax = arg3; /* Return bytes written */
            } else {
                regs->eax = -1; /* -EBADF */
            }
            break;

        case SYS_YIELD:
            sched_yield();
            regs->eax = 0;
            break;

        case SYS_GETPID:
            /* TODO: Return current task ID */
            regs->eax = 1; /* Fake PID 1 for now */
            break;

        default:
            /* Invalid Syscall */
            regs->eax = -1; /* -EINVAL */
            break;
    }
}