#include <hal/storage.h>
#include <graphics/gfx_text.h>
#include <types.h>

/* ==========================================
 * IDE / ATAPI PORT DEFINITIONS
 * ========================================== */
#define ATAPI_PRIMARY_BASE   0x1F0
#define ATAPI_SECONDARY_BASE 0x170

#define ATA_REG_DATA       0x00
#define ATA_REG_ERROR      0x01
#define ATA_REG_FEATURES   0x01
#define ATA_REG_SECCOUNT   0x02
#define ATA_REG_LBA0       0x03
#define ATA_REG_LBA1       0x04 /* LBA Mid */
#define ATA_REG_LBA2       0x05 /* LBA High */
#define ATA_REG_HDDEVSEL   0x06
#define ATA_REG_STATUS     0x07
#define ATA_REG_COMMAND    0x07

#define ATA_CMD_PACKET     0xA0
#define ATA_CMD_IDENTIFY_PACKET 0xA1

#define ATA_SR_BSY  0x80
#define ATA_SR_DRQ  0x08
#define ATA_SR_ERR  0x01

static uint16_t atapi_base = 0;
static uint8_t atapi_drive_sel = 0xA0; /* Stores 0xA0 (Master) or 0xB0 (Slave) */
static int atapi_present = 0;

/* ==========================================
 * PORT I/O PRIMITIVES
 * ========================================== */
static inline uint8_t inb(uint16_t port) {
    uint8_t val; __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port)); return val;
}
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint16_t inw(uint16_t port) {
    uint16_t val; __asm__ volatile("inw %1, %0" : "=a"(val) : "Nd"(port)); return val;
}
static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port));
}
static inline void io_wait() { inb(0x80); }

/* ==========================================
 * BUS TIMING & HANDSHAKES
 * ========================================== */
static int atapi_wait_ready() {
    int timeout = 100000;
    while (timeout--) {
        uint8_t status = inb(atapi_base + ATA_REG_STATUS);
        if (!(status & ATA_SR_BSY)) return status;
        io_wait();
    }
    return -1;
}

static int atapi_wait_drq() {
    int timeout = 100000;
    while (timeout--) {
        uint8_t status = inb(atapi_base + ATA_REG_STATUS);
        if (status & ATA_SR_ERR) return -1;
        if (status & ATA_SR_DRQ) return 0;
        if (!(status & ATA_SR_BSY)) return -1;
        io_wait();
    }
    return -1;
}

/* ==========================================
 * ROBUST PROBE (Checks Master & Slave)
 * ========================================== */
static int atapi_probe_drive(uint16_t base, uint8_t drive) {
    atapi_base = base;
    
    /* Select Drive (0xA0 = Master, 0xB0 = Slave) */
    outb(atapi_base + ATA_REG_HDDEVSEL, drive);
    io_wait(); io_wait(); io_wait(); io_wait(); /* Critical delay for drive switching */
    
    outb(atapi_base + ATA_REG_LBA1, 0);
    outb(atapi_base + ATA_REG_LBA2, 0);
    outb(atapi_base + ATA_REG_COMMAND, ATA_CMD_IDENTIFY_PACKET);
    io_wait();
    
    uint8_t status = inb(atapi_base + ATA_REG_STATUS);
    /* 0x00 = No device, 0xFF = Floating bus (empty channel) */
    if (status == 0 || status == 0xFF) return -1; 
    
    /* Wait for BSY to clear */
    int timeout = 100000;
    while ((status & ATA_SR_BSY) && timeout--) {
        status = inb(atapi_base + ATA_REG_STATUS);
        io_wait();
    }
    if (timeout <= 0) return -1;
    
    /* Verify ATAPI Signature (0x14 / 0xEB) */
    uint8_t lba1 = inb(atapi_base + ATA_REG_LBA1);
    uint8_t lba2 = inb(atapi_base + ATA_REG_LBA2);
    
    if (lba1 != 0x14 || lba2 != 0xEB) {
        return -1; /* Not an ATAPI device (likely an ATA Hard Drive) */
    }
    
    /* Wait for DRQ */
    timeout = 100000;
    while (!(status & ATA_SR_DRQ) && !(status & ATA_SR_ERR) && timeout--) {
        status = inb(atapi_base + ATA_REG_STATUS);
        io_wait();
    }
    
    if (status & ATA_SR_ERR) return -1;
    if (!(status & ATA_SR_DRQ)) return -1;
    
    /* Clear the 256-word identify buffer */
    for (int i = 0; i < 256; i++) inw(atapi_base + ATA_REG_DATA);
    
    /* SUCCESS: Save the drive selector for future reads! */
    atapi_drive_sel = drive;
    return 0;
}

