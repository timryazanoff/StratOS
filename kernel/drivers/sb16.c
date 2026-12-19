#include "sb16.h"
#include <core/irq.h>
#include <mm/heap.h>
#include <fs/pen.h>
#include <arch/x86/io.h>

#define SB16_BASE 0x220

#define DSP_RESET          (SB16_BASE + 0x6)
#define DSP_READ           (SB16_BASE + 0xA)
#define DSP_WRITE          (SB16_BASE + 0xC)
#define DSP_WRITE_STATUS   (SB16_BASE + 0xC)
#define DSP_READ_STATUS    (SB16_BASE + 0xE)
#define DSP_INT_ACK_8BIT   (SB16_BASE + 0xE)
#define DSP_INT_ACK_16BIT  (SB16_BASE + 0xF)

#define MIXER_REG          (SB16_BASE + 0x4)
#define MIXER_DATA         (SB16_BASE + 0x5)

#define DMA_CH1_MASK       0x0A
#define DMA_CH1_MODE       0x0B
#define DMA_CH1_CLEAR_FF   0x0C
#define DMA_CH1_BASE_ADDR  0x02
#define DMA_CH1_COUNT      0x03
#define DMA_PAGE_CH1       0x83

#define DMA_CH5_MASK       0xD4
#define DMA_CH5_MODE       0xD6
#define DMA_CH5_CLEAR_FF   0xD8
#define DMA_CH5_BASE_ADDR  0xC4
#define DMA_CH5_COUNT      0xC2
#define DMA_PAGE_CH5       0x8B

#define DMA_BUF_SIZE 8192   
#define HALF_BUF_SIZE 4096  
#define WAV_BUF_SIZE 65536  

/* ==========================================
 * POLYPHONIC MIXER STATE (For short SFX)
 * ========================================== */
#define MASTER_RATE 22050
#define MAX_AUDIO_CHANNELS 8

typedef struct {
    int active;
    uint8_t *data;
    uint32_t size;
    uint32_t cursor;
} mixer_channel_t;

static mixer_channel_t channels[MAX_AUDIO_CHANNELS];

#define FREE_QUEUE_SIZE 32
static uint8_t *free_queue[FREE_QUEUE_SIZE];
static volatile int free_queue_head = 0;
static volatile int free_queue_tail = 0;

static void enqueue_free(uint8_t *ptr) {
    int next = (free_queue_tail + 1) % FREE_QUEUE_SIZE;
    if (next != free_queue_head) {
        free_queue[free_queue_tail] = ptr;
        free_queue_tail = next;
    }
}

void sb16_cleanup(void) {
    while (free_queue_head != free_queue_tail) {
        kfree(free_queue[free_queue_head]);
        free_queue_head = (free_queue_head + 1) % FREE_QUEUE_SIZE;
    }
}

/* ==========================================
 * LONG-FORM STREAMING STATE (For long songs)
 * ========================================== */
#define SB16_STREAM_BUF_SIZE 65536 
#define SB16_HALF_BUF_SIZE   32768 
#define MAX_SONG_SIZE        (4 * 1024 * 1024) /* 4MB RAM buffer for songs */

static uint8_t *sb16_stream_buf = 0;
static int sb16_stream_active = 0;
static volatile int sb16_refill_half = -1; 
static uint32_t sb16_file_offset = 0;
static uint32_t sb16_file_size = 0;
static uint8_t *song_ram_buf = 0;

/* ========== GLOBAL STATE & BUFFERS ========== */
uint8_t sb16_dma_buf[DMA_BUF_SIZE] __attribute__((aligned(0x10000)));
int sb16_dma_size = 0;
volatile int sb16_playing = 0;
static int sb16_initialized = 0;
static volatile int active_half = 0;
static uint8_t wav_file_buf[WAV_BUF_SIZE];

