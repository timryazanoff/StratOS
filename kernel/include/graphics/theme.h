#ifndef THEME_H
#define THEME_H

#include <types.h>

typedef struct {
    char name[24];
    uint8_t face;               
    uint8_t highlight;          
    uint8_t shadow;             
    uint8_t dark_shadow;        
    uint8_t window_text;        /* NEW: Text inside windows, buttons, and dialogs */
    uint8_t title_active;       
    uint8_t title_inactive;     
    uint8_t title_text_active;  
    uint8_t title_text_inactive;
    uint8_t menu_face;          
    uint8_t menu_text;          
    uint8_t menu_hover;         
    uint8_t menu_hover_text;    
    uint8_t btn_pressed;        
} theme_t;

void theme_init(void);
void theme_set(int index);
int  theme_get_index(void);
const theme_t* theme_get(void);
int  theme_count(void);
const char* theme_name(int index);

#endif /* THEME_H */