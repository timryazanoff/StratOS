#include <api/tapioca/tapioca_fs.h>
#include <fs/vfs.h>
#include <fs/pen.h>
#include <lib/libstrat.h>

/* ==========================================
 * IN-MEMORY FILE DESCRIPTOR CACHE
 * Since the StratOS VFS currently uses a "read-whole-file" 
 * and "write-whole-file" model (vfs_read_file / pen_write_file),
 * we simulate standard POSIX streaming (open/read/write/close) 
 * by caching the file in memory and flushing it on close.
 * ========================================== */
#define MAX_OPEN_FILES 16
#define MAX_FILE_SIZE  65536 /* 64KB per file limit for the cache */

typedef struct {
    int active;
    char path[64];
    uint32_t mode;
    uint8_t *buffer;
    uint32_t size;
    uint32_t pos;
    int dirty;
} strat_fs_entry_t;

static strat_fs_entry_t g_files[MAX_OPEN_FILES];
static uint8_t g_file_pool[MAX_OPEN_FILES][MAX_FILE_SIZE]; /* 1MB static pool */

strat_file_t strat_fs_open(const char *path, uint32_t mode) {
    if (!path || !path[0]) return STRAT_FILE_INVALID;
    
    int slot = -1;
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (!g_files[i].active) { slot = i; break; }
    }
    if (slot < 0) return STRAT_FILE_INVALID;

    strat_fs_entry_t *f = &g_files[slot];
    f->active = 1;
    f->pos = 0;
    f->dirty = 0;
    f->mode = mode;
    f->buffer = g_file_pool[slot];
    
    /* Copy path */
    int i = 0;
    while (path[i] && i < 63) { f->path[i] = path[i]; i++; }
    f->path[i] = 0;

    /* Load existing file into memory if it exists */
    int n = vfs_read_file(path, f->buffer, MAX_FILE_SIZE);
    if (n > 0) {
        f->size = n;
    } else {
        f->size = 0;
        if (!(mode & STRAT_FS_CREATE)) {
            f->active = 0;
            return STRAT_FILE_INVALID;
        }
    }

    if (mode & STRAT_FS_APPEND) {
        f->pos = f->size;
    }

    return slot;
}

int strat_fs_close(strat_file_t file) {
    if (file < 0 || file >= MAX_OPEN_FILES || !g_files[file].active) return -1;
    strat_fs_entry_t *f = &g_files[file];
    
    /* Flush to disk if modified */
    if (f->dirty && (f->mode & STRAT_FS_WRITE)) {
        pen_write_file(f->path, f->buffer, f->size);
    }
    
    f->active = 0;
    return 0;
}

int strat_fs_read(strat_file_t file, void *buf, uint32_t len) {
    if (file < 0 || file >= MAX_OPEN_FILES || !g_files[file].active) return -1;
    strat_fs_entry_t *f = &g_files[file];
    
    if (!(f->mode & STRAT_FS_READ)) return -1;
    if (f->pos >= f->size) return 0;
    
    uint32_t to_read = len;
    if (f->pos + to_read > f->size) to_read = f->size - f->pos;
    
    uint8_t *dst = (uint8_t*)buf;
    uint8_t *src = f->buffer + f->pos;
    for (uint32_t i = 0; i < to_read; i++) dst[i] = src[i];
    
    f->pos += to_read;
    return to_read;
}

int strat_fs_write(strat_file_t file, const void *buf, uint32_t len) {
    if (file < 0 || file >= MAX_OPEN_FILES || !g_files[file].active) return -1;
    strat_fs_entry_t *f = &g_files[file];
    
    if (!(f->mode & STRAT_FS_WRITE)) return -1;
    
    uint32_t to_write = len;
    if (f->pos + to_write > MAX_FILE_SIZE) to_write = MAX_FILE_SIZE - f->pos;
    
    uint8_t *dst = f->buffer + f->pos;
    const uint8_t *src = (const uint8_t*)buf;
    for (uint32_t i = 0; i < to_write; i++) dst[i] = src[i];
    
    f->pos += to_write;
    if (f->pos > f->size) f->size = f->pos;
    f->dirty = 1;
    
    return to_write;
}