/* ========== VISUALIZER API ========== */
uint8_t sb16_get_amplitude(void) {
    uint16_t peak = 0;
    int i, scan_start, scan_end;
    
    if (sb16_stream_active) {
        /* Scanning stream buffer */
        scan_start = (sb16_refill_half == 0) ? SB16_HALF_BUF_SIZE : 0;
        scan_end = scan_start + SB16_HALF_BUF_SIZE;
        for (i = scan_start; i < scan_end; i++) {
            int diff = (int)sb16_stream_buf[i] - 128;
            if (diff < 0) diff = -diff;
            if (diff > peak) peak = diff;
        }
        return (uint8_t)(peak * 2);
    }

    if (!sb16_playing || sb16_dma_size <= 0) return 0;
    scan_start = (active_half == 0) ? 0 : HALF_BUF_SIZE;
    scan_end = scan_start + HALF_BUF_SIZE;
    if (scan_end > sb16_dma_size) scan_end = sb16_dma_size;
    for (i = scan_start; i < scan_end; i++) {
        int diff = (int)sb16_dma_buf[i] - 128;
        if (diff < 0) diff = -diff;
        if (diff > peak) peak = diff;
    }
    return (uint8_t)(peak * 2);
}

static void dsp_write(uint8_t cmd) {
    int t = 100000; while ((inb(DSP_WRITE_STATUS) & 0x80) && --t) io_delay();
    outb(DSP_WRITE, cmd);
}
static uint8_t dsp_read(void) {
    int t = 100000; while (!(inb(DSP_READ_STATUS) & 0x80) && --t) io_delay();
    return inb(DSP_READ);
}
static int dsp_reset(void) {
    int i; uint8_t val, status;
    outb(DSP_RESET, 1); for (i=0;i<1000;i++) io_delay(); outb(DSP_RESET, 0);
    for (i=0;i<100000;i++) {
        status = inb(DSP_READ_STATUS);
        if (status == 0xFF) return -1;
        if (status & 0x80) { val = inb(DSP_READ); if (val == 0xAA) return 0; }
        io_delay();
    }
    return -1;
}
static void mixer_write(uint8_t reg, uint8_t val) { outb(MIXER_REG, reg); outb(MIXER_DATA, val); }

static void setup_dma_8bit(uint32_t phys_addr, uint32_t length) {
    uint32_t count = length - 1;
    outb(DMA_CH1_MASK, 0x05);
    outb(DMA_CH1_CLEAR_FF, 0x00);
    outb(DMA_CH1_MODE, 0x59);
    outb(DMA_CH1_BASE_ADDR, (uint8_t)(phys_addr & 0xFF));
    outb(DMA_CH1_BASE_ADDR, (uint8_t)((phys_addr >> 8) & 0xFF));
    outb(DMA_PAGE_CH1, (uint8_t)((phys_addr >> 16) & 0xFF));
    outb(DMA_CH1_COUNT, (uint8_t)(count & 0xFF));
    outb(DMA_CH1_COUNT, (uint8_t)((count >> 8) & 0xFF));
    outb(DMA_CH1_MASK, 0x01);
}

static void setup_dma_16bit(uint32_t phys_addr, uint32_t length_bytes) {
    uint32_t count = (length_bytes / 2) - 1;
    uint32_t word_addr = phys_addr >> 1;
    outb(DMA_CH5_MASK, 0x05);
    outb(DMA_CH5_CLEAR_FF, 0x00);
    outb(DMA_CH5_MODE, 0x49);
    outb(DMA_CH5_BASE_ADDR, (uint8_t)(word_addr & 0xFF));
    outb(DMA_CH5_BASE_ADDR, (uint8_t)((word_addr >> 8) & 0xFF));
    outb(DMA_PAGE_CH5, (uint8_t)((phys_addr >> 16) & 0xFF));
    outb(DMA_CH5_COUNT, (uint8_t)(count & 0xFF));
    outb(DMA_CH5_COUNT, (uint8_t)((count >> 8) & 0xFF));
    outb(DMA_CH5_MASK, 0x01);
}

