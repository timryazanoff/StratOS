#ifndef KITTY_H
#define KITTY_H

#include <stdint.h>

/* ==========================================
 * KITTY: Global System Intent Router
 * Maps internal control codes from keyboard.c 
 * to OS-level actions.
 * ========================================== */

typedef enum {
    KITTY_ACT_NONE = 0,
    KITTY_ACT_ESCAPE,        // Closes menus, dialogs, run box
    KITTY_ACT_CLOSE_WIN,     // Alt+F4
    KITTY_ACT_SHOW_DESKTOP,  // Ctrl+D
    KITTY_ACT_RUN_BOX,       // Alt+R
    KITTY_ACT_CYCLE_FOCUS    // Alt+Tab (Handled only when no UI overlay is open)
} kitty_action_t;

/* Public API */
kitty_action_t kitty_resolve(uint8_t internal_kc);

#endif /* KITTY_H */