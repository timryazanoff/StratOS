#ifndef RIGA_SCHED_H
#define RIGA_SCHED_H

#include <types.h>

#define MAX_TASKS 16
#define TASK_STACK_SIZE 4096 /* 4KB per task */

/* Task States */
#define TASK_DEAD    0
#define TASK_READY   1
#define TASK_RUNNING 2

/* The Task Control Block */
typedef struct {
    uint32_t esp;             /* Saved Stack Pointer */
    uint32_t ebp;             /* Saved Base Pointer */
    uint8_t *stack_base;      /* The actual allocated memory for the stack */
    int state;
    char name[16];
} tcb_t;

/* Initializes the scheduler */
void sched_init(void);

/* Creates a new kernel task. Returns task ID or -1 on failure */
int sched_create_task(const char *name, void (*entry_point)(void));

/* ISR-safe: called from the PIT tick body. Only sets a flag - it never
   switches stacks, because the trampoline's popa/iret still needs the
   interrupt frame on the current stack. */
void sched_tick(void);

/* Safe point: called from task context (kernel_main loop, or a task that
   wants to give up the CPU). Performs the actual switch if a time slice
   has elapsed and another task is runnable. */
void sched_yield(void);

/* Read-only introspection (TASKS command, future Task Manager).
   Walk slots 0 .. MAX_TASKS-1. Returns 1 and fills the out-params for a
   live task, 0 for an empty/dead slot. Never mutates scheduler state. */
int sched_get_task(int index, char *name, int name_cap, int *state);

#endif /* RIGA_SCHED_H */