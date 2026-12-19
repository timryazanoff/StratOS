#ifndef STRATOS_EVENT_BUS_H
#define STRATOS_EVENT_BUS_H

#include <types.h>

/* ==========================================
 * EVENT TYPES
 * ========================================== */
typedef enum {
    EV_NONE = 0,
    EV_KEY_DOWN,
    EV_KEY_UP,
    EV_MOUSE_MOVE,
    EV_MOUSE_BTN,
    EV_MOUSE_WHEEL,
    EV_MAX
} event_type_t;

/* ==========================================
 * EVENT PAYLOAD
 * ========================================== */
typedef struct {
    event_type_t type;
    union {
        struct { 
            uint8_t scancode; 
            char ascii; 
        } key;
        struct { 
            int16_t x, y; 
            uint8_t buttons; 
            int8_t wheel; 
        } mouse;
    } data;
} event_t;

/* Callback signature for subscribers */
typedef void (*event_callback_t)(const event_t *ev);

/* ==========================================
 * THE BUS API
 * ========================================== */
void event_bus_init(void);

/* Called from IRQ context (Hardware Drivers) */
void event_bus_publish(const event_t *ev);

/* Called from main loop (Dispatches to subscribers) */
void event_bus_dispatch(void);

/* Called by Applets/WM to listen for events */
int event_bus_subscribe(event_type_t type, event_callback_t cb);

#endif /* STRATOS_EVENT_BUS_H */