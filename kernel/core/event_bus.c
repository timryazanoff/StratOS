#include <core/event_bus.h>
#include <graphics/gfx_text.h>

#define MAX_SUBSCRIBERS 8
#define EVENT_QUEUE_SIZE 128

/* Subscriber Registry */
static event_callback_t subscribers[EV_MAX][MAX_SUBSCRIBERS];
static int sub_counts[EV_MAX];

/* IRQ-Safe Ring Buffer */
static event_t event_queue[EVENT_QUEUE_SIZE];
static volatile int eq_head = 0;
static volatile int eq_tail = 0;

void event_bus_init(void) {
    for (int i = 0; i < EV_MAX; i++) sub_counts[i] = 0;
    eq_head = 0;
    eq_tail = 0;
    gfx_write_string("[BUS] Internal Event Bus online.\n");
}

int event_bus_subscribe(event_type_t type, event_callback_t cb) {
    if (type <= EV_NONE || type >= EV_MAX) return -1;
    if (sub_counts[type] >= MAX_SUBSCRIBERS) return -1;
    subscribers[type][sub_counts[type]++] = cb;
    return 0;
}

/* FAST: Runs in IRQ context. Must not block. */
void event_bus_publish(const event_t *ev) {
    int next = (eq_head + 1) % EVENT_QUEUE_SIZE;
    if (next == eq_tail) return; /* Drop event if queue is full to save the kernel */
    
    event_queue[eq_head] = *ev;
    eq_head = next;
}

/* SAFE: Runs in main loop context. Calls the heavy UI logic. */
void event_bus_dispatch(void) {
    while (eq_tail != eq_head) {
        event_t ev = event_queue[eq_tail];
        eq_tail = (eq_tail + 1) % EVENT_QUEUE_SIZE;
        
        /* Route to all registered subscribers */
        for (int i = 0; i < sub_counts[ev.type]; i++) {
            if (subscribers[ev.type][i]) {
                subscribers[ev.type][i](&ev);
            }
        }
    }
}