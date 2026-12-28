#ifndef API_TAPIOCA_ICON_H
#define API_TAPIOCA_ICON_H

#include <types.h>

/* ==========================================
 * TAPIoca ICON & ASSET ENGINE
 * Centralized, LRU-cached icon management.
 * ========================================== */

#define TAPIOCA_ICON_INVALID -1

/* Initialize the icon cache engine (called at boot) */
void tapioca_icon_init(void);

/* Load an icon from the VFS into the cache. 
   Returns an opaque Icon ID, or TAPIOCA_ICON_INVALID on failure. */
int  tapioca_icon_load(const char *path);

/* Remove an icon from the cache manually */
void tapioca_icon_unload(int id);

/* Draw a cached icon to the screen at (x, y) */
void tapioca_icon_draw(int id, int x, int y);

/* Get the dimensions of a cached icon for layout/hit-testing math */
int  tapioca_icon_get_width(int id);
int  tapioca_icon_get_height(int id);

#endif /* API_TAPIOCA_ICON_H */