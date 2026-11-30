#include <graphics/palette.h>
#include <graphics/framebuffer.h>

/* ========== THE DECREE ==========
 * Sixteen entries, 6-bit DAC components.
 * Every hue the OS will ever wear is decided here.
 *
 *  0 INK        outlines, cursor edge, shadows
 *  1 ABYSS      desktop field, title bars
 *  2 MOSS       green slot
 *  3 TEAL       accent rules, underlines
 *  4 RUST       red slot
 *  5 PLUM       magenta slot
 *  6 SAND       brown slot
 *  7 MIST       window bodies
 *  8 SLATE      dark grey slot
 *  9 PERIWINKLE watermark, outer frames
 * 10 MINT       light green slot
 * 11 ICE        light cyan slot
 * 12 CORAL      light red slot
 * 13 ORCHID     light magenta slot
 * 14 AMBER      click feedback
 * 15 BONE       white slot: borders, titles, cursor
 */
static const uint8_t riga[16][3] = {
    {  0,  0,  0 },   /*  0 INK        */
    { 10, 12, 34 },   /*  1 ABYSS      */
    { 20, 40, 24 },   /*  2 MOSS       */
    { 16, 42, 44 },   /*  3 TEAL       */
    { 48, 20, 16 },   /*  4 RUST       */
    { 40, 18, 40 },   /*  5 PLUM       */
    { 44, 34, 20 },   /*  6 SAND       */
    { 44, 46, 50 },   /*  7 MIST       */
    { 24, 25, 28 },   /*  8 SLATE      */
    { 34, 40, 62 },   /*  9 PERIWINKLE */
    { 30, 56, 44 },   /* 10 MINT       */
    { 34, 56, 60 },   /* 11 ICE        */
    { 62, 36, 32 },   /* 12 CORAL      */
    { 56, 34, 56 },   /* 13 ORCHID     */
    { 63, 48, 16 },   /* 14 AMBER      */
    { 62, 61, 58 }    /* 15 BONE       */
};

static void palette_pause(void)
{
    volatile int i;
    for (i = 0; i < 120000; i++) {
        __asm__("nop");
    }
}

void palette_load_riga(void)
{
    int i;
    for (i = 0; i < 16; i++) {
        fb_set_palette_entry((uint8_t)i, riga[i][0], riga[i][1], riga[i][2]);
    }
}

void palette_load_black(void)
{
    int i;
    for (i = 0; i < 16; i++) {
        fb_set_palette_entry((uint8_t)i, 0, 0, 0);
    }
}

void palette_fade_in(int steps)
{
    int s, i;

    if (steps < 1) {
        steps = 1;
    }

    for (s = 1; s <= steps; s++) {
        for (i = 0; i < 16; i++) {
            fb_set_palette_entry((uint8_t)i,
                (uint8_t)((riga[i][0] * s) / steps),
                (uint8_t)((riga[i][1] * s) / steps),
                (uint8_t)((riga[i][2] * s) / steps));
        }
        palette_pause();
    }
}

void palette_fade_out(int steps)
{
    int s, i;

    if (steps < 1) {
        steps = 1;
    }

    for (s = steps; s >= 1; s--) {
        for (i = 0; i < 16; i++) {
            fb_set_palette_entry((uint8_t)i,
                (uint8_t)((riga[i][0] * s) / steps),
                (uint8_t)((riga[i][1] * s) / steps),
                (uint8_t)((riga[i][2] * s) / steps));
        }
        palette_pause();
    }

    for (i = 0; i < 16; i++) {
        fb_set_palette_entry((uint8_t)i, 0, 0, 0);
    }
}