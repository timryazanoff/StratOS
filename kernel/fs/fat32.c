#include "../lib/string.h"
#include <fs/fat32.h>
#include <drivers/ata.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>
#include <mm/heap.h>

static fat32_boot_sector_t boot_sector;
static uint32_t fat_start_sector;
static uint32_t data_start_sector;
static uint32_t sectors_per_cluster;
static uint32_t bytes_per_cluster;
static uint32_t root_cluster;
static void *sector_buffer = 0;

/* The global offset that tells the driver where the FAT32 partition actually begins */
static uint32_t g_partition_offset = 0;

static int find_fat32_partition(void) {
    uint8_t mbr[512];
    
    /* 1. Read the very first sector of the raw drive (Physical LBA 0) */
    if (ata_read_sectors(0, 1, mbr) != 0) return -1;
    
    /* 2. Check for the MBR Magic Signature (0xAA55 at bytes 510-511) */
    if (mbr[510] != 0x55 || mbr[511] != 0xAA) {
        g_partition_offset = 0; /* No MBR found. Assume Superfloppy layout. */
        return 0;
    }
    
    /* 3. Scan the 4 Partition Entries (Starting at byte offset 446) */
    for (int i = 0; i < 4; i++) {
        uint8_t *entry = &mbr[446 + (i * 16)];
        uint8_t status = entry[0];
        uint8_t type   = entry[4];
        
        /* Look for the Active/Bootable flag (0x80) OR standard FAT32 types (0x0B, 0x0C) */
        if (status == 0x80 || type == 0x0B || type == 0x0C) {
            /* Extract the 32-bit Starting LBA (Located at offset 8 in the 16-byte entry) */
            g_partition_offset = *(uint32_t*)&entry[8];
            return 0; /* Success! We found the partition. */
        }
    }
    
    /* 4. Fallback: MBR exists, but no valid FAT32 partition was found. */
    g_partition_offset = 0;
    return 0;
}

static uint32_t cluster_to_sector(uint32_t cluster)
{
    return data_start_sector + (cluster - 2) * sectors_per_cluster;
}

static uint32_t get_next_cluster(uint32_t cluster)
{
    uint32_t fat_offset = cluster * 4;
    uint32_t fat_sector = fat_start_sector + (fat_offset / 512);
    uint32_t ent_offset = fat_offset % 512;
    
    if (!sector_buffer) {
        return 0x0FFFFFFF;
    }
    
    /* OFFSET APPLIED */
    if (ata_read_sectors(fat_sector + g_partition_offset, 1, sector_buffer) != 0) {
        return 0x0FFFFFFF;
    }
    
    return *(uint32_t *)((uint8_t *)sector_buffer + ent_offset) & 0x0FFFFFFF;
}

static int find_file_in_directory(uint32_t cluster, const char *filename, fat32_dir_entry_t *entry)
{
    uint32_t current_cluster = cluster;
    
    if (!sector_buffer) {
        gfx_write_string("ERROR: sector_buffer is NULL!\n");
        return -1;
    }
    
    while (current_cluster < 0x0FFFFFF8) {
        uint32_t sector = cluster_to_sector(current_cluster);
        uint32_t i;
        
        for (i = 0; i < sectors_per_cluster; i++) {
            /* OFFSET APPLIED */
            if (ata_read_sectors(sector + i + g_partition_offset, 1, sector_buffer) != 0) {
                return -1;
            }
            
            fat32_dir_entry_t *entries = (fat32_dir_entry_t *)sector_buffer;
            uint32_t j;
            
            for (j = 0; j < 16; j++) {  /* 512 / 32 = 16 entries per sector */
                if (entries[j].name[0] == 0x00) {
                    return -1; /* End of directory */
                }
                if (entries[j].name[0] == 0xE5) {
                    continue; /* Deleted entry */
                }
                if (entries[j].attr == 0x0F) {
                    continue; /* Long filename entry */
                }
                
                if (memcmp(entries[j].name, filename, 11) == 0) {
                    *entry = entries[j];
                    return 0;
                }
            }
        }
        current_cluster = get_next_cluster(current_cluster);
    }
    return -1;
}

int fat32_init(void)
{
    sector_buffer = kmalloc(512);
    if (!sector_buffer) {
        gfx_write_string("ERROR: Failed to allocate sector buffer!\n");
        return -1;
    }
    
    /* Awaken the MBR Parser to find the true start of the filesystem */
    find_fat32_partition();
    
    /* OFFSET APPLIED: Read the BPB from the TRUE start of the partition! */
    if (ata_read_sectors(0 + g_partition_offset, 1, sector_buffer) != 0) {
        return -1;
    }
    
    /* SAFE COPY: Only copy the 512 bytes that actually exist in the sector buffer */
    {
        uint8_t *dst = (uint8_t *)&boot_sector;
        const uint8_t *src = (const uint8_t *)sector_buffer;
        uint32_t copy_size = sizeof(fat32_boot_sector_t);
        uint32_t i;
        if (copy_size > 512) copy_size = 512; /* Prevent buffer over-read! */
        for (i = 0; i < copy_size; i++) {
            dst[i] = src[i];
        }
    }
    
    if (boot_sector.fat_size_16 != 0 || boot_sector.fat_size_32 == 0) {
        return -1;
    }
    
    fat_start_sector = boot_sector.reserved_sectors;
    uint32_t fat_size = boot_sector.fat_size_32 * boot_sector.num_fats;
    uint32_t root_dir_start = fat_start_sector + fat_size;
    data_start_sector = root_dir_start;
    sectors_per_cluster = boot_sector.sectors_per_cluster;
    bytes_per_cluster = sectors_per_cluster * boot_sector.bytes_per_sector;
    root_cluster = boot_sector.root_cluster;
    
    return 0;
}

