#ifndef STRATOS_HAL_STORAGE_H
#define STRATOS_HAL_STORAGE_H

#include <types.h>

#define HAL_STORAGE_MAX_DEVICES 4

/* Standard Device IDs for quick access */
#define HAL_DEV_HDD   0
#define HAL_DEV_CDROM 1

/* ==========================================
 * BLOCK DEVICE DESCRIPTOR
 * ========================================== */
typedef struct {
    int active;
    const char *name;
    uint32_t sector_size; /* 512 for HDD, 2048 for CD-ROM */
    
    /* Function pointers to the underlying silicon drivers */
    int (*read_sectors)(uint32_t lba, uint32_t count, void *buffer);
    int (*write_sectors)(uint32_t lba, uint32_t count, const void *buffer);
} hal_storage_device_t;

/* ==========================================
 * THE UNIFIED STORAGE API
 * ========================================== */

/* Initialize the HAL subsystem */
void hal_storage_init(void);

/* Register a new block device. Returns the assigned Device ID, or -1 on failure. */
int hal_storage_register(const char *name, uint32_t sector_size,
                         int (*read)(uint32_t, uint32_t, void*),
                         int (*write)(uint32_t, uint32_t, const void*));

/* Read/Write sectors from a specific device */
int hal_storage_read(int dev_id, uint32_t lba, uint32_t count, void *buffer);
int hal_storage_write(int dev_id, uint32_t lba, uint32_t count, const void *buffer);

/* Telemetry for the Filesystem layer */
uint32_t hal_storage_get_sector_size(int dev_id);
const char* hal_storage_get_name(int dev_id);
int hal_storage_is_active(int dev_id);

#endif /* STRATOS_HAL_STORAGE_H */