/* ==========================================
 * THE DSP MATH & IRQ ROUTING
 * ========================================== */
void sb16_irq_handler(void) {
    /* Acknowledge BOTH 8-bit and 16-bit ports. 
       If a 16-bit single-cycle transfer (like the boot chime) finished, 
       failing to ack the 16-bit port leaves the IRQ line stuck high, 
       which kills all future audio. */
    inb(DSP_INT_ACK_8BIT);
    inb(DSP_INT_ACK_16BIT);
    
    if (sb16_stream_active) {
        /* Streaming Mode: Just flag which half needs refilling */
        static int current_half = 0;
        sb16_refill_half = current_half;
        current_half = 1 - current_half;
    } 
    else if (sb16_playing) {
        /* Polyphonic Mixing Mode: Mix short SFX into DMA buffer */
        uint8_t *target = (active_half == 0) ? sb16_dma_buf : &sb16_dma_buf[HALF_BUF_SIZE];
        for (uint32_t i = 0; i < HALF_BUF_SIZE; i++) {
            int32_t mix = 0;
            int active_count = 0;
            for (int c = 0; c < MAX_AUDIO_CHANNELS; c++) {
                if (channels[c].active) {
                    if (channels[c].cursor < channels[c].size) {
                        mix += (int16_t)channels[c].data[channels[c].cursor] - 128;
                        channels[c].cursor++;
                        active_count++;
                    } else {
                        channels[c].active = 0;
                        if (channels[c].data) {
                            enqueue_free(channels[c].data);
                            channels[c].data = 0;
                        }
                    }
                }
            }
            if (active_count > 0) {
                if (mix > 127) mix = 127;
                if (mix < -128) mix = -128;
                target[i] = (uint8_t)(mix + 128);
            } else {
                target[i] = 128; 
            }
        }
        active_half = !active_half;
    }
    
    outb(0x20, 0x20); /* Send EOI to PIC */
}

/* ========== INITIALIZATION ========== */
int sb16_init(void) {
    uint8_t pic_mask;
    if (sb16_initialized) return 0;
    if (dsp_reset() != 0) return -1;
    dsp_write(0xE1); dsp_read(); dsp_read();
    pic_mask = inb(0x21); outb(0x21, pic_mask & ~(1 << 5));
    irq_register_handler(5, sb16_irq_handler);
    mixer_write(0x22, 0xFF); mixer_write(0x04, 0xFF);
    mixer_write(0x3C, 0x1F); mixer_write(0x80, 0x02); mixer_write(0x81, 0x02);
    dsp_write(0xD1);
    sb16_initialized = 1;
    return 0;
}

/* ==========================================
 * LONG-FORM AUDIO STREAMING ENGINE
 * ========================================== */
