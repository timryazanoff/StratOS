#ifndef API_TAPIOCA_FS_H
#define API_TAPIOCA_FS_H

#include <types.h>

/* ==========================================
 * STRATAPIOCA FILE SYSTEM MODULE
 * Abstracts VFS/FAT32 into a unified, 
 * hardware-agnostic SDK.
 * ========================================== */

 typedef struct {
    char name[13];
    char lfn[64];
    uint8_t attrs;
} strat_fs_dirent_t;

int strat_fs_list_dir(const char *path, strat_fs_dirent_t *out, int max_entries);
/* Lists ALL files and directories (no filtering) */
int strat_fs_list_all(const char *path, strat_fs_dirent_t *out, int max_entries);

/* Opaque file handle */
typedef int strat_file_t;
#define STRAT_FILE_INVALID -1

/* File open modes */
#define STRAT_FS_READ   0x01
#define STRAT_FS_WRITE  0x02
#define STRAT_FS_CREATE 0x04 /* Create if not exists */
#define STRAT_FS_APPEND 0x08

/* File Operations */
strat_file_t strat_fs_open(const char *path, uint32_t mode);
int          strat_fs_close(strat_file_t file);
int          strat_fs_read(strat_file_t file, void *buf, uint32_t len);
int          strat_fs_write(strat_file_t file, const void *buf, uint32_t len);
int          strat_fs_seek(strat_file_t file, int32_t offset, int origin);
uint32_t     strat_fs_size(strat_file_t file);

int strat_fs_load_file(const char *path, void *buf, uint32_t max_len);
int strat_fs_save_file(const char *path, const void *buf, uint32_t len);

/* Utility */
int strat_fs_exists(const char *path);
int strat_fs_delete(const char *path);

/* Directory Navigation */
int strat_fs_chdir(const char *path);
void strat_fs_get_cwd(char *buf, int max);

int strat_fs_list_names(const char *path, char names[][13], int max);
int strat_fs_rename(const char *old_name, const char *new_name);

#endif /* API_TAPIOCA_FS_H */