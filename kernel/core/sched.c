#include <core/sched.h>
#include <mm/heap.h>

static tcb_t tasks[MAX_TASKS];
static int current_task = -1;
static int task_count = 0;

/* Deferred-yield flag. Written by the ISR, cleared by the safe point.
   Single writer / single reader on a uniprocessor: no lock needed. */
static volatile int need_resched = 0;

/* Switch primitive. arg1 = slot to save the outgoing ESP into,
   arg2 = the incoming ESP VALUE (not a pointer). */
extern void context_switch(uint32_t *old_esp, uint32_t new_esp);

/* Forward decl: landing pad if a task entry point returns. */
static void sched_task_exit(void);

void sched_init(void)
{
    int i, k;
    const char *n = "KERNEL_MAIN";

    for (i = 0; i < MAX_TASKS; i++) {
        tasks[i].state = TASK_DEAD;
        tasks[i].esp = 0;
        tasks[i].ebp = 0;
        tasks[i].stack_base = 0;
        tasks[i].name[0] = 0;
    }

    /* Task 0 is the boot context already executing kernel_main.
       It uses the boot stack, so no allocation and no fake frame. */
    tasks[0].state = TASK_RUNNING;
    tasks[0].stack_base = 0;
    for (k = 0; n[k] && k < 15; k++) tasks[0].name[k] = n[k];
    tasks[0].name[k] = 0;

    current_task = 0;
    task_count = 1;
    need_resched = 0;
}

int sched_create_task(const char *name, void (*entry_point)(void))
{
    int i, k;
    uint32_t top;
    uint32_t *sp;

    if (!entry_point) return -1;
    if (current_task < 0) return -1;   /* sched_init not run yet */

    for (i = 1; i < MAX_TASKS; i++) {
        if (tasks[i].state != TASK_DEAD) continue;

        tasks[i].stack_base = (uint8_t *)kmalloc(TASK_STACK_SIZE);
        if (!tasks[i].stack_base) return -1;

        /* x86 stacks grow down. Start at the top of the block, 16-aligned. */
        top = (uint32_t)(tasks[i].stack_base + TASK_STACK_SIZE);
        top &= ~0xFu;
        sp = (uint32_t *)top;

        /* Frame must mirror context_switch's pop sequence exactly:
             pop edi / pop esi / pop ebx / pop ebp / ret
           so from low address upward: EDI, ESI, EBX, EBP, entry, exit. */
        *(--sp) = (uint32_t)sched_task_exit;  /* where entry returns to */
        *(--sp) = (uint32_t)entry_point;      /* consumed by 'ret'      */
        *(--sp) = 0;                          /* EBP */
        *(--sp) = 0;                          /* EBX */
        *(--sp) = 0;                          /* ESI */
        *(--sp) = 0;                          /* EDI */

        tasks[i].esp = (uint32_t)sp;
        tasks[i].ebp = 0;
        tasks[i].state = TASK_READY;

        if (!name) name = "(unnamed)";
        for (k = 0; name[k] && k < 15; k++) tasks[i].name[k] = name[k];
        tasks[i].name[k] = 0;

        task_count++;
        return i;
    }
    return -1;
}

int sched_get_task(int index, char *name, int name_cap, int *state)
{
    int i;
    if (index < 0 || index >= MAX_TASKS) return 0;
    if (tasks[index].state == TASK_DEAD) return 0;
    if (name && name_cap > 0) {
        for (i = 0; i < name_cap - 1 && tasks[index].name[i]; i++)
            name[i] = tasks[index].name[i];
        name[i] = 0;
    }
    if (state) *state = tasks[index].state;
    return 1;
}

void sched_tick(void)
{
    need_resched = 1;
}

/* A task whose entry point returned. Mark it dead and hand the CPU back
   for good. The stack is deliberately NOT freed here - we are still
   running on it. Reclamation belongs in sched_create_task when a DEAD
   slot is reused (needs a kfree equivalent from heap.h). */
static void sched_task_exit(void)
{
    int me = current_task;
    if (me > 0) {
        tasks[me].state = TASK_DEAD;
        task_count--;
    }
    for (;;) {
        need_resched = 1;
        sched_yield();
    }
}

void sched_yield(void)
{
    int next_task, i, old_task;

    if (current_task < 0) return;      /* scheduler not initialised */
    if (!need_resched) return;         /* no slice elapsed yet */
    if (task_count < 2) {              /* nobody else to run */
        need_resched = 0;
        return;
    }

    next_task = current_task;
    for (i = 0; i < MAX_TASKS; i++) {
        next_task = (next_task + 1) % MAX_TASKS;
        if (tasks[next_task].state == TASK_READY ||
            tasks[next_task].state == TASK_RUNNING) break;
    }

    need_resched = 0;

    if (next_task == current_task) return;
    if (tasks[next_task].state == TASK_DEAD) return;

    old_task = current_task;
    current_task = next_task;
    tasks[old_task].state = TASK_READY;
    tasks[current_task].state = TASK_RUNNING;

    context_switch(&tasks[old_task].esp, tasks[current_task].esp);
}