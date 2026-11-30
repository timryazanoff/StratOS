#ifndef RIGA_FAT32_H
#define RIGA_FAT32_H

#include <types.h>

/* FAT32 Boot Sector Structure */
typedef struct {
    uint8_t  jmp_boot[3];
    uint8_t  oem_name[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  num_fats;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint8_t  media_type;
    uint16_t fat_size_16;
    uint16_t sectors_per_track;
    uint16_t num_heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;
    uint32_t fat_size_32;
    uint16_t ext_flags;
    uint16_t fs_version;
    uint32_t root_cluster;
    uint16_t fs_info;
    uint16_t backup_boot;
    uint8_t  reserved[12];
    uint8_t  drive_number;
    uint8_t  reserved1;
    uint8_t  boot_sig;
    uint32_t volume_id;
    uint8_t  volume_label[11];
    uint8_t  fs_type[8];
} __attribute__((packed)) fat32_boot_sector_t;

/* FAT32 Directory Entry */
typedef struct {
    uint8_t  name[11];
    uint8_t  attr;
    uint8_t  reserved;
    uint8_t  create_time_tenths;
    uint16_t create_time;
    uint16_t create_date;
    uint16_t access_date;
    uint16_t cluster_high;
    uint16_t write_time;
    uint16_t write_date;
    uint16_t cluster_low;
    uint32_t file_size;
} __attribute__((packed)) fat32_dir_entry_t;

/* File handle */
typedef struct {
    uint32_t start_cluster;
    uint32_t current_cluster;
    uint32_t current_offset;
    uint32_t file_size;
} fat32_file_t;

int fat32_init(void);
int fat32_open_file(const char *path, fat32_file_t *file);
int fat32_read_file(fat32_file_t *file, void *buffer, uint32_t size);
void fat32_close_file(fat32_file_t *file);

int fat32_list_directory(void);

#endif /* RIGA_FAT32_H */