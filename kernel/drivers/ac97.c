#include <drivers/ac97.h>
#include <drivers/pci.h>
#include <graphics/gfx_text.h>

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
static inline uint32_t inl(uint16_t port) {
    uint32_t val; __asm__ volatile("inl %1, %0" : "=a"(val) : "Nd"(port)); return val;
}
static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}

/* ==========================================
 * AC'97 STATE & DMA BUFFERS
 * ========================================== */
static uint16_t mixer_base = 0;
static uint16_t bm_base = 0;
static int ac97_initialized = 0;

/* 16KB DMA Buffer (Must be physically contiguous and page-aligned) */
#define AC97_BUF_SIZE 16384
static uint8_t ac97_dma_buf[AC97_BUF_SIZE] __attribute__((aligned(4096)));

/* Buffer Descriptor List (BDL) 
 * AC'97 strictly requires the BDL to be aligned to a 16-byte boundary. */
typedef struct {
    uint32_t address;
    uint16_t length;  /* Length in 16-bit stereo frames */
    uint16_t control;
} __attribute__((packed)) ac97_bdl_entry_t;

static ac97_bdl_entry_t ac97_bdl[2] __attribute__((aligned(16)));

static void ac97_delay(uint32_t ms) {
    volatile uint32_t i;
    for (i = 0; i < ms * 100000; i++) { __asm__ volatile("nop"); }
}

/* ==========================================
 * INITIALIZATION & PCI DISCOVERY
 * ========================================== */
int ac97_init(void) {
    /* Look for Multimedia Audio Controller (Class 0x04, Subclass 0x01) */
    const pci_device_t *dev = pci_find_device(0x04, 0x01);
    if (!dev) return -1;

    /* Read Base Address Registers (BARs) */
    uint32_t bar0 = pci_read_config(dev->bus, dev->device, dev->function, 0x10);
    uint32_t bar1 = pci_read_config(dev->bus, dev->device, dev->function, 0x14);

    /* Mask out the I/O space flags (lower 2 bits) */
    mixer_base = (uint16_t)(bar0 & 0xFFFC);
    bm_base = (uint16_t)(bar1 & 0xFFFC);

    if (mixer_base == 0 || bm_base == 0) return -1;

    /* ==========================================
     * DRAGON SLAYER: UNLOCK PCI BUS MASTERING
     * ========================================== */
    /* Read PCI Command Register (Offset 0x04) */
    uint32_t cmd = pci_read_config(dev->bus, dev->device, dev->function, 0x04);
    
    /* Set Bit 0 (I/O Space Enable) and Bit 2 (Bus Master Enable) */
    cmd |= 0x05; 
    
    /* Write back. The DMA cage is now open. */
    pci_write_config(dev->bus, dev->device, dev->function, 0x04, cmd);

    /* 1. Cold Reset the Bus Master (Global Control Register at bm_base + 0x2C) */
    outb(bm_base + 0x2C, 0x00);
    ac97_delay(10);
    outb(bm_base + 0x2C, 0x01);
    ac97_delay(10);

    /* 2. Reset the AC'97 Codec via Mixer */
    outw(mixer_base + 0x00, 0x00);
    ac97_delay(50);

    /* 3. Unmute Master (0x02) and PCM Out (0x18) Volumes */
    outw(mixer_base + 0x02, 0x0000);
    outw(mixer_base + 0x18, 0x0000);

    /* 4. Enable Variable Rate Audio (VRA) */
    uint16_t ext_status = inw(mixer_base + 0x2A);
    outw(mixer_base + 0x2A, ext_status | 0x01);
    ac97_delay(10);

    /* 5. Set default sample rate to 48kHz (Standard AC'97 native rate) */
    outw(mixer_base + 0x2C, 48000);

    ac97_initialized = 1;
    gfx_write_string("AC97: PCI Audio Initialized & Bus Master Unlocked.\n");
    return 0;
}

/* ==========================================
 * PLAYBACK ENGINE (Bus Master DMA)
 * ========================================== */
void ac97_play_pcm(const int16_t *buffer, uint32_t frames, uint32_t sample_rate) {
    if (!ac97_initialized) return;

    /* Stop any current playback (PCM Out Control Register at bm_base + 0x1B) */
    outb(bm_base + 0x1B, 0x00);
    ac97_delay(1);

    /* Update Sample Rate */
    outw(mixer_base + 0x2C, (uint16_t)sample_rate);

    /* Calculate bytes to copy (16-bit Stereo = 4 bytes per frame) */
    uint32_t bytes_to_copy = frames * 4;
    if (bytes_to_copy > AC97_BUF_SIZE) {
        bytes_to_copy = AC97_BUF_SIZE;
        frames = AC97_BUF_SIZE / 4;
    }

    /* Copy PCM data to the contiguous DMA buffer */
    for (uint32_t i = 0; i < bytes_to_copy; i++) {
        ac97_dma_buf[i] = ((uint8_t*)buffer)[i];
    }

    /* Setup the Buffer Descriptor List (BDL) */
    /* Note: This assumes a 1:1 Virtual-to-Physical memory mapping. 
       If you implement a Higher-Half Kernel later, you will need a 
       virt_to_phys() macro here. */
    ac97_bdl[0].address = (uint32_t)ac97_dma_buf; 
    ac97_bdl[0].length = (uint16_t)frames;
    ac97_bdl[0].control = 0x0000; 

    /* Program the Bus Master PCM Out Registers */
    outl(bm_base + 0x10, (uint32_t)ac97_bdl); /* 0x10: BDL Base Address */
    outb(bm_base + 0x14, 0);                  /* 0x14: Current Index Value (CIV) */
    outb(bm_base + 0x15, 0);                  /* 0x15: Last Valid Index (LVI) */

    /* Clear Status Bits (Write 1 to clear) */
    outw(bm_base + 0x16, 0x001E);

    /* Start DMA (Control Register at 0x1B, Bit 0 = Run/Pause) */
    outb(bm_base + 0x1B, 0x01);
}

void ac97_stop(void) {
    if (!ac97_initialized) return;
    outb(bm_base + 0x1B, 0x00);
    outw(bm_base + 0x16, 0x001E);
}

void ac97_tick(void) {
    /* Reserved for future IRQ/Buffer chaining logic */
}

/* ==========================================
 * BOOT CHIME (Freestanding Triangle Wave)
 * ========================================== */
void ac97_play_boot_chime(void) {
    /* 0.1 seconds of 48kHz Stereo Audio (4800 frames = 9600 int16_t elements) */
    static int16_t chime_buf[9600];
    for (int i = 0; i < 4800; i++) {
        /* Generate a C-Major chord approximation using triangle waves */
        int t1 = i % 109; /* ~440Hz (A4) */
        int wave1 = (t1 < 54) ? (t1 * 180) - 4800 : (109 - t1) * 180 - 4800;
        
        int t2 = i % 86;  /* ~550Hz (C#5) */
        int wave2 = (t2 < 43) ? (t2 * 220) - 4800 : (86 - t2) * 220 - 4800;
        
        int t3 = i % 73;  /* ~650Hz (E5) */
        int wave3 = (t3 < 36) ? (t3 * 260) - 4800 : (73 - t3) * 260 - 4800;
        
        int16_t sample = (int16_t)((wave1 + wave2 + wave3) / 3);
        
        /* Duplicate to Left and Right channels (Stereo) */
        chime_buf[i * 2] = sample;
        chime_buf[i * 2 + 1] = sample;
    }
    ac97_play_pcm(chime_buf, 4800, 48000);
}

void ac97_set_master_volume(uint8_t percent) {
    if (!ac97_initialized) return;
    /* AC97 Register 0x02: 0x00 = Max, 0x3F = Min */
    uint16_t atten = ((100 - percent) * 0x3F) / 100;
    uint16_t val = (atten << 8) | atten; /* Duplicate to L/R */
    outw(mixer_base + 0x02, val);
}