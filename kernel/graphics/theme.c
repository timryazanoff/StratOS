#include <graphics/theme.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

static int current_theme = 0;

/* ==========================================
 * THEME PRESETS
 * Mapped exactly to the unified theme_t struct
 * ========================================== */
static const theme_t themes[] = {
    {
        "Standard",
        FB_LIGHT_GREY, FB_WHITE, FB_DARK_GREY, FB_BLACK, /* face, highlight, shadow, dark_shadow */
        FB_BLACK,                                        /* window_text */
        FB_BLUE, FB_DARK_GREY, FB_WHITE, FB_LIGHT_GREY,  /* title_active, title_inactive, title_text_active, title_text_inactive */
        FB_DARK_GREY,                                    /* btn_pressed */
        FB_LIGHT_GREY, FB_BLUE, FB_BLACK, FB_WHITE       /* menu_face, menu_hover, menu_text, menu_hover_text */
    },
    {
        "High Contrast",
        FB_BLACK, FB_WHITE, FB_BLACK, FB_WHITE,
        FB_WHITE, 
        FB_YELLOW, FB_BLACK, FB_BLACK, FB_WHITE,
        FB_WHITE, 
        FB_BLACK, FB_YELLOW, FB_WHITE, FB_BLACK
    },
    {
        "Slate",
        FB_DARK_GREY, FB_LIGHT_GREY, FB_BLACK, FB_BLACK,
        FB_WHITE, 
        FB_CYAN, FB_DARK_GREY, FB_BLACK, FB_LIGHT_GREY,
        FB_BLACK, 
        FB_DARK_GREY, FB_CYAN, FB_WHITE, FB_BLACK
    },
    {
        "Midnight",
        FB_BLACK, FB_DARK_GREY, FB_BLACK, FB_BLACK,
        FB_LIGHT_GREY, 
        FB_MAGENTA, FB_DARK_GREY, FB_WHITE, FB_LIGHT_GREY,
        FB_DARK_GREY, 
        FB_BLACK, FB_MAGENTA, FB_LIGHT_GREY, FB_WHITE
    }
};

#define THEME_COUNT (sizeof(themes) / sizeof(themes[0]))

void theme_init(void) {
    uint8_t cfg[1];
    int n = pen_read_file("THEMES.CFG", cfg, 1);
    if (n == 1 && cfg[0] < THEME_COUNT) {
        current_theme = cfg[0];
    } else {
        current_theme = 0;
    }
}

void theme_set(int index) {
    uint8_t cfg[1];
    if (index < 0 || index >= (int)THEME_COUNT) index = 0;
    current_theme = index;
    cfg[0] = (uint8_t)current_theme;
    pen_write_file("THEMES.CFG", cfg, 1);
}

int theme_get_index(void) { return current_theme; }
const theme_t* theme_get(void) { return &themes[current_theme]; }
int theme_count(void) { return (int)THEME_COUNT; }

const char* theme_name(int index) {
    if (index < 0 || index >= (int)THEME_COUNT) return "Unknown";
    return themes[index].name;
}