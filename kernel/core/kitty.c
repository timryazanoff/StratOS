#include <kitty.h>

/* ==========================================
 * The Global Intent Table
 * Maps the internal 'kc' codes emitted by keyboard.c
 * ========================================== */
static const struct {
    uint8_t kc;
    kitty_action_t action;
} kitty_table[] = {
    { 6,  KITTY_ACT_ESCAPE },        // Escape
    { 2,  KITTY_ACT_CLOSE_WIN },     // Alt+F4
    { 4,  KITTY_ACT_SHOW_DESKTOP },  // Ctrl+D
    { 5,  KITTY_ACT_RUN_BOX },       // Alt+R
    { 1,  KITTY_ACT_CYCLE_FOCUS }    // Alt+Tab
};

#define KITTY_TABLE_SIZE (sizeof(kitty_table) / sizeof(kitty_table[0]))

kitty_action_t kitty_resolve(uint8_t internal_kc) {
    for (uint32_t i = 0; i < KITTY_TABLE_SIZE; i++) {
        if (kitty_table[i].kc == internal_kc) {
            return kitty_table[i].action;
        }
    }
    return KITTY_ACT_NONE;
}