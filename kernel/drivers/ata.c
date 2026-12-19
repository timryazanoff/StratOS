#include <drivers/ata.h>
#include <arch/x86/io.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

/* Primary ATA bus I/O ports */
#define ATA_PRIMARY_DATA        0x1F0
#define ATA_PRIMARY_ERROR       0x1F1
#define ATA_PRIMARY_SECT_COUNT  0x1F2
#define ATA_PRIMARY_LBA_LOW     0x1F3
#define ATA_PRIMARY_LBA_MID     0x1F4
#define ATA_PRIMARY_LBA_HIGH    0x1F5
#define ATA_PRIMARY_DRIVE_HEAD  0x1F6
#define ATA_PRIMARY_STATUS      0x1F7
#define ATA_PRIMARY_COMMAND     0x1F7

/* ATA commands */
#define ATA_CMD_READ_SECTORS    0x20
#define ATA_CMD_IDENTIFY        0xEC

/* Status register bits */
#define ATA_SR_BSY   0x80  /* Busy */
#define ATA_SR_DRDY  0x40  /* Drive ready */
#define ATA_SR_DRQ   0x08  /* Data request ready */
#define ATA_SR_ERR   0x01  /* Error */

static void ata_delay(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        inb(ATA_PRIMARY_STATUS);
    }
}

static void ata_wait_ready(void)
{
    while (inb(ATA_PRIMARY_STATUS) & ATA_SR_BSY) {
        /* Spin */
    }
}

static void ata_wait_drq(void)
{
    while (1) {
        uint8_t status = inb(ATA_PRIMARY_STATUS);
        if (status & ATA_SR_ERR) {
            return;  /* Error occurred */
        }
        if (!(status & ATA_SR_BSY) && (status & ATA_SR_DRQ)) {
            return;  /* Ready */
        }
    }
}

int ata_init(void)
{
    uint8_t status;

    /* Check if the drive exists by reading status */
    status = inb(ATA_PRIMARY_STATUS);
    if (status == 0xFF) {
        return -1;  /* No drive present */
    }

    return 0;
}

int ata_read_sectors(uint32_t lba, uint32_t count, void *buffer)
{
    uint16_t *buf = (uint16_t *)buffer;
    uint32_t i, j;

    ata_wait_ready();

    /* Set sector count */
    outb(ATA_PRIMARY_SECT_COUNT, (uint8_t)count);

    /* Set LBA (bits 0-23) */
    outb(ATA_PRIMARY_LBA_LOW, (uint8_t)(lba & 0xFF));
    outb(ATA_PRIMARY_LBA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(ATA_PRIMARY_LBA_HIGH, (uint8_t)((lba >> 16) & 0xFF));

    /* Set drive select + LBA bits 24-27 */
    /* 0xE0 = LBA mode, master drive */
    outb(ATA_PRIMARY_DRIVE_HEAD, 0xE0 | ((lba >> 24) & 0x0F));

    ata_delay();

    /* Send READ SECTORS command */
    outb(ATA_PRIMARY_COMMAND, ATA_CMD_READ_SECTORS);

    /* Read each sector */
    for (i = 0; i < count; i++) {
        ata_wait_drq();

        /* Check for error */
        if (inb(ATA_PRIMARY_STATUS) & ATA_SR_ERR) {
            return -1;
        }

        /* Read 256 words (512 bytes) */
        for (j = 0; j < 256; j++) {
            buf[i * 256 + j] = inw(ATA_PRIMARY_DATA);
        }
    }

    return 0;
}

/* ==========================================
 * ATA PIO WRITE ENGINE (BULLETPROOF)
 * Bypasses header naming collisions by using 
 * raw hex I/O ports for the Primary ATA bus.
 * ========================================== */
int ata_write_sectors(uint32_t lba, uint32_t count, const void *buffer) {
    const uint16_t *buf = (const uint16_t *)buffer;
    
    /* Raw Port & Status Definitions (Base 0x1F0) */
    uint16_t IO_BASE = 0x1F0;
    uint8_t SR_BSY = 0x80;
    uint8_t SR_DRQ = 0x08;
    uint8_t SR_ERR = 0x01;
    uint32_t i;
    int j, timeout;
    uint8_t status;
    
    /* 1. Wait for BSY to clear */
    while (inb(IO_BASE + 7) & SR_BSY);
    
    /* 2. Setup LBA and Sector Count */
    outb(IO_BASE + 2, count);
    outb(IO_BASE + 3, (uint8_t)lba);
    outb(IO_BASE + 4, (uint8_t)(lba >> 8));
    outb(IO_BASE + 5, (uint8_t)(lba >> 16));
    outb(IO_BASE + 6, 0xE0 | ((lba >> 24) & 0x0F)); /* LBA mode, Master */
    
    /* 3. Send Write Command (0x30) */
    outb(IO_BASE + 7, 0x30);
    
    /* 4. Write the data sector by sector */
    for (i = 0; i < count; i++) {
        /* Wait for DRQ (Data Request) */
        timeout = 100000;
        while (timeout--) {
            status = inb(IO_BASE + 7);
            if (status & SR_ERR) return -1;
            if (status & SR_DRQ) break;
        }
        if (timeout <= 0) return -1;
        
        /* Write 256 words (512 bytes) */
        for (j = 0; j < 256; j++) {
            outw(IO_BASE + 0, buf[i * 256 + j]);
        }
    }
    
    /* 5. Flush the drive cache to ensure data hits the platter */
    outb(IO_BASE + 7, 0xE7); 
    while (inb(IO_BASE + 7) & SR_BSY);
    
    return 0;
}