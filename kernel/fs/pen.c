#include <fs/pen.h>
#include "../lib/string.h"

/* ---------- Port I/O ---------- */
static uint8_t inb(uint16_t port) { uint8_t val; __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port)); return val; }
static void outb(uint16_t port, uint8_t val) { __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port)); }
static uint16_t inw(uint16_t port) { uint16_t val; __asm__ volatile("inw %1, %0" : "=a"(val) : "Nd"(port)); return val; }
static void outw(uint16_t port, uint16_t val) { __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port)); }

/* ---------- ATA PIO, 28-bit LBA ---------- */
#define PEN_SECT 512
static uint8_t sec_a[PEN_SECT];
static uint8_t cl_buf[131072];          // Supports up to 256 sectors per cluster (128KB)

static void ata_wait_bsy(void) { volatile int t = 1000000; while ((inb(0x1F7) & 0x80) && t--) { } }

static int ata_rw(uint32_t lba, uint8_t *buf, int write) {
    int i; volatile int t;
    ata_wait_bsy();
    outb(0x3F6, 0x00); outb(0x1F2, 0x01);
    outb(0x1F3, (uint8_t)(lba & 0xFF)); outb(0x1F4, (uint8_t)((lba >> 8) & 0xFF));
    outb(0x1F5, (uint8_t)((lba >> 16) & 0xFF)); outb(0x1F6, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    outb(0x1F7, write ? 0x30 : 0x20);
    t = 1000000;
    while (!(inb(0x1F7) & 0x08)) { if (--t == 0) return -1; }
    if (write) {
        const uint16_t *src = (const uint16_t *)(const void *)buf;
        for (i = 0; i < 256; i++) outw(0x1F0, src[i]);
        outb(0x1F7, 0xE7); ata_wait_bsy();
    } else {
        uint16_t *dst = (uint16_t *)(void *)buf;
        for (i = 0; i < 256; i++) dst[i] = inw(0x1F0);
    }
    return 0;
}

#define rd(lba, buf) ata_rw((lba), (buf), 0)
#define wr(lba, buf) ata_rw((lba), (buf), 1)

/* ---------- Geometry ---------- */
static uint32_t part_lba, reserved, fat_count, fat_size, spc, data_start, root_cluster;
static uint32_t total_sectors_global = 0;
static uint32_t cwd_cluster;
static char cwd_path[64];
static int pen_ready = 0;

int pen_init(void) {
    if (rd(0, sec_a)) return -1;
    part_lba = 0;
    if (sec_a[510] == 0x55 && sec_a[511] == 0xAA) {
        uint8_t type = sec_a[0x1C2];
        if (type == 0x0B || type == 0x0C) {
            part_lba = *(const uint32_t *)(const void *)(sec_a + 0x1C6);
            if (rd(part_lba, sec_a)) return -1;
        }
    }
    if (sec_a[0x0B] != 0x00 || sec_a[0x0C] != 0x02) return -1;
    spc = sec_a[0x0D]; reserved = *(const uint16_t *)(const void *)(sec_a + 0x0E);
    fat_count = sec_a[0x10]; fat_size = *(const uint32_t *)(const void *)(sec_a + 0x24);
    root_cluster = *(const uint32_t *)(const void *)(sec_a + 0x2C);
    data_start = part_lba + reserved + fat_count * fat_size;
    total_sectors_global = *(const uint32_t *)(const void *)(sec_a + 0x20);
    if (spc * PEN_SECT > sizeof(cl_buf)) return -1;
    cwd_cluster = root_cluster;
    cwd_path[0] = '/'; cwd_path[1] = 0;
    pen_ready = 1;
    return 0;
}

static uint32_t cluster_lba(uint32_t c) { return data_start + (c - 2) * spc; }
static int read_cluster(uint32_t c, uint8_t *dst) { uint32_t s; for (s = 0; s < spc; s++) { if (rd(cluster_lba(c) + s, dst + s * PEN_SECT)) return -1; } return 0; }
static int write_cluster(uint32_t c, const uint8_t *src) { uint32_t s; for (s = 0; s < spc; s++) { if (wr(cluster_lba(c) + s, (uint8_t *)(const void *)(src + s * PEN_SECT))) return -1; } return 0; }

/* ---------- FAT access ---------- */
static uint32_t fat_get(uint32_t c) {
    uint32_t off = c * 4, sect = part_lba + reserved + off / PEN_SECT, idx = (off % PEN_SECT) / 4;
    if (rd(sect, sec_a)) return 0x0FFFFFF7;
    return *(const uint32_t *)(const void *)(sec_a + idx * 4);
}

static void fat_set(uint32_t c, uint32_t val) {
    uint32_t off = c * 4, sect = part_lba + reserved + off / PEN_SECT, idx = (off % PEN_SECT) / 4, f;
    if (rd(sect, sec_a)) return;
    *(uint32_t *)(void *)(sec_a + idx * 4) = val;
    for (f = 0; f < fat_count; f++) wr(sect + f * fat_size, sec_a);
}

static uint32_t fat_find_free(void) {
    uint32_t s, i;
    for (s = 0; s < fat_size; s++) {
        if (rd(part_lba + reserved + s, sec_a)) return 0;
        for (i = 0; i < 128; i++) {
            uint32_t c = s * 128 + i; if (c < 2) continue;
            if (*(const uint32_t *)(const void *)(sec_a + i * 4) == 0) return c;
        }
    }
    return 0;
}

static void free_chain(uint32_t c) {
    uint32_t steps = 0;
    while (c >= 2 && c < 0x0FFFFFF0 && steps < 4096) { uint32_t n = fat_get(c); fat_set(c, 0); c = n; steps++; }
}

/* ---------- 8.3 names ---------- */
static void make83(const char *name, uint8_t *e) {
    int i = 0, n = 0;
    for (i = 0; i < 11; i++) e[i] = ' ';
    i = 0;
    while (name[i] && name[i] != '.' && n < 8) { char c = name[i]; if (c >= 'a' && c <= 'z') c -= 32; e[n++] = (uint8_t)c; i++; }
    if (name[i] == '.') {
        i++; n = 8;
        while (name[i] && n < 11) { char c = name[i]; if (c >= 'a' && c <= 'z') c -= 32; e[n++] = (uint8_t)c; i++; }
    }
}

/* ---------- Directory Traversal ---------- */
static int dir_find(uint32_t start_c, const uint8_t *e83, uint32_t *dc, uint32_t *di) {
    uint32_t c = start_c;
    while (c >= 2 && c < 0x0FFFFFF0) {
        uint32_t per = spc * 16, i;
        if (read_cluster(c, cl_buf)) return -1;
        for (i = 0; i < per; i++) {
            const uint8_t *d = cl_buf + i * 32; int k, same = 1;
            if (d[0] == 0x00) return -1;
            if (d[0] == 0xE5 || d[0x0B] == 0x0F) continue;
            for (k = 0; k < 11; k++) if (d[k] != e83[k]) same = 0;
            if (same) { *dc = c; *di = i; return 0; }
        }
        c = fat_get(c);
    }
    return -1;
}

static int dir_free_slot(uint32_t start_c, uint32_t *dc, uint32_t *di, int *was_end) {
    uint32_t c = start_c;
    while (c >= 2 && c < 0x0FFFFFF0) {
        uint32_t per = spc * 16, i;
        if (read_cluster(c, cl_buf)) return -1;
        for (i = 0; i < per; i++) {
            uint8_t b = cl_buf[i * 32];
            if (b == 0xE5) { *dc = c; *di = i; *was_end = 0; return 0; }
            if (b == 0x00) { *dc = c; *di = i; *was_end = 1; return 0; }
        }
        c = fat_get(c);
    }
    return -1;
}

/* ==========================================
 * INTERNAL FILE OPERATIONS (Flat Directory)
 * ========================================== */
static int internal_write_file(const char *name, const uint8_t *data, uint32_t len) {
    uint8_t e83[11]; uint32_t dc = 0, di = 0, first = 0, prev = 0, need, i; int was_end = 0, found;
    make83(name, e83);
    found = (dir_find(cwd_cluster, e83, &dc, &di) == 0);
    if (!found && dir_free_slot(cwd_cluster, &dc, &di, &was_end)) return -1;
    if (found) {
        uint32_t old_first;
        if (read_cluster(dc, cl_buf)) return -1;
        old_first = ((uint32_t)*(const uint16_t *)(const void *)(cl_buf + di * 32 + 0x14) << 16) | *(const uint16_t *)(const void *)(cl_buf + di * 32 + 0x1A);
        free_chain(old_first);
    }
    need = (len + spc * PEN_SECT - 1) / (spc * PEN_SECT); if (need == 0) need = 1;
    for (i = 0; i < need; i++) {
        uint32_t c = fat_find_free(), off = i * spc * PEN_SECT, chunk = len - off, k;
        if (!c) return -1;
        fat_set(c, 0x0FFFFFFF);
        if (prev) fat_set(prev, c); else first = c;
        prev = c;
        if (chunk > spc * PEN_SECT) chunk = spc * PEN_SECT;
        for (k = 0; k < spc * PEN_SECT; k++) cl_buf[k] = (k < chunk) ? data[off + k] : 0;
        if (write_cluster(c, cl_buf)) return -1;
    }
    if (read_cluster(dc, cl_buf)) return -1;
    uint8_t *d = cl_buf + di * 32; int k;
    for (k = 0; k < 11; k++) d[k] = e83[k];
    d[0x0B] = 0x20;
    *(uint16_t *)(void *)(d + 0x14) = (uint16_t)(first >> 16);
    *(uint16_t *)(void *)(d + 0x1A) = (uint16_t)(first & 0xFFFF);
    *(uint32_t *)(void *)(d + 0x1C) = len;
    if (was_end && di + 1 < spc * 16) cl_buf[(di + 1) * 32] = 0x00;
    return write_cluster(dc, cl_buf);
}

static int internal_read_file(const char *name, uint8_t *buf, uint32_t max) {
    uint8_t e83[11]; uint32_t dc, di, c, size, off = 0;
    make83(name, e83);
    if (dir_find(cwd_cluster, e83, &dc, &di)) return -1;
    if (read_cluster(dc, cl_buf)) return -1;
    size = *(const uint32_t *)(const void *)(cl_buf + di * 32 + 0x1C);
    c = ((uint32_t)*(const uint16_t *)(const void *)(cl_buf + di * 32 + 0x14) << 16) | *(const uint16_t *)(const void *)(cl_buf + di * 32 + 0x1A);
    while (c >= 2 && c < 0x0FFFFFF0 && off < size && off < max) {
        uint32_t chunk = spc * PEN_SECT, k;
        if (off + chunk > size) chunk = size - off; if (off + chunk > max) chunk = max - off;
        if (read_cluster(c, cl_buf)) break;
        for (k = 0; k < chunk; k++) buf[off + k] = cl_buf[k];
        off += chunk; c = fat_get(c);
    }
    return (int)off;
}

/* ==========================================
 * THE VFS PATH RESOLVER (Subdirectory Support)
 * ========================================== */
static int resolve_and_pivot(const char *path, char *filename_out) {
    int i, last_slash = -1;
    char target_dir[64];
    char component[16];
    int comp_start;
    
    for (i = 0; path[i]; i++) {
        if (path[i] == '/' || path[i] == '\\') last_slash = i;
    }
    
    if (last_slash == -1) {
        for (i = 0; path[i]; i++) filename_out[i] = path[i];
        filename_out[i] = 0;
        return 0;
    }
    
    for (i = 0; path[last_slash + 1 + i]; i++) filename_out[i] = path[last_slash + 1 + i];
    filename_out[i] = 0;
    
    for (i = 0; i < last_slash; i++) target_dir[i] = path[i];
    target_dir[last_slash] = 0;
    
    if (target_dir[0] == '/' || target_dir[0] == '\\') {
        cwd_cluster = root_cluster;
        cwd_path[0] = '/'; cwd_path[1] = 0;
        comp_start = 1;
    } else {
        comp_start = 0;
    }
    
    i = comp_start;
    while (target_dir[i]) {
        int comp_len = 0;
        if (target_dir[i] == '/' || target_dir[i] == '\\') { i++; continue; }
        while (target_dir[i] && target_dir[i] != '/' && target_dir[i] != '\\') {
            if (comp_len < 15) component[comp_len++] = target_dir[i];
            i++;
        }
        component[comp_len] = 0;
        if (comp_len > 0) {
            if (pen_chdir(component) != 0) return -1;
        }
    }
    return 1;
}

/* ---------- Public API (Path Wrappers) ---------- */
int pen_write_file(const char *path, const uint8_t *data, uint32_t len) {
    uint32_t saved_cluster = cwd_cluster;
    char saved_path[64];
    char filename[16];
    int pivot_result, res, i;
    if (!pen_ready && pen_init()) return -1;
    for(i=0; i<63 && cwd_path[i]; i++) saved_path[i] = cwd_path[i];
    saved_path[i] = 0;
    pivot_result = resolve_and_pivot(path, filename);
    if (pivot_result < 0) {
        cwd_cluster = saved_cluster;
        for(i=0; saved_path[i]; i++) cwd_path[i] = saved_path[i];
        cwd_path[i] = 0;
        return -1;
    }
    res = internal_write_file(filename, data, len);
    cwd_cluster = saved_cluster;
    for(i=0; saved_path[i]; i++) cwd_path[i] = saved_path[i];
    cwd_path[i] = 0;
    return res;
}

int pen_read_file(const char *path, uint8_t *buf, uint32_t max) {
    uint32_t saved_cluster = cwd_cluster;
    char saved_path[64];
    char filename[16];
    int pivot_result, res, i;
    if (!pen_ready && pen_init()) return -1;
    for(i=0; i<63 && cwd_path[i]; i++) saved_path[i] = cwd_path[i];
    saved_path[i] = 0;
    pivot_result = resolve_and_pivot(path, filename);
    if (pivot_result < 0) {
        cwd_cluster = saved_cluster;
        for(i=0; saved_path[i]; i++) cwd_path[i] = saved_path[i];
        cwd_path[i] = 0;
        return -1;
    }
    res = internal_read_file(filename, buf, max);
    cwd_cluster = saved_cluster;
    for(i=0; saved_path[i]; i++) cwd_path[i] = saved_path[i];
    cwd_path[i] = 0;
    return res;
}

/* ---------- Directory Listing & Management ---------- */
int pen_dir(char out[][13], char display_names[][64], uint8_t attrs[], int max) {
    uint32_t c = cwd_cluster; int n = 0;
    char lfn_buf[256];
    int lfn_len = 0;

    if (!pen_ready && pen_init()) return 0;
    
    while (c >= 2 && c < 0x0FFFFFF0 && n < max) {
        uint32_t per = spc * 16, i;
        if (read_cluster(c, cl_buf)) break;
        for (i = 0; i < per && n < max; i++) {
            const uint8_t *d = cl_buf + i * 32; 
            int k, j = 0;
            uint8_t attr = d[0x0B];
            
            if (d[0] == 0x00) return n;
            
            if (attr == 0x0F) {
                int seq = d[0] & 0x1F;
                int offsets[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
                for (k = 0; k < 13; k++) {
                    uint16_t ucs2 = d[offsets[k]] | (d[offsets[k]+1] << 8);
                    if (ucs2 == 0x0000 || ucs2 == 0xFFFF) continue;
                    int char_idx = (seq - 1) * 13 + k;
                    if (char_idx < 255) {
                        lfn_buf[char_idx] = (ucs2 < 128 && ucs2 >= 32) ? (char)ucs2 : '?';
                        if (char_idx >= lfn_len) lfn_len = char_idx + 1;
                    }
                }
                continue;
            }
            
            /* Ignore Deleted, Volume Labels, and HIDDEN (Soft-Deleted) files */
            if (d[0] == 0xE5 || (attr & 0x08) || (attr & 0x02)) {
                lfn_len = 0;
                continue;
            }
            /* Hide the Recycle Bin Ledger from the UI */
            if (d[0] == 'T' && d[1] == 'R' && d[2] == 'A' && d[3] == 'S' && 
                d[4] == 'H' && d[8] == 'L' && d[9] == 'O' && d[10] == 'G') {
                lfn_len = 0;
                continue;
            }
            
            for (k = 0; k < 8 && d[k] != ' '; k++) out[n][j++] = (char)d[k];
            if (d[8] != ' ') { out[n][j++] = '.'; for (k = 8; k < 11 && d[k] != ' '; k++) out[n][j++] = (char)d[k]; }
            out[n][j] = 0;
            
            if (lfn_len > 0) {
                lfn_buf[lfn_len] = '\0';
                int copy_len = lfn_len < 63 ? lfn_len : 63;
                for(k=0; k<copy_len; k++) display_names[n][k] = lfn_buf[k];
                display_names[n][copy_len] = '\0';
                lfn_len = 0;
            } else {
                for(k=0; out[n][k]; k++) display_names[n][k] = out[n][k];
                display_names[n][k] = '\0';
            }
            
            if (attrs) attrs[n] = attr;
            n++;
        }
        c = fat_get(c);
    }
    return n;
}

int pen_delete_file(const char *name) {
    uint8_t e83[11]; uint32_t dc, di, first;
    if (!pen_ready && pen_init()) return -1;
    make83(name, e83);
    if (dir_find(cwd_cluster, e83, &dc, &di)) return -1;
    if (read_cluster(dc, cl_buf)) return -1;
    first = ((uint32_t)*(const uint16_t *)(const void *)(cl_buf + di * 32 + 0x14) << 16) | *(const uint16_t *)(const void *)(cl_buf + di * 32 + 0x1A);
    free_chain(first);
    cl_buf[di * 32] = 0xE5;
    return write_cluster(dc, cl_buf);
}

int pen_rename_file(const char *oldname, const char *newname) {
    uint8_t e83[11], n83[11]; uint32_t dc, di, d2, i2; int k;
    if (!pen_ready && pen_init()) return -1;
    make83(oldname, e83); make83(newname, n83);
    if (dir_find(cwd_cluster, e83, &dc, &di)) return -1;
    if (dir_find(cwd_cluster, n83, &d2, &i2) == 0) return -1;
    if (read_cluster(dc, cl_buf)) return -1;
    for (k = 0; k < 11; k++) cl_buf[di * 32 + k] = n83[k];
    return write_cluster(dc, cl_buf);
}

int pen_mkdir(const char *name) {
    uint8_t e83[11]; uint32_t dc, di, new_c; int was_end, k; uint8_t *d;
    if (!pen_ready && pen_init()) return -1;
    make83(name, e83);
    if (dir_find(cwd_cluster, e83, &dc, &di) == 0) return -1;
    if (dir_free_slot(cwd_cluster, &dc, &di, &was_end)) return -1;
    new_c = fat_find_free(); if (!new_c) return -1;
    fat_set(new_c, 0x0FFFFFFF);
    if (read_cluster(dc, cl_buf)) return -1;
    d = cl_buf + di * 32;
    for (k = 0; k < 11; k++) d[k] = e83[k];
    d[0x0B] = 0x10;
    *(uint16_t *)(void *)(d + 0x14) = (uint16_t)(new_c >> 16);
    *(uint16_t *)(void *)(d + 0x1A) = (uint16_t)(new_c & 0xFFFF);
    *(uint32_t *)(void *)(d + 0x1C) = 0;
    if (was_end && di + 1 < spc * 16) cl_buf[(di + 1) * 32] = 0x00;
    if (write_cluster(dc, cl_buf)) return -1;
    uint32_t parent_c = (cwd_cluster == root_cluster) ? 0 : cwd_cluster;
    for (k = 0; k < spc * PEN_SECT; k++) cl_buf[k] = 0;
    d = cl_buf;
    d[0] = '.'; for (k = 1; k < 11; k++) d[k] = ' ';
    d[0x0B] = 0x10;
    *(uint16_t *)(void *)(d + 0x14) = (uint16_t)(new_c >> 16);
    *(uint16_t *)(void *)(d + 0x1A) = (uint16_t)(new_c & 0xFFFF);
    d = cl_buf + 32;
    d[0] = '.'; d[1] = '.'; for (k = 2; k < 11; k++) d[k] = ' ';
    d[0x0B] = 0x10;
    *(uint16_t *)(void *)(d + 0x14) = (uint16_t)(parent_c >> 16);
    *(uint16_t *)(void *)(d + 0x1A) = (uint16_t)(parent_c & 0xFFFF);
    return write_cluster(new_c, cl_buf);
}

int pen_chdir(const char *name) {
    uint8_t e83[11]; uint32_t dc, di, target_c;
    if (!pen_ready && pen_init()) return -1;
    if (name[0] == '.' && name[1] == '.' && name[2] == 0) {
        if (cwd_cluster == root_cluster) return 0;
        if (dir_find(cwd_cluster, (const uint8_t *)"..         ", &dc, &di) == 0) {
            if (read_cluster(dc, cl_buf)) return -1;
            const uint8_t *d = cl_buf + di * 32;
            target_c = ((uint32_t)*(const uint16_t *)(const void *)(d + 0x14) << 16) | *(const uint16_t *)(const void *)(d + 0x1A);
            if (target_c == 0) target_c = root_cluster;
            cwd_cluster = target_c;
            int len = 0; while(cwd_path[len]) len++;
            if (len > 1) { len--; while(len > 1 && cwd_path[len-1] != '/') len--; if (len == 1) cwd_path[1] = 0; else cwd_path[len] = 0; }
            return 0;
        }
        return -1;
    }
    make83(name, e83);
    if (dir_find(cwd_cluster, e83, &dc, &di)) return -1;
    if (read_cluster(dc, cl_buf)) return -1;
    const uint8_t *d = cl_buf + di * 32;
    if (!(d[0x0B] & 0x10)) return -1;
    target_c = ((uint32_t)*(const uint16_t *)(const void *)(d + 0x14) << 16) | *(const uint16_t *)(const void *)(d + 0x1A);
    if (target_c == 0) target_c = root_cluster;
    cwd_cluster = target_c;
    int len = 0, i = 0; while(cwd_path[len]) len++;
    if (len > 1 && cwd_path[len-1] != '/') cwd_path[len++] = '/';
    while (name[i] && len < 62) cwd_path[len++] = name[i++];
    cwd_path[len] = 0;
    return 0;
}

void pen_get_cwd(char *buf, int max) {
    int i = 0; while (i < max - 1 && cwd_path[i]) { buf[i] = cwd_path[i]; i++; } buf[i] = 0;
}

int pen_rmdir(const char *name) {
    uint8_t e83[11];
    uint32_t dc, di, target_c;
    uint32_t c, per, i;
    int empty = 1;
    if (!pen_ready && pen_init()) return -1;
    make83(name, e83);
    if (dir_find(cwd_cluster, e83, &dc, &di)) return -1;
    if (read_cluster(dc, cl_buf)) return -1;
    uint8_t *d = cl_buf + di * 32;
    if (!(d[0x0B] & 0x10)) return -1;
    target_c = ((uint32_t)*(const uint16_t *)(const void *)(d + 0x14) << 16) |
               *(const uint16_t *)(const void *)(d + 0x1A);
    if (target_c == 0) target_c = root_cluster;
    c = target_c;
    while (c >= 2 && c < 0x0FFFFFF0) {
        per = spc * 16;
        if (read_cluster(c, cl_buf)) return -1;
        for (i = 0; i < per; i++) {
            uint8_t b = cl_buf[i * 32];
            if (b == 0x00) break;
            if (b == 0xE5) continue;
            if (i == 0 && cl_buf[0] == '.' && cl_buf[1] == ' ') continue;
            if (i == 1 && cl_buf[32] == '.' && cl_buf[33] == '.' && cl_buf[34] == ' ') continue;
            empty = 0;
            break;
        }
        if (!empty) break;
        c = fat_get(c);
    }
    if (!empty) return -1;
    free_chain(target_c);
    if (read_cluster(dc, cl_buf)) return -1;
    cl_buf[di * 32] = 0xE5;
    return write_cluster(dc, cl_buf);
}

/* ==========================================
 * THE BULLETPROOF RECYCLE BIN (Soft-Delete)
 * Modifies the entry in-place. Zero FAT corruption risk.
 * ========================================== */
int pen_trash_file(const char *name) {
    uint8_t e83[11]; 
    uint32_t dc, di;
    int i;
    if (!pen_ready && pen_init()) return -1;
    
    make83(name, e83);
    if (dir_find(cwd_cluster, e83, &dc, &di)) return -1;
    if (read_cluster(dc, cl_buf)) return -1;
    
    uint8_t *d = cl_buf + di * 32;
    
    /* 1. The Invisible Cloak: Mark as Hidden (0x02) and System (0x04) */
    d[0x0B] |= 0x06; 
    
    /* 2. Write back to the SAME cluster (Zero FAT corruption risk) */
    if (write_cluster(dc, cl_buf)) return -1;
    
    /* 3. Log to TRASH.LOG at root */
    char log_entry[96];
    int len = 0;
    
    for (i = 0; cwd_path[i] && len < 60; i++) log_entry[len++] = cwd_path[i];
    if (len > 0 && log_entry[len-1] != '/') log_entry[len++] = '/';
    for (i = 0; name[i] && len < 80; i++) log_entry[len++] = name[i];
    log_entry[len++] = '\n';
    log_entry[len] = 0;
    
    uint8_t log_buf[4096];
    int log_size = 0;
    
    /* Pivot to root to write the ledger */
    uint32_t saved_cluster = cwd_cluster;
    char saved_path[64];
    for(i = 0; i < 63 && cwd_path[i]; i++) saved_path[i] = cwd_path[i];
    saved_path[i] = 0;
    
    cwd_cluster = root_cluster;
    cwd_path[0] = '/'; cwd_path[1] = 0;
    
    log_size = internal_read_file("TRASH.LOG", log_buf, 4095);
    if (log_size < 0) log_size = 0;
    
    for (i = 0; i < len && log_size < 4095; i++) {
        log_buf[log_size++] = log_entry[i];
    }
    
    internal_write_file("TRASH.LOG", log_buf, log_size);
    
    /* Restore CWD */
    cwd_cluster = saved_cluster;
    for(i = 0; saved_path[i]; i++) cwd_path[i] = saved_path[i];
    cwd_path[i] = 0;
    
    return 0;
}

/* ==========================================
 * DISK STATISTICS (FAT32 Cluster Walker)
 * ========================================== */
void pen_get_disk_stats(uint32_t *total_bytes, uint32_t *free_bytes) {
    /* Calculate total data clusters on the partition */
    uint32_t data_sectors = total_sectors_global - (data_start - part_lba);
    uint32_t total_clusters = data_sectors / spc;
    uint32_t free_clusters = 0;
    uint32_t s, i;

    /* Walk the FAT to count free (0x00000000) clusters */
    for (s = 0; s < fat_size; s++) {
        if (rd(part_lba + reserved + s, sec_a)) break;
        for (i = 0; i < 128; i++) { /* 512 bytes / 4 bytes per FAT32 entry = 128 */
            uint32_t c = s * 128 + i;
            if (c < 2 || c >= total_clusters + 2) continue; /* Skip reserved clusters */
            
            uint32_t val = *(const uint32_t *)(const void *)(sec_a + i * 4) & 0x0FFFFFFF;
            if (val == 0) free_clusters++;
        }
    }

    uint32_t bytes_per_cluster = spc * PEN_SECT;
    *total_bytes = total_clusters * bytes_per_cluster;
    *free_bytes = free_clusters * bytes_per_cluster;
}

/* ==========================================
 * RAW LBA ACCESS (Bypasses FAT32)
 * ========================================== */
int pen_read_lba(uint32_t lba, uint8_t *buf) {
    if (!pen_ready && pen_init()) return -1;
    return ata_rw(lba, buf, 0);
}

int pen_write_lba(uint32_t lba, const uint8_t *buf) {
    if (!pen_ready && pen_init()) return -1;
    return ata_rw(lba, (uint8_t *)(const void *)buf, 1);
}