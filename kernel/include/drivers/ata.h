#ifndef RIGA_ATA_H
#define RIGA_ATA_H

#include <types.h>

#define ATA_SECTOR_SIZE 512

int ata_init(void);
int ata_read_sectors(uint32_t lba, uint32_t count, void *buffer);
int ata_write_sectors(uint32_t lba, uint32_t count, const void *buffer);

#endif /* RIGA_ATA_H */