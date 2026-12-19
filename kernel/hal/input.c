#include <hal/input.h>
#include <graphics/gfx_text.h>

#define INPUT_BUFFER_SIZE 256

static input_event_t event_ring[INPUT_BUFFER_SIZE];
static volatile int ring_head = 0;
static volatile int ring_tail = 0;
static uint32_t total_events = 0;

void hal_input_init(void) {
    ring_head = 0;
    ring_tail = 0;
    total_events = 0;
    gfx_write_string("[HAL] Input Subsystem initialized.\n");
}

void hal_input_push_event(const input_event_t *ev) {
    int next_head = (ring_head + 1) % INPUT_BUFFER_SIZE;
    
    /* If buffer is full, drop the event to prevent IRQ starvation */
    if (next_head == ring_tail) return; 
    
    event_ring[ring_head] = *ev;
    ring_head = next_head;
    total_events++;
}

int hal_input_poll_event(input_event_t *out_ev) {
    if (ring_head == ring_tail) {
        out_ev->type = INPUT_EVENT_NONE;
        return 0; /* No events in queue */
    }
    
    *out_ev = event_ring[ring_tail];
    ring_tail = (ring_tail + 1) % INPUT_BUFFER_SIZE;
    return 1;
}

uint32_t hal_input_get_stats(void) {
    return total_events;
}