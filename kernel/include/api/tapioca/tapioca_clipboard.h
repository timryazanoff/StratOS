#ifndef API_TAPIOCA_CLIPBOARD_H
#define API_TAPIOCA_CLIPBOARD_H

#include <types.h>

/* ==========================================
 * TAPIoca CLIPBOARD MODULE
 * Global OS-wide clipboard for text and data.
 * ========================================== */

/* Clears the clipboard */
void tapioca_clipboard_clear(void);

/* Copies a null-terminated string to the clipboard */
void tapioca_clipboard_set_text(const char *text);

/* Retrieves the clipboard text into out_buf. Returns 1 if successful, 0 if empty. */
int  tapioca_clipboard_get_text(char *out_buf, int max_len);

/* Checks if the clipboard currently holds text */
int  tapioca_clipboard_has_text(void);

#endif /* API_TAPIOCA_CLIPBOARD_H */