#include <hal/storage.h>
#include <graphics/gfx_text.h>

/* ==========================================
 * INTERNAL STATE
 * ========================================== */
static hal_storage_device_t devices[HAL_STORAGE_MAX_DEVICES];
static int device_count = 0;

/* ==========================================
 * INITIALIZATION & REGISTRATION
 * ========================================== */
void hal_storage_init(void) {
    for (int i = 0; i < HAL_STORAGE_MAX_DEVICES; i++) {
        devices[i].active = 0;
        devices[i].name = "None";
        devices[i].sector_size = 0;
        devices[i].read_sectors = 0;
        devices[i].write_sectors = 0;
    }
    device_count = 0;
    gfx_write_string("[HAL] Storage Subsystem initialized.\n");
}

int hal_storage_register(const char *name, uint32_t sector_size,
                         int (*read)(uint32_t, uint32_t, void*),
                         int (*write)(uint32_t, uint32_t, const void*)) {
    if (device_count >= HAL_STORAGE_MAX_DEVICES) return -1;
    
    int id = device_count;
    devices[id].active = 1;
    devices[id].name = name;
    devices[id].sector_size = sector_size;
    devices[id].read_sectors = read;
    devices[id].write_sectors = write;
    
    device_count++;
    
    /* Telemetry */
    gfx_write_string("[HAL] Registered Block Device: ");
    gfx_write_string(name);
    gfx_write_string("\n");
    
    return id;
}

/* ==========================================
 * I/O ROUTING
 * ========================================== */
int hal_storage_read(int dev_id, uint32_t lba, uint32_t count, void *buffer) {
    if (dev_id < 0 || dev_id >= HAL_STORAGE_MAX_DEVICES) return -1;
    if (!devices[dev_id].active || !devices[dev_id].read_sectors) return -1;
    
    return devices[dev_id].read_sectors(lba, count, buffer);
}

int hal_storage_write(int dev_id, uint32_t lba, uint32_t count, const void *buffer) {
    if (dev_id < 0 || dev_id >= HAL_STORAGE_MAX_DEVICES) return -1;
    if (!devices[dev_id].active || !devices[dev_id].write_sectors) return -1;
    
    /* CD-ROMs are read-only. The HAL enforces this at the hardware boundary. */
    if (dev_id == HAL_DEV_CDROM) return -1; 
    
    return devices[dev_id].write_sectors(lba, count, buffer);
}

/* ==========================================
 * TELEMETRY
 * ========================================== */
uint32_t hal_storage_get_sector_size(int dev_id) {
    if (dev_id < 0 || dev_id >= HAL_STORAGE_MAX_DEVICES || !devices[dev_id].active) return 0;
    return devices[dev_id].sector_size;
}

const char* hal_storage_get_name(int dev_id) {
    if (dev_id < 0 || dev_id >= HAL_STORAGE_MAX_DEVICES || !devices[dev_id].active) return "Unknown";
    return devices[dev_id].name;
}

int hal_storage_is_active(int dev_id) {
    if (dev_id < 0 || dev_id >= HAL_STORAGE_MAX_DEVICES) return 0;
    return devices[dev_id].active;
}