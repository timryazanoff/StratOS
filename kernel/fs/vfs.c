#include <fs/vfs.h>
#include <fs/pen.h>      /* Existing FAT32 backend */
#include <lib/libstrat.h>

#define MAX_MOUNTS 8
static vfs_mount_t mounts[MAX_MOUNTS];
static int num_mounts = 0;

/* Internal: Find which mount handles a given path */
static vfs_mount_t *vfs_resolve(const char *path, const char **rel_path) {
    /* Simple longest-prefix match */
    vfs_mount_t *best = 0;
    int best_len = -1;
    
    for (int i = 0; i < num_mounts; i++) {
        if (!mounts[i].active) continue;
        int mlen = strat_strlen(mounts[i].mount_point);
        if (strat_strncmp(path, mounts[i].mount_point, mlen) == 0) {
            if (mlen > best_len) {
                best = &mounts[i];
                best_len = mlen;
            }
        }
    }
    
    if (best && rel_path) {
        *rel_path = path + best_len;
        if (**rel_path == '/') (*rel_path)++;
    }
    return best;
}

int vfs_init(void) {
    num_mounts = 0;
    for (int i = 0; i < MAX_MOUNTS; i++) mounts[i].active = 0;
    return 0;
}

int vfs_register_fs(const char *mount_point, const vfs_ops_t *ops, void *device_data) {
    if (num_mounts >= MAX_MOUNTS) return -1;
    strat_strncpy(mounts[num_mounts].mount_point, mount_point, 32);
    mounts[num_mounts].ops = ops;
    mounts[num_mounts].device_data = device_data;
    mounts[num_mounts].active = 1;
    num_mounts++;
    return 0;
}

/* === Backward-Compatible Wrappers === */
/* These allow existing apps to work WITHOUT modification during transition */

int vfs_read_file(const char *path, void *buf, uint32_t max_len) {
    /* Try VFS first */
    const char *rel;
    vfs_mount_t *m = vfs_resolve(path, &rel);
    if (m && m->ops->open) {
        vfs_file_t *f = m->ops->open(rel, VFS_MODE_READ);
        if (f) {
            int n = m->ops->read(f, buf, max_len);
            m->ops->close(f);
            return n;
        }
    }
    /* Fallback: Direct FAT32 access for unmigrated paths */
    return pen_read_file(path, (uint8_t*)buf, max_len);
}

int vfs_write_file(const char *path, const void *buf, uint32_t len) {
    const char *rel;
    vfs_mount_t *m = vfs_resolve(path, &rel);
    if (m && m->ops->open) {
        vfs_file_t *f = m->ops->open(rel, VFS_MODE_WRITE | VFS_MODE_CREATE);
        if (f) {
            int n = m->ops->write(f, buf, len);
            m->ops->close(f);
            return n;
        }
    }
    /* Fallback */
    return pen_write_file(path, (uint8_t*)buf, len);
}

/* ==========================================
 * FAT32 VFS STUB
 * ==========================================
 * Currently relies on the fallback in vfs_read_file/vfs_write_file 
 * which calls pen_read_file/pen_write_file directly when these 
 * function pointers are NULL. This satisfies the linker while 
 * keeping the existing FAT32 backend fully operational.
 */
/* ==========================================
 * FAT32 VFS STUB
 * ========================================== */
const vfs_ops_t fat32_vfs_ops = {
    "fat32", /* name */
    0,    /* mount */
    0,    /* unmount */
    0,    /* open */
    0,    /* close */
    0,    /* read */
    0,    /* write */
    0,    /* seek */
    0,    /* size */
    0,    /* stat */
    0     /* list_dir */
};