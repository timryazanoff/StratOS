#ifndef STRATOS_HAL_INPUT_H
#define STRATOS_HAL_INPUT_H

#include <types.h>

typedef enum {
    INPUT_EVENT_NONE = 0,
    INPUT_EVENT_KEY_DOWN,
    INPUT_EVENT_KEY_UP,
    INPUT_EVENT_MOUSE_MOVE,
    INPUT_EVENT_MOUSE_BUTTON,
    INPUT_EVENT_MOUSE_WHEEL
} input_event_type_t;

typedef struct {
    input_event_type_t type;
    union {
        struct {
            uint8_t scancode;
            char ascii;
        } key;
        struct {
            int16_t x;
            int16_t y;
            uint8_t buttons;
        } mouse;
        struct {
            int8_t delta;
        } wheel;
    } data;
} input_event_t;

/* Initialize the Input HAL */
void hal_input_init(void);

/* Push an event into the HAL ring buffer (called by hardware IRQs) */
void hal_input_push_event(const input_event_t *ev);

/* Poll the next event from the HAL (called by the OS/WM) */
int hal_input_poll_event(input_event_t *out_ev);

/* Telemetry: Get total events processed */
uint32_t hal_input_get_stats(void);

#endif /* STRATOS_HAL_INPUT_H */