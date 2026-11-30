#include <graphics/screensaver.h>
#include <graphics/framebuffer.h>
#include <drivers/mouse.h>

#define NUM_STARS 400
#define MAX_DEPTH 256
#define SPEED     2  

typedef struct {
    int x, y, z;
} star_t;

static star_t stars[NUM_STARS];
static int ss_active = 0;

/* Simple pseudo-random number generator (LCG) */
static uint32_t ss_rand_state = 123456789;
static uint32_t ss_rand(void) {
    ss_rand_state = ss_rand_state * 1103515245 + 12345;
    return (ss_rand_state >> 16) & 0x7FFF;
}

void screensaver_init(void) {
    int i;
    ss_rand_state = 987654321; 
    for (i = 0; i < NUM_STARS; i++) {
        stars[i].x = (int)(ss_rand() % FB_WIDTH) - (FB_WIDTH / 2);
        stars[i].y = (int)(ss_rand() % FB_HEIGHT) - (FB_HEIGHT / 2);
        stars[i].z = (int)(ss_rand() % MAX_DEPTH) + 1;
    }
    fb_clear(FB_BLACK);
    fb_flush();
    ss_active = 1;
}

void screensaver_tick(void) {
    int i;
    if (!ss_active) return;

    fb_clear(FB_BLACK);

    for (i = 0; i < NUM_STARS; i++) {
        stars[i].z -= SPEED;

        if (stars[i].z <= 0) {
            stars[i].x = (int)(ss_rand() % FB_WIDTH) - (FB_WIDTH / 2);
            stars[i].y = (int)(ss_rand() % FB_HEIGHT) - (FB_HEIGHT / 2);
            stars[i].z = MAX_DEPTH;
        }

        int sx = (stars[i].x * 128) / stars[i].z + (FB_WIDTH / 2);
        int sy = (stars[i].y * 128) / stars[i].z + (FB_HEIGHT / 2);

        if (sx >= 0 && sx < FB_WIDTH && sy >= 0 && sy < FB_HEIGHT) {
            uint8_t color;
            if (stars[i].z > 128) {
                color = 232 + ((256 - stars[i].z) * 23 / 128); 
            } else {
                color = 15; 
            }
            
            fb_put_pixel(sx, sy, color);
            
            /* Draw 2x2 block for close stars, with strict bounds checking */
            if (stars[i].z < 64) {
                if (sx + 1 < FB_WIDTH) fb_put_pixel(sx + 1, sy, color);
                if (sy + 1 < FB_HEIGHT) fb_put_pixel(sx, sy + 1, color);
                if (sx + 1 < FB_WIDTH && sy + 1 < FB_HEIGHT) fb_put_pixel(sx + 1, sy + 1, color);
            }
        }
    }
    fb_flush();
}

void screensaver_cleanup(void) {
    ss_active = 0;
    
    mouse_hide();
    fb_clear(FB_DARK_GREY); 
    fb_flush(); 
}