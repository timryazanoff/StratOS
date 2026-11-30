#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>
#include <graphics/font.h>

static int text_col;
static int text_row;
static uint8_t fg_color;
static uint8_t bg_color;

static void draw_char_at(int x, int y, char c, uint8_t fg, uint8_t bg)
{
    const font_t *f = font_get_default();
    int px, py;

    /* Safety check to prevent crashes if font isn't loaded yet */
    if (!f || f->width == 0 || f->height == 0) return;

    /* Fill background */
    for (py = 0; py < f->height; py++) {
        for (px = 0; px < f->width; px++) {
            fb_put_pixel(x + px, y + py, bg);
        }
    }

    /* Draw glyph foreground */
    font_draw_char(x, y, c, fg, f);
}

static void gfx_scroll(void)
{
    const font_t *f = font_get_default();
    if (!f || f->height == 0) return;
    fb_scroll_up(f->height, bg_color);
}

void gfx_text_init(void)
{
    text_col = 0;
    text_row = 0;
    fg_color = FB_WHITE;
    bg_color = FB_BLACK;
}

void gfx_set_color(uint8_t fg, uint8_t bg)
{
    fg_color = fg;
    bg_color = bg;
}

void gfx_clear(void)
{
    fb_clear(bg_color);
    text_col = 0;
    text_row = 0;
}

void gfx_putchar(char c)
{
    const font_t *f = font_get_default();
    
    /* Safety check to prevent Divide-by-Zero triple faults */
    if (!f || f->width == 0 || f->height == 0) return;

    int cols = FB_WIDTH / f->width;
    int rows = FB_HEIGHT / f->height;

    /* The newline character is safely on one line */
    if (c == '\n') {
        text_col = 0;
        text_row++;
    } else if (c == '\r') {
        text_col = 0;
    } else if (c == '\b') {
        if (text_col > 0) {
            text_col--;
            /* Multiply by font dimensions to get actual pixel coordinates */
            draw_char_at(text_col * f->width, text_row * f->height, ' ', fg_color, bg_color);
        }
    } else if (c >= FONT_FIRST_CHAR && c <= FONT_LAST_CHAR) {
        /* Multiply by font dimensions to get actual pixel coordinates */
        draw_char_at(text_col * f->width, text_row * f->height, c, fg_color, bg_color);
        text_col++;
    }

    if (text_col >= cols) {
        text_col = 0;
        text_row++;
    }
    while (text_row >= rows) {
        gfx_scroll();
        text_row--;
    }
}

void gfx_write_string(const char *s)
{
    while (*s) {
        gfx_putchar(*s);
        s++;
    }
}