void sb16_start_stream(uint8_t *file_data, uint32_t file_size, uint32_t sample_rate) {
    if (!sb16_initialized && sb16_init() != 0) return;
    
    if (!sb16_stream_buf) {
        sb16_stream_buf = kmalloc(SB16_STREAM_BUF_SIZE);
        if (!sb16_stream_buf) return;
    }
    
    if (!song_ram_buf) {
        song_ram_buf = kmalloc(MAX_SONG_SIZE);
        if (!song_ram_buf) return;
    }
    
    /* Load entire file into RAM to avoid VFS offset reads */
    uint32_t copy_size = (file_size > MAX_SONG_SIZE) ? MAX_SONG_SIZE : file_size;
    for (uint32_t i = 0; i < copy_size; i++) {
        song_ram_buf[i] = file_data[i];
    }
    
    sb16_file_offset = 0;
    sb16_file_size = copy_size;
    
    /* Pre-fill both halves of the DMA ping-pong buffer */
    uint32_t first_half = (sb16_file_size > SB16_HALF_BUF_SIZE) ? SB16_HALF_BUF_SIZE : sb16_file_size;
    for (uint32_t i = 0; i < first_half; i++) sb16_stream_buf[i] = song_ram_buf[i];
    sb16_file_offset = first_half;
    
    if (sb16_file_size > SB16_HALF_BUF_SIZE) {
        uint32_t second_half = sb16_file_size - SB16_HALF_BUF_SIZE;
        if (second_half > SB16_HALF_BUF_SIZE) second_half = SB16_HALF_BUF_SIZE;
        for (uint32_t i = 0; i < second_half; i++) {
            sb16_stream_buf[SB16_HALF_BUF_SIZE + i] = song_ram_buf[SB16_HALF_BUF_SIZE + i];
        }
    }
    
    /* Kill any polyphonic SFX */
    sb16_playing = 0;
    
    setup_dma_8bit((uint32_t)sb16_stream_buf, SB16_STREAM_BUF_SIZE);
    
    dsp_write(0x41);
    dsp_write((uint8_t)(sample_rate >> 8));
    dsp_write((uint8_t)(sample_rate & 0xFF));
    io_delay(); io_delay();
    
    dsp_write(0xC6);  /* 8-bit auto-init */
    dsp_write(0x00);  /* Mono, unsigned */
    dsp_write(0xFF);  /* Length low (65535) */
    dsp_write(0xFF);  /* Length high (65535) */
    
    sb16_stream_active = 1;
    sb16_refill_half = -1;
}

/* Call this in main.c's while(1) loop to feed the audio */
void sb16_stream_tick(void) {
    if (!sb16_stream_active || sb16_refill_half < 0) return;
    
    int half = sb16_refill_half;
    sb16_refill_half = -1; 
    
    uint8_t *target = sb16_stream_buf + (half * SB16_HALF_BUF_SIZE);
    uint32_t bytes_left = (sb16_file_size > sb16_file_offset) ? (sb16_file_size - sb16_file_offset) : 0;
    uint32_t to_read = (bytes_left > SB16_HALF_BUF_SIZE) ? SB16_HALF_BUF_SIZE : bytes_left;
    
    if (to_read > 0) {
        /* Fast memcpy from RAM to DMA buffer */
        for (uint32_t i = 0; i < to_read; i++) {
            target[i] = song_ram_buf[sb16_file_offset + i];
        }
        sb16_file_offset += to_read;
        
        /* Pad with silence if we hit the end of the file */
        if (to_read < SB16_HALF_BUF_SIZE) {
            for (uint32_t i = to_read; i < SB16_HALF_BUF_SIZE; i++) {
                target[i] = 0x80; 
            }
        }
    } else {
        /* File finished, stop playback */
        sb16_stop();
    }
}

/* ==========================================
 * 8-BIT POLYPHONIC PLAYBACK (With Resampling)
 * ========================================== */
