#include <api/tapioca/tapioca_config.h>
#include <fs/vfs.h>
#include <fs/pen.h>
#include <types.h>

#define INI_MAX_SIZE 4096

/* Dual-buffer system for safe reading and atomic writing */
static char g_read_buf[INI_MAX_SIZE + 1];
static char g_write_buf[INI_MAX_SIZE + 1];

/* ==========================================
 * BARE-METAL STRING HELPERS
 * ========================================== */
static int local_strlen(const char *s) { int i = 0; while(s[i]) i++; return i; }

static int local_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *(unsigned char*)a - *(unsigned char*)b;
}

static void local_strcpy(char *dst, const char *src) {
    while (*src) *dst++ = *src++;
    *dst = 0;
}

static void local_append(char *buf, int *idx, const char *str) {
    while (*str && *idx < INI_MAX_SIZE) buf[(*idx)++] = *str++;
}

static void local_append_int(char *buf, int *idx, int val) {
    char tmp[12]; int i = 0;
    if (val == 0) { tmp[i++] = '0'; }
    else {
        int v = val < 0 ? -val : val;
        while (v) { tmp[i++] = '0' + (v % 10); v /= 10; }
        if (val < 0) tmp[i++] = '-';
    }
    while (i > 0 && *idx < INI_MAX_SIZE) buf[(*idx)++] = tmp[--i];
}

/* ==========================================
 * READ ENGINE
 * ========================================== */
void tapioca_config_get_string(const char *path, const char *section, const char *key, 
                               char *out_buf, int buf_size, const char *fallback) {
    int n = vfs_read_file(path, g_read_buf, INI_MAX_SIZE);
    if (n <= 0) { local_strcpy(out_buf, fallback); return; }
    g_read_buf[n] = 0;

    char *p = g_read_buf;
    int in_section = 0;
    char line[256];

    while (*p) {
        int i = 0;
        while (*p && *p != '\n' && i < 255) line[i++] = *p++;
        line[i] = 0;
        if (*p == '\n') p++;

        /* Trim Windows \r */
        if (i > 0 && line[i-1] == '\r') line[--i] = 0;

        if (line[0] == '[') {
            char *end = line;
            while (*end && *end != ']') end++;
            *end = 0;
            in_section = (local_strcmp(line + 1, section) == 0);
            continue;
        }

        if (in_section) {
            char *eq = line;
            while (*eq && *eq != '=') eq++;
            if (*eq == '=') {
                *eq = 0;
                if (local_strcmp(line, key) == 0) {
                    char *v = eq + 1;
                    int vi = 0;
                    while (v[vi] && vi < buf_size - 1) { out_buf[vi] = v[vi]; vi++; }
                    out_buf[vi] = 0;
                    return;
                }
            }
        }
    }
    local_strcpy(out_buf, fallback);
}

int tapioca_config_get_int(const char *path, const char *section, const char *key, int fallback) {
    char val_str[32];
    tapioca_config_get_string(path, section, key, val_str, sizeof(val_str), "");
    if (val_str[0] == 0) return fallback;
    
    int res = 0, sign = 1; 
    char *p = val_str;
    if (*p == '-') { sign = -1; p++; }
    while (*p >= '0' && *p <= '9') { res = res * 10 + (*p - '0'); p++; }
    return res * sign;
}

/* ==========================================
 * WRITE ENGINE (Atomic Reconstructor)
 * ========================================== */
void tapioca_config_set_string(const char *path, const char *section, const char *key, const char *value) {
    int n = vfs_read_file(path, g_read_buf, INI_MAX_SIZE);
    if (n < 0) n = 0;
    g_read_buf[n] = 0;

    int w = 0; 
    int in_section = 0;
    int section_found = 0;
    int key_written = 0;
    char *p = g_read_buf;
    char line[256];

    while (*p) {
        int i = 0;
        while (*p && *p != '\n' && i < 255) line[i++] = *p++;
        line[i] = 0;
        if (*p == '\n') p++;

        if (line[0] == '[') {
            if (in_section && !key_written) {
                local_append(g_write_buf, &w, key); local_append(g_write_buf, &w, "=");
                local_append(g_write_buf, &w, value); local_append(g_write_buf, &w, "\n");
                key_written = 1;
            }
            char *end = line;
            while (*end && *end != ']') end++;
            *end = 0;
            in_section = (local_strcmp(line + 1, section) == 0);
            if (in_section) section_found = 1;
            
            local_append(g_write_buf, &w, "["); local_append(g_write_buf, &w, line + 1);
            local_append(g_write_buf, &w, "]\n");
            continue;
        }

        if (in_section) {
            char *eq = line;
            while (*eq && *eq != '=') eq++;
            if (*eq == '=') {
                *eq = 0;
                if (local_strcmp(line, key) == 0) {
                    local_append(g_write_buf, &w, key); local_append(g_write_buf, &w, "=");
                    local_append(g_write_buf, &w, value); local_append(g_write_buf, &w, "\n");
                    key_written = 1;
                    continue; 
                }
            }
        }
        local_append(g_write_buf, &w, line); local_append(g_write_buf, &w, "\n");
    }

    if (in_section && !key_written) {
        local_append(g_write_buf, &w, key); local_append(g_write_buf, &w, "=");
        local_append(g_write_buf, &w, value); local_append(g_write_buf, &w, "\n");
        key_written = 1;
    }

    if (!section_found) {
        local_append(g_write_buf, &w, "["); local_append(g_write_buf, &w, section);
        local_append(g_write_buf, &w, "]\n"); local_append(g_write_buf, &w, key);
        local_append(g_write_buf, &w, "="); local_append(g_write_buf, &w, value);
        local_append(g_write_buf, &w, "\n");
    }

    g_write_buf[w] = 0;
    pen_write_file(path, g_write_buf, w);
}

void tapioca_config_set_int(const char *path, const char *section, const char *key, int value) {
    char val_str[16];
    int idx = 0;
    local_append_int(val_str, &idx, value);
    val_str[idx] = 0;
    tapioca_config_set_string(path, section, key, val_str);
}