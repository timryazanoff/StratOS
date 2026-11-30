#ifndef RIGA_GFX_WALLPAPER_H
#define RIGA_GFX_WALLPAPER_H

int wallpaper_load(const char *filename);
void wallpaper_clear(void);
int wallpaper_is_active(void);
const char* wallpaper_get_name(void);
void wallpaper_blit(int x, int y, int w, int h);

#endif