#ifndef GRAPHICS_THEME_H
#define GRAPHICS_THEME_H

#include <types.h>

/* ==========================================
 * STRATOS UNIFIED THEME STRUCT
 * Contains all color channels required by wm.c
 * ========================================== */
typedef struct {
    char name[24];
    uint8_t face;
    uint8_t highlight;
    uint8_t shadow;
    uint8_t dark_shadow;
    uint8_t window_text;
    uint8_t title_active;
    uint8_t title_inactive;
    uint8_t title_text_active;
    uint8_t title_text_inactive;
    uint8_t btn_pressed;
    uint8_t menu_face;
    uint8_t menu_hover;
    uint8_t menu_text;
    uint8_t menu_hover_text;
} theme_t;

void theme_init(void);
void theme_set(int index);
int theme_get_index(void);
const theme_t* theme_get(void);
int theme_count(void);
const char* theme_name(int index);

#endif