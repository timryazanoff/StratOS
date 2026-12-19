#include <fs/iso9660.h>
#include <hal/storage.h>
#include <graphics/gfx_text.h>

#define ISO9660_SECTOR_SIZE 2048
#define ISO9660_PVD_LBA     16

static int iso9660_initialized = 0;
static uint32_t root_dir_lba = 0;
static uint32_t root_dir_size = 0;
static uint8_t iso_sector_buf[ISO9660_SECTOR_SIZE];

static int read_iso_sector(uint32_t lba, void *buf) {
    return hal_storage_read(HAL_DEV_CDROM, lba, 1, buf);
}

int iso9660_init(void) {
    uint8_t pvd[ISO9660_SECTOR_SIZE];
    if (read_iso_sector(ISO9660_PVD_LBA, pvd) != 0) return -1;
    
    /* Validate "CD001" signature */
    if (pvd[0] != 1 || pvd[1] != 'C' || pvd[2] != 'D' || pvd[3] != '0' || pvd[4] != '0' || pvd[5] != '1') {
        return -1;
    }
    
    /* Root directory record starts at offset 156 */
    uint8_t *root_rec = &pvd[156];
    root_dir_lba = *(uint32_t *)&root_rec[2];
    root_dir_size = *(uint32_t *)&root_rec[10];
    
    iso9660_initialized = 1;
    gfx_write_string("[VFS] ISO9660 Filesystem mounted.\n");
    return 0;
}

static int find_file(const char *name, uint32_t *out_lba, uint32_t *out_size) {
    if (!iso9660_initialized) return -1;
    
    uint32_t bytes_read = 0;
    uint32_t current_lba = root_dir_lba;
    
    while (bytes_read < root_dir_size) {
        if (read_iso_sector(current_lba, iso_sector_buf) != 0) return -1;
        
        uint32_t offset = 0;
        while (offset < ISO9660_SECTOR_SIZE && bytes_read < root_dir_size) {
            uint8_t rec_len = iso_sector_buf[offset];
            if (rec_len == 0) break; 
            
            uint32_t lba = *(uint32_t *)&iso_sector_buf[offset + 2];
            uint32_t size = *(uint32_t *)&iso_sector_buf[offset + 10];
            uint8_t name_len = iso_sector_buf[offset + 32];
            char *file_name = (char *)&iso_sector_buf[offset + 33];
            
            /* Simple case-insensitive prefix match (ignores ";1" version suffix) */
            int match = 1;
            for (int i = 0; i < name_len && name[i]; i++) {
                char c1 = file_name[i];
                char c2 = name[i];
                if (c1 >= 'a' && c1 <= 'z') c1 -= 32;
                if (c2 >= 'a' && c2 <= 'z') c2 -= 32;
                if (c1 != c2) { match = 0; break; }
            }
            
            if (match) {
                *out_lba = lba;
                *out_size = size;
                return 0;
            }
            offset += rec_len;
            bytes_read += rec_len;
        }
        current_lba++;
    }
    return -1;
}

int iso9660_read_file(const char *path, void *buffer, uint32_t max_len) {
    uint32_t lba, size;
    const char *name = path;
    if (name[0] == '/') name++;
    
    if (find_file(name, &lba, &size) != 0) return -1;
    
    uint32_t to_read = (size < max_len) ? size : max_len;
    uint32_t sectors = (to_read + ISO9660_SECTOR_SIZE - 1) / ISO9660_SECTOR_SIZE;
    
    if (hal_storage_read(HAL_DEV_CDROM, lba, sectors, buffer) != 0) return -1;
    
    return to_read;
}