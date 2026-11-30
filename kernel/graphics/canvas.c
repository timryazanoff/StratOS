#include <graphics/canvas.h>
#include <graphics/framebuffer.h>
#include <graphics/font5x7.h>

/* The OS name, bottom-right, in the system's own 5x7 voice */
void canvas_draw_watermark(void)
{
    const char *name = "StratOS";
    int w = font5x7_string_width(name, 1);

    font5x7_draw_string(FB_WIDTH - 8 - w, FB_HEIGHT - 35, name, 1,
                        CANVAS_WATERMARK);
}

void canvas_init(void)
{
    fb_clear(CANVAS_BG);
    canvas_draw_watermark();
}