#ifndef API_TAPIOCA_CONFIG_H
#define API_TAPIOCA_CONFIG_H

#include <types.h>

/* ==========================================
 * TAPIoca CONFIG & PREFERENCES MODULE
 * Abstracts INI file parsing and persistence.
 * ========================================== */

/* Read an integer from an INI file. Returns fallback if not found. */
int tapioca_config_get_int(const char *path, const char *section, const char *key, int fallback);

/* Read a string from an INI file. Copies to out_buf. Uses fallback if not found. */
void tapioca_config_get_string(const char *path, const char *section, const char *key, 
                               char *out_buf, int buf_size, const char *fallback);

/* Write an integer to an INI file. Creates section/key if missing. */
void tapioca_config_set_int(const char *path, const char *section, const char *key, int value);

/* Write a string to an INI file. Creates section/key if missing. */
void tapioca_config_set_string(const char *path, const char *section, const char *key, const char *value);

#endif /* API_TAPIOCA_CONFIG_H */