int fat32_open_file(const char *path, fat32_file_t *file)
{
    char filename[12];
    int i;
    
    for (i = 0; i < 8 && path[i] && path[i] != '.'; i++) {
        char c = path[i];
        if (c >= 'a' && c <= 'z') {
            c = c - 'a' + 'A';
        }
        filename[i] = c;
    }
    while (i < 8) {
        filename[i++] = ' ';
    }
    
    const char *ext = 0;
    for (i = 0; path[i]; i++) {
        if (path[i] == '.') {
            ext = &path[i + 1];
            break;
        }
    }
    
    if (ext) {
        for (i = 0; i < 3 && ext[i]; i++) {
            char c = ext[i];
            if (c >= 'a' && c <= 'z') {
                c = c - 'a' + 'A';
            }
            filename[8 + i] = c;
        }
        while (i < 3) {
            filename[8 + i++] = ' ';
        }
    } else {
        filename[8] = ' ';
        filename[9] = ' ';
        filename[10] = ' ';
    }
    filename[11] = 0;
    
    gfx_write_string("Looking for: ");
    for (i = 0; i < 11; i++) {
        gfx_putchar(filename[i]);
    }
    gfx_write_string("\n");
    
    fat32_dir_entry_t entry;
    if (find_file_in_directory(root_cluster, filename, &entry) != 0) {
        return -1;
    }
    
    file->start_cluster = ((uint32_t)entry.cluster_high << 16) | entry.cluster_low;
    file->current_cluster = file->start_cluster;
    file->current_offset = 0;
    file->file_size = entry.file_size;
    
    return 0;
}

int fat32_read_file(fat32_file_t *file, void *buffer, uint32_t size)
{
    uint32_t bytes_read = 0;
    uint8_t *buf = (uint8_t *)buffer;
    
    if (!sector_buffer) {
        return -1;
    }
    
    while (bytes_read < size && file->current_offset < file->file_size) {
        uint32_t sector = cluster_to_sector(file->current_cluster);
        uint32_t offset_in_cluster = file->current_offset % bytes_per_cluster;
        uint32_t sector_in_cluster = offset_in_cluster / 512;
        uint32_t offset_in_sector = offset_in_cluster % 512;
        
        /* OFFSET APPLIED */
        if (ata_read_sectors(sector + sector_in_cluster + g_partition_offset, 1, sector_buffer) != 0) {
            return -1;
        }
        
        uint32_t to_copy = 512 - offset_in_sector;
        if (to_copy > size - bytes_read) {
            to_copy = size - bytes_read;
        }
        if (to_copy > file->file_size - file->current_offset) {
            to_copy = file->file_size - file->current_offset;
        }
        
        memcpy(buf + bytes_read, (uint8_t *)sector_buffer + offset_in_sector, to_copy);
        bytes_read += to_copy;
        file->current_offset += to_copy;
        
        if (file->current_offset % bytes_per_cluster == 0) {
            file->current_cluster = get_next_cluster(file->current_cluster);
            if (file->current_cluster >= 0x0FFFFFF8) {
                break;
            }
        }
    }
    return bytes_read;
}

void fat32_close_file(fat32_file_t *file)
{
    (void)file;
}

int fat32_list_directory(void)
{
    uint32_t current_cluster = root_cluster;
    uint32_t entry_count = 0;
    
    if (!sector_buffer) {
        return -1;
    }
    
    while (current_cluster < 0x0FFFFFF8) {
        uint32_t sector = cluster_to_sector(current_cluster);
        uint32_t i;
        
        for (i = 0; i < sectors_per_cluster; i++) {
            /* OFFSET APPLIED */
            if (ata_read_sectors(sector + i + g_partition_offset, 1, sector_buffer) != 0) {
                return -1;
            }
            
            fat32_dir_entry_t *entries = (fat32_dir_entry_t *)sector_buffer;
            uint32_t j;
            
            for (j = 0; j < 16; j++) {
                if (entries[j].name[0] == 0x00) {
                    return entry_count; /* End of directory */
                }
                if (entries[j].name[0] == 0xE5) {
                    continue; /* Deleted entry */
                }
                if (entries[j].attr == 0x0F) {
                    continue; /* Long filename entry */
                }
                if (entries[j].attr & 0x08) {
                    continue; /* Volume label */
                }
                
                /* Display filename */
                int k;
                for (k = 0; k < 8; k++) {
                    if (entries[j].name[k] != ' ') {
                        gfx_putchar(entries[j].name[k]);
                    }
                }
                
                /* Display extension if present */
                if (entries[j].name[8] != ' ') {
                    gfx_putchar('.');
                    for (k = 8; k < 11; k++) {
                        if (entries[j].name[k] != ' ') {
                            gfx_putchar(entries[j].name[k]);
                        }
                    }
                }
                
                /* Display file size */
                gfx_write_string("    ");
                uint32_t size = entries[j].file_size;
                char size_str[12];
                int idx = 0;
                
                if (size == 0) {
                    gfx_putchar('0');
                } else {
                    while (size > 0) {
                        size_str[idx++] = '0' + (size % 10);
                        size /= 10;
                    }
                    while (idx > 0) {
                        gfx_putchar(size_str[--idx]);
                    }
                }
                gfx_write_string(" bytes");
                
                /* Display attributes */
                if (entries[j].attr & 0x10) {
                    gfx_write_string("  <DIR>");
                }
                gfx_write_string("\n");
                entry_count++;
            }
        }
        current_cluster = get_next_cluster(current_cluster);
    }
    return entry_count;
}