int strat_fs_seek(strat_file_t file, int32_t offset, int origin) {
    if (file < 0 || file >= MAX_OPEN_FILES || !g_files[file].active) return -1;
    strat_fs_entry_t *f = &g_files[file];
    
    int32_t new_pos = f->pos;
    if (origin == 0) new_pos = offset;         /* SEEK_SET */
    else if (origin == 1) new_pos += offset;    /* SEEK_CUR */
    else if (origin == 2) new_pos = f->size + offset; /* SEEK_END */
    
    if (new_pos < 0) new_pos = 0;
    if (new_pos > (int32_t)f->size) new_pos = f->size;
    
    f->pos = new_pos;
    return f->pos;
}

uint32_t strat_fs_size(strat_file_t file) {
    if (file < 0 || file >= MAX_OPEN_FILES || !g_files[file].active) return 0;
    return g_files[file].size;
}

int strat_fs_exists(const char *path) {
    if (!path || !path[0]) return 0;
    uint8_t tmp[16];
    int n = vfs_read_file(path, tmp, sizeof(tmp));
    return (n >= 0) ? 1 : 0;
}

int strat_fs_delete(const char *path) {
    if (!path || !path[0]) return -1;
    return pen_delete_file(path);
}

int strat_fs_load_file(const char *path, void *buf, uint32_t max_len) {
    /* Route directly through pen_read_file so it respects the CWD */
    return pen_read_file(path, buf, max_len);
}

int strat_fs_save_file(const char *path, const void *buf, uint32_t len) {
    return pen_write_file(path, buf, len);
}

int strat_fs_list_dir(const char *path, strat_fs_dirent_t *out, int max_entries) {
    char old_cwd[64];
    int need_chdir = 1;
    
    /* THE "DOT" TRAP FIX: If path is ".", we are already there! */
    if (path[0] == '.' && path[1] == 0) need_chdir = 0;

    if (need_chdir) {
        pen_get_cwd(old_cwd, 64);
        if (pen_chdir(path) != 0) return 0; /* Failed to change directory */
    }
    
    char raw_names[32][13];
    char raw_lfn[32][64];
    uint8_t attrs[32];
    int raw_count = pen_dir(raw_names, raw_lfn, attrs, 32);
    if (raw_count < 0) raw_count = 0;
    
    int count = 0;
    for (int i = 0; i < raw_count && count < max_entries; i++) {
        if (attrs[i] & 0x10) continue; /* Skip directories */
        if (attrs[i] & 0x02) continue; /* Skip hidden files */
        
        strat_strncpy(out[count].name, raw_names[i], 13);
        strat_strncpy(out[count].lfn, raw_lfn[i], 64);
        out[count].attrs = attrs[i];
        count++;
    }
    
    if (need_chdir) pen_chdir(old_cwd);
    return count;
}

int strat_fs_list_all(const char *path, strat_fs_dirent_t *out, int max_entries) {
    char old_cwd[64];
    int need_chdir = 1;
    
    /* THE "DOT" TRAP FIX: If path is ".", we are already there! */
    if (path[0] == '.' && path[1] == 0) need_chdir = 0;

    if (need_chdir) {
        pen_get_cwd(old_cwd, 64);
        if (pen_chdir(path) != 0) return 0; /* Failed to change directory */
    }
    
    char raw_names[64][13];
    char raw_lfn[64][64];
    uint8_t attrs[64];
    int raw_count = pen_dir(raw_names, raw_lfn, attrs, 64);
    if (raw_count < 0) raw_count = 0;
    
    int count = 0;
    for (int i = 0; i < raw_count && count < max_entries; i++) {
        /* Skip the . and .. ghost entries */
        if (raw_names[i][0] == '.' && (raw_names[i][1] == ' ' || raw_names[i][1] == '.' || raw_names[i][1] == 0)) {
            continue;
        }
        
        strat_strncpy(out[count].name, raw_names[i], 13);
        strat_strncpy(out[count].lfn, raw_lfn[i], 64);
        out[count].attrs = attrs[i];
        count++;
    }
    
    if (need_chdir) pen_chdir(old_cwd);
    return count;
}

int strat_fs_chdir(const char *path) {
    return pen_chdir(path);
}

void strat_fs_get_cwd(char *buf, int max) {
    pen_get_cwd(buf, max);
}

int strat_fs_list_names(const char *path, char names[][13], int max) {
    strat_fs_dirent_t dirs[32];
    int count = strat_fs_list_dir(path, dirs, max);
    for (int i = 0; i < count; i++) {
        strat_strncpy(names[i], dirs[i].name, 13);
    }
    return count;
}

int strat_fs_rename(const char *old_name, const char *new_name) {
    return pen_rename_file(old_name, new_name);
}