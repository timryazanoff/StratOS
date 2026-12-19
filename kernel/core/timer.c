#include <core/timer.h>
#include <core/task.h>

/* Tell the compiler about the OPL3 sequencer */
extern void opl3_sequencer_tick(uint32_t delta_ms);

static uint32_t ticks = 0;
static uint32_t seconds = 0;
static volatile int schedule_needed = 0;

void timer_tick(void)
{
    ticks++;
    if (ticks >= 100) {
        ticks = 0;
        seconds++;
    }
    
    opl3_sequencer_tick(10);

    /* Set flag instead of calling schedule() directly */
    if (current_task != 0) {
        schedule_needed = 1;
    }
}

void timer_check_schedule(void)
{
    if (schedule_needed && current_task != 0) {
        schedule_needed = 0;
        schedule();
    }
}

uint32_t timer_get_seconds(void)
{
    return seconds;
}