int atapi_init(void) {
    /* Sweep all 4 IDE slots: Sec Master, Sec Slave, Pri Master, Pri Slave */
    uint16_t buses[] = { ATAPI_SECONDARY_BASE, ATAPI_PRIMARY_BASE };
    uint8_t drives[] = { 0xA0, 0xB0 };
    
    for (int b = 0; b < 2; b++) {
        for (int d = 0; d < 2; d++) {
            if (atapi_probe_drive(buses[b], drives[d]) == 0) {
                atapi_present = 1;
                gfx_write_string("[HAL] ATAPI CD-ROM detected.\n");
                return 0;
            }
        }
    }
    return -1;
}

/* ==========================================
 * SCSI PACKET READ (HAL COMPLIANT)
 * ========================================== */
int atapi_read_sectors(uint32_t lba, uint32_t count, void *buffer) {
    if (!atapi_present) return -1;
    
    uint8_t packet[12];
    packet[0]  = 0x28; /* SCSI READ (10) */
    packet[1]  = 0;
    packet[2]  = (lba >> 24) & 0xFF;
    packet[3]  = (lba >> 16) & 0xFF;
    packet[4]  = (lba >> 8) & 0xFF;
    packet[5]  = lba & 0xFF;
    packet[6]  = 0;
    packet[7]  = (count >> 8) & 0xFF;
    packet[8]  = count & 0xFF;
    packet[9]  = 0;
    packet[10] = 0;
    packet[11] = 0;
    
    /* CRITICAL FIX: Use the detected drive selector, not hardcoded 0xA0 */
    outb(atapi_base + ATA_REG_HDDEVSEL, atapi_drive_sel);
    io_wait(); io_wait(); io_wait(); io_wait();
    
    outb(atapi_base + ATA_REG_FEATURES, 0);
    outb(atapi_base + ATA_REG_LBA1, 0x08); /* 2048 bytes low */
    outb(atapi_base + ATA_REG_LBA2, 0x08); /* 2048 bytes high */
    outb(atapi_base + ATA_REG_COMMAND, ATA_CMD_PACKET);
    
    if (atapi_wait_ready() == -1) return -1;
    if (atapi_wait_drq() != 0) return -1;
    
    /* Send the 12-byte packet (6 words) */
    uint16_t *pkt = (uint16_t *)packet;
    for (int i = 0; i < 6; i++) outw(atapi_base + ATA_REG_DATA, pkt[i]);
    
    uint16_t *buf = (uint16_t *)buffer;
    uint32_t words_read = 0;
    
    /* Read the 2048-byte sectors */
    for (uint32_t i = 0; i < count; i++) {
        if (atapi_wait_drq() != 0) return -1;
        for (int j = 0; j < 1024; j++) {
            buf[words_read++] = inw(atapi_base + ATA_REG_DATA);
        }
    }
    
    atapi_wait_ready();
    return 0;
}

void atapi_register(void) {
    if (atapi_init() == 0) {
        /* Register with the Storage HAL as Device 1 (CD-ROM) */
        hal_storage_register("ATAPI CD-ROM", 2048, atapi_read_sectors, 0);
    }
}