void sb16_play(const uint8_t *samples, uint32_t count, uint32_t sample_rate) {
    if (!sb16_initialized && sb16_init() != 0) return;
    
    /* If a song is streaming, stop it to play SFX */
    if (sb16_stream_active) sb16_stop();
    sb16_cleanup();
    
    int free_ch = -1;
    for (int c = 0; c < MAX_AUDIO_CHANNELS; c++) {
        if (!channels[c].active && channels[c].data == 0) {
            free_ch = c; break;
        }
    }
    if (free_ch < 0) {
        free_ch = 0;
        if (channels[free_ch].data) enqueue_free(channels[free_ch].data);
        channels[free_ch].active = 0;
        channels[free_ch].data = 0;
    }
    
    uint32_t master_samples = (uint32_t)((uint64_t)count * MASTER_RATE / sample_rate);
    if (master_samples == 0) master_samples = 1;
    uint8_t *pcm = kmalloc(master_samples);
    if (!pcm) return;
    
    uint32_t step = (count << 16) / master_samples;
    uint32_t pos = 0;
    for (uint32_t i = 0; i < master_samples; i++) {
        pcm[i] = samples[pos >> 16];
        pos += step;
    }
    
    channels[free_ch].data = pcm;
    channels[free_ch].size = master_samples;
    channels[free_ch].cursor = 0;
    channels[free_ch].active = 1;
    
    if (!sb16_playing) {
        sb16_playing = 1;
        active_half = 0;
        sb16_dma_size = DMA_BUF_SIZE;
        for(uint32_t i=0; i<DMA_BUF_SIZE; i++) sb16_dma_buf[i] = 0x80;
        setup_dma_8bit((uint32_t)sb16_dma_buf, DMA_BUF_SIZE);
        dsp_write(0x41);
        dsp_write((uint8_t)(MASTER_RATE >> 8));
        dsp_write((uint8_t)(MASTER_RATE & 0xFF));
        io_delay(); io_delay();
        dsp_write(0xC6);
        dsp_write(0x00);
        dsp_write(0xFF);
        dsp_write(0x0F);
    }
}

/* ========== 16-BIT PCM PLAYBACK ========== */
void sb16_play_16bit(const int16_t* buffer, uint32_t samples, uint32_t rate) {
    if (!sb16_initialized && sb16_init() != 0) return;
    sb16_playing = 0;
    dsp_write(0x41);
    dsp_write((uint8_t)(rate >> 8));
    dsp_write((uint8_t)(rate & 0xFF));
    setup_dma_16bit((uint32_t)buffer, samples * 2);
    dsp_write(0xB0);
    dsp_write(0x10);
    uint16_t count = samples - 1;
    dsp_write((uint8_t)(count & 0xFF));
    dsp_write((uint8_t)((count >> 8) & 0xFF));
}

/* ========== STOP & WAV LOADER ========== */
void sb16_stop(void) {
    sb16_playing = 0;
    sb16_stream_active = 0;
    sb16_dma_size = 0;
    
    /* 0xD9 exits 8-bit Auto-Init, 0xDA exits 16-bit Auto-Init.
       Using 0xD0 (Pause) causes the DSP to ignore future start commands 
       on real hardware and strict emulators. */
    dsp_write(0xD9); 
    dsp_write(0xDA); 
    
    outb(DMA_CH1_MASK, 0x05);
    outb(DMA_CH5_MASK, 0x05);
    
    for (int c = 0; c < MAX_AUDIO_CHANNELS; c++) {
        if (channels[c].data) {
            kfree(channels[c].data);
            channels[c].data = 0;
        }
        channels[c].active = 0;
    }
    
    if (song_ram_buf) {
        kfree(song_ram_buf);
        song_ram_buf = 0;
    }
    sb16_file_offset = 0;
    sb16_file_size = 0;
}

typedef struct {
    uint32_t sample_rate;
    uint16_t num_channels;
    uint8_t *data_ptr;
    uint32_t data_size;
} wav_info_t;

static int parse_wav(uint8_t *buf, int size, wav_info_t *info) {
    int offset = 12, fmt_found = 0, data_found = 0;
    uint32_t chunk_size;
    if (size < 12 || buf[0] != 'R' || buf[8] != 'W') return -1;
    while (offset + 8 <= size) {
        chunk_size = *(uint32_t*)(buf + offset + 4);
        if (buf[offset] == 'f' && buf[offset+1] == 'm') {
            info->num_channels = *(uint16_t*)(buf + offset + 10);
            info->sample_rate = *(uint32_t*)(buf + offset + 12);
            fmt_found = 1;
        } else if (buf[offset] == 'd' && buf[offset+1] == 'a') {
            info->data_ptr = buf + offset + 8;
            info->data_size = chunk_size;
            if (offset + 8 + chunk_size > (uint32_t)size) info->data_size = size - (offset + 8);
            data_found = 1;
        }
        if (fmt_found && data_found) break;
        offset += 8 + chunk_size;
        if (chunk_size % 2 != 0) offset++;
    }
    return (fmt_found && data_found) ? 0 : -1;
}

