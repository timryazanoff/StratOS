#include <types.h>
#include <core/clip.h>

static char clip_buf[CLIP_MAX];

void clip_set(const char *text)
{
    int i;
    for (i = 0; i < CLIP_MAX - 1 && text && text[i]; i++) {
        clip_buf[i] = text[i];
    }
    clip_buf[i] = 0;
}

const char *clip_get(void)
{
    return clip_buf;
}