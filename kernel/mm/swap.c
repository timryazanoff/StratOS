#include <types.h>
#include <arch/x86/io.h>
#include <mm/swap.h>
#include <mm/pmm.h>
#include <drivers/ata.h>
#include <drivers/serial.h>

/* ==========================================
 * RAW SWAP GEOMETRY
 * 4MB reserved at the end of the 68MB HDD.
 * Start LBA = 131072 (Total) - 8192 (Swap) = 122880
 * ========================================== */
#define SWAP_START_LBA   122880
#define SWAP_SLOT_SECS   8      /* 4KB = 8 sectors of 512 bytes */
#define SWAP_MAX_SLOTS   1024   /* 4MB total swap space */

static uint8_t swap_bitmap[SWAP_MAX_SLOTS / 8];
static uint32_t swap_stats_hits = 0;
static uint32_t swap_stats_faults = 0;

void swap_init(void) {
    for (int i = 0; i < sizeof(swap_bitmap); i++) swap_bitmap[i] = 0;
    serial_printf("[SWAP] Raw Swap Engine online. %d slots available at LBA %d.\n", SWAP_MAX_SLOTS, SWAP_START_LBA);
}

int swap_alloc_slot(void) {
    for (int i = 0; i < SWAP_MAX_SLOTS; i++) {
        if (!(swap_bitmap[i / 8] & (1 << (i % 8)))) {
            swap_bitmap[i / 8] |= (1 << (i % 8));
            return i;
        }
    }
    return -1; /* Swap full! */
}

void swap_free_slot(int slot) {
    if (slot >= 0 && slot < SWAP_MAX_SLOTS) {
        swap_bitmap[slot / 8] &= ~(1 << (slot % 8));
    }
}

void swap_write_page(int slot, void *phys_addr) {
    uint32_t lba = SWAP_START_LBA + (slot * SWAP_SLOT_SECS);
    ata_write_sectors(lba, SWAP_SLOT_SECS, phys_addr);
    swap_stats_faults++;
}

void swap_read_page(int slot, void *phys_addr) {
    uint32_t lba = SWAP_START_LBA + (slot * SWAP_SLOT_SECS);
    uint16_t *buf = (uint16_t *)phys_addr;
    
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
    outb(IO_BASE + 2, SWAP_SLOT_SECS);
    outb(IO_BASE + 3, (uint8_t)lba);
    outb(IO_BASE + 4, (uint8_t)(lba >> 8));
    outb(IO_BASE + 5, (uint8_t)(lba >> 16));
    outb(IO_BASE + 6, 0xE0 | ((lba >> 24) & 0x0F)); /* LBA mode, Master */
    
    /* 3. Send Read Command (0x20) */
    outb(IO_BASE + 7, 0x20);
    
    /* 4. POLLING READ: Wait for DRQ and pull data directly from the silicon */
    for (i = 0; i < SWAP_SLOT_SECS; i++) {
        timeout = 1000000;
        while (timeout--) {
            status = inb(IO_BASE + 7);
            if (status & SR_ERR) return; /* Disk error, abort */
            if (status & SR_DRQ) break;  /* Data is ready! */
        }
        if (timeout <= 0) return; /* Timeout, abort */
        
        /* Read 256 words (512 bytes) */
        for (j = 0; j < 256; j++) {
            buf[i * 256 + j] = inw(IO_BASE + 0);
        }
    }
    
    swap_stats_hits++;
}

void swap_get_stats(uint32_t *hits, uint32_t *faults) {
    *hits = swap_stats_hits;
    *faults = swap_stats_faults;
}