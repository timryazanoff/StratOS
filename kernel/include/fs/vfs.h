#ifndef STRATOS_VFS_H
#define STRATOS_VFS_H

#include <types.h>

/* File open modes */
#define VFS_MODE_READ   0x01
#define VFS_MODE_WRITE  0x02
#define VFS_MODE_CREATE 0x04

/* Opaque file handle */
typedef struct vfs_file vfs_file_t;

/* Filesystem operations interface */
typedef struct {
    const char *name;           /* "fat32", "iso9660", etc. */
    int (*mount)(void *device_data);
    int (*unmount)(void);
    
    vfs_file_t *(*open)(const char *path, uint32_t mode);
    int (*close)(vfs_file_t *file);
    int (*read)(vfs_file_t *file, void *buf, uint32_t count);
    int (*write)(vfs_file_t *file, const void *buf, uint32_t count);
    int (*seek)(vfs_file_t *file, int32_t offset, int whence);
    uint32_t (*size)(vfs_file_t *file);
    
    int (*stat)(const char *path, void *stat_buf);
    int (*list_dir)(const char *path, void *entries, int max_entries);
} vfs_ops_t;

/* Mount point entry */
typedef struct {
    char mount_point[32];       /* e.g., "/", "/cdrom" */
    const vfs_ops_t *ops;       /* Function pointers for this FS */
    void *device_data;          /* Backend-specific state */
    int active;
} vfs_mount_t;

/* Core VFS API - Apps call THESE, not pen_* directly */
int vfs_init(void);
int vfs_register_fs(const char *mount_point, const vfs_ops_t *ops, void *device_data);
vfs_file_t *vfs_open(const char *path, uint32_t mode);
int vfs_close(vfs_file_t *file);
int vfs_read(vfs_file_t *file, void *buf, uint32_t count);
int vfs_write(vfs_file_t *file, const void *buf, uint32_t count);

/* Convenience wrappers (backward compatible) */
int vfs_read_file(const char *path, void *buf, uint32_t max_len);
int vfs_write_file(const char *path, const void *buf, uint32_t len);

#endif /* STRATOS_VFS_H */