/* ==========================================
 * HAL & WAV PARSER BRIDGE
 * Maps the expected sb16_play_pcm call to the 
 * polyphonic sb16_play engine in this driver.
 * ========================================== */
void sb16_play_pcm(const uint8_t *pcm_data, uint32_t length, uint32_t rate) {
    sb16_play(pcm_data, length, rate);
}

void sb16_play_wav(const char* filename) {
    sb16_cleanup(); 
    int n = pen_read_file(filename, wav_file_buf, WAV_BUF_SIZE);
    wav_info_t wav;
    uint32_t play_rate;
    
    if (n <= 0) return;
    if (parse_wav(wav_file_buf, n, &wav) != 0) {
        if (n > 44 && wav_file_buf[0] == 'R') {
            wav.sample_rate = 22050; wav.num_channels = 1;
            wav.data_ptr = wav_file_buf + 44; wav.data_size = n - 44;
        } else { return; }
    }
    play_rate = wav.sample_rate;
    
    /* TRUE STEREO DOWNMIX */
    if (wav.num_channels > 1) {
        for (uint32_t i = 0; i < wav.data_size / 2; i++) {
            wav.data_ptr[i] = (wav.data_ptr[i * 2] + wav.data_ptr[i * 2 + 1]) / 2;
        }
        wav.data_size /= 2;
    }
    
    /* Route to Streaming Engine if file is large, else Polyphonic */
    if (wav.data_size > 65536) {
        sb16_start_stream(wav.data_ptr, wav.data_size, play_rate);
    } else {
        sb16_play(wav.data_ptr, wav.data_size, play_rate);
    }
}

/* ========== SYNTHESIZER & BOOT CHIME ========== */
static const int16_t sine_64[64] = {
    0, 3211, 6392, 9511, 12539, 15446, 18204, 20787, 23169, 25329, 27244, 28897, 30272, 31356, 32137, 32609,
    32767, 32609, 32137, 31356, 30272, 28897, 27244, 25329, 23169, 20787, 18204, 15446, 12539, 9511, 6392, 3211,
    0, -3211, -6392, -9511, -12539, -15446, -18204, -20787, -23169, -25329, -27244, -28897, -30272, -31356, -32137, -32609,
    -32768, -32609, -32137, -31356, -30272, -28897, -27244, -25329, -23169, -20787, -18204, -15446, -12539, -9511, -6392, -3211
};

void sb16_play_boot_chime(void) {
    uint32_t sr = 22050, samples = sr * 2;
    int16_t *buf = (int16_t*)kmalloc(samples * sizeof(int16_t));
    uint32_t note_len, freqs[3] = {523, 659, 784};
    int n;
    if (!buf) return;
    note_len = samples / 3;
    for (n = 0; n < 3; n++) {
        uint32_t phase_acc = 0, step = (freqs[n] << 16) / sr;
        uint32_t i;
        for (i = 0; i < note_len; i++) {
            uint32_t idx = (phase_acc >> 16) & 63;
            int32_t sample = sine_64[idx];
            uint32_t fade_start = (note_len * 70) / 100;
            if (i > fade_start) {
                uint32_t fade_len = note_len - fade_start;
                uint32_t fade_pos = i - fade_start;
                sample = (sample * (fade_len - fade_pos)) / fade_len;
            }
            buf[n * note_len + i] = (int16_t)sample;
            phase_acc += step;
        }
    }
    sb16_play_16bit(buf, samples, sr);
}

void sb16_set_master_volume(uint8_t percent) {
    if (!sb16_initialized) return;
    uint8_t val = (percent * 255) / 100;
    mixer_write(0x30, val); /* Left Master */
    mixer_write(0x31, val); /* Right Master */
}