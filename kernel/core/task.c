#include <core/task.h>
#include <mm/heap.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

task_t kernel_task;
task_t *task_list_head = 0;
task_t *current_task = 0;
uint32_t task_count = 0;

static uint32_t next_task_id = 1;

static void task_setup_stack(task_t *task, void (*entry)(void), void *stack_top)
{
    uint32_t *stack = (uint32_t *)stack_top;
    
    *(--stack) = (uint32_t)entry;  /* EIP */
    *(--stack) = 0;  /* EBP */
    *(--stack) = 0;  /* EDI */
    *(--stack) = 0;  /* ESI */
    *(--stack) = 0;  /* EDX */
    *(--stack) = 0;  /* ECX */
    *(--stack) = 0;  /* EBX */
    *(--stack) = 0;  /* EAX */
    
    task->esp = (uint32_t)stack;
}

static void task_list_add(task_t *task)
{
    if (task_list_head == 0) {
        task_list_head = task;
        task->next = 0;
    } else {
        task_t *current = task_list_head;
        while (current->next != 0) {
            current = current->next;
        }
        current->next = task;
        task->next = 0;
    }
    task_count++;
}

static void task_list_remove(task_t *task)
{
    if (task_list_head == task) {
        task_list_head = task->next;
    } else {
        task_t *prev = task_list_head;
        while (prev && prev->next != task) {
            prev = prev->next;
        }
        if (prev) {
            prev->next = task->next;
        }
    }
    task->next = 0;
    task_count--;
}

task_t *task_create(void (*entry)(void))
{
    task_t *task = (task_t *)kmalloc(sizeof(task_t));
    if (!task) {
        return 0;
    }
    
    void *stack = kmalloc(TASK_STACK_SIZE);
    if (!stack) {
        kfree(task);
        return 0;
    }
    
    task->id = next_task_id++;
    task->state = TASK_STATE_READY;
    task->stack_base = stack;
    task->next = 0;
    
    task_setup_stack(task, entry, (uint8_t *)stack + TASK_STACK_SIZE);
    
    task_list_add(task);
    
    return task;
}

void task_exit(void)
{
    if (current_task == 0) {
        return;
    }
    
    /* Mark as terminated */
    current_task->state = TASK_STATE_TERMINATED;
    
    /* Remove from task list */
    task_list_remove(current_task);
    
    /* Free resources */
    if (current_task->stack_base) {
        kfree(current_task->stack_base);
        current_task->stack_base = 0;
    }
    
    /* Schedule next task - this will switch away from the terminated task */
    /* The terminated task's structure will be freed after the switch */
    task_t *terminated = current_task;
    
    /* Find a non-terminated task to switch to */
    task_t *next = task_list_head;
    if (next == 0) {
        /* No more tasks - return to kernel */
        current_task = &kernel_task;
        context_switch(terminated, &kernel_task);
    } else {
        current_task = next;
        context_switch(terminated, next);
    }
    
    /* Free the terminated task structure (safe because we've switched away) */
    kfree(terminated);
}

void schedule(void)
{
    if (current_task == 0 || task_list_head == 0) {
        return;
    }
    
    /* Find the next non-terminated task */
    task_t *next = current_task->next;
    task_t *start = next;
    
    /* Wrap around if needed */
    if (next == 0) {
        next = task_list_head;
    }
    
    /* Skip terminated tasks */
    while (next && next->state == TASK_STATE_TERMINATED) {
        next = next->next;
        if (next == 0) {
            next = task_list_head;
        }
        /* Prevent infinite loop if all tasks are terminated */
        if (next == start) {
            return;
        }
    }
    
    if (next == 0 || next->state == TASK_STATE_TERMINATED) {
        return;
    }
    
    /* Switch to the next task */
    task_t *prev = current_task;
    current_task = next;
    context_switch(prev, next);
}

void task_yield(void)
{
    schedule();
}