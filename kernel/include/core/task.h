#ifndef RIGA_TASK_H
#define RIGA_TASK_H

#include <types.h>

#define TASK_STACK_SIZE 4096

typedef enum {
    TASK_STATE_READY = 0,
    TASK_STATE_RUNNING,
    TASK_STATE_TERMINATED
} task_state_t;

typedef struct task {
    uint32_t esp;           /* Saved stack pointer */
    uint32_t id;            /* Task ID */
    task_state_t state;     /* Task state */
    void *stack_base;       /* Base of allocated stack (for freeing) */
    struct task *next;      /* Next task in list */
} task_t;

/* Kernel's own execution context */
extern task_t kernel_task;

/* Task list management */
extern task_t *task_list_head;
extern uint32_t task_count;

/* Currently running task */
extern task_t *current_task;

/* Context switch primitive */
void context_switch(task_t *current, task_t *next);

/* Create a new task */
task_t *task_create(void (*entry)(void));

/* Terminate the current task */
void task_exit(void);

/* Scheduler: pick next task and switch to it */
void schedule(void);

/* Yield the current task's time slice */
void task_yield(void);

#endif /* RIGA_TASK_H */