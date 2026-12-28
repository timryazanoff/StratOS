#include <api/tapioca/tapioca_clipboard.h>

#define CLIPBOARD_MAX_SIZE 4096

static char g_clipboard_buf[CLIPBOARD_MAX_SIZE];
static int g_clipboard_len = 0;

void tapioca_clipboard_clear(void) {
    g_clipboard_buf[0] = 0;
    g_clipboard_len = 0;
}

void tapioca_clipboard_set_text(const char *text) {
    if (!text) {
        tapioca_clipboard_clear();
        return;
    }
    int i = 0;
    while (text[i] && i < CLIPBOARD_MAX_SIZE - 1) {
        g_clipboard_buf[i] = text[i];
        i++;
    }
    g_clipboard_buf[i] = 0;
    g_clipboard_len = i;
}

int tapioca_clipboard_get_text(char *out_buf, int max_len) {
    if (g_clipboard_len == 0 || !out_buf || max_len <= 0) return 0;
    
    int copy_len = g_clipboard_len;
    if (copy_len >= max_len) copy_len = max_len - 1;
    
    for (int i = 0; i < copy_len; i++) {
        out_buf[i] = g_clipboard_buf[i];
    }
    out_buf[copy_len] = 0;
    return 1;
}

int tapioca_clipboard_has_text(void) {
    return (g_clipboard_len > 0);
}