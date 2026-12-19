#include <drivers/opl3.h>
#include <arch/x86/io.h>

static int opl3_present = 0;



/* ==========================================
 * The Bus Delay (Safe for pre-STI probing)
 * Port 0x80 is the standard x86 POST diagnostic port.
 * Writing/reading it wastes exactly ~1 microsecond on the ISA bus.
 * ========================================== */

/* ==========================================
 * The Timing Enforcers
 * ========================================== */
static void opl_delay_short(void) {
    inb(OPL3_PORT_0_IDX); inb(OPL3_PORT_0_IDX);
    inb(OPL3_PORT_0_IDX); inb(OPL3_PORT_0_IDX);
    inb(OPL3_PORT_0_IDX); inb(OPL3_PORT_0_IDX);
}

static void opl_delay_long(void) {
    for (int i = 0; i < 35; i++) inb(OPL3_PORT_0_IDX);
}

static void opl3_delay_ms(uint32_t ms) {
    /* Rough volatile loop delay. ~20k iterations per ms on emulated 486/Pentium */
    for (volatile uint32_t i = 0; i < ms * 20000; i++) { }
}

/* ==========================================
 * Core Register Write
 * ========================================== */
void opl3_write(uint16_t reg, uint8_t val) {
    outb(OPL3_PORT_0_IDX, (uint8_t)(reg & 0xFF));
    opl_delay_short();
    outb(OPL3_PORT_0_DATA, val);
    opl_delay_long();
}

/* ==========================================
 * Hardware Detection (The Timer 1 Trick)
 * ========================================== */
int opl3_detect(void) {
    uint8_t stat1, stat2;

    opl3_write(0x04, 0x60); /* Reset Timers 1 and 2 */
    stat1 = inb(OPL3_PORT_0_IDX);
    if (stat1 == 0xFF) return -1; /* Floating bus */

    opl3_write(0x02, 0xFF); /* Timer 1 max value */
    opl3_write(0x04, 0x21); /* Unmask and start Timer 1 */

    for (volatile int i = 0; i < 200; i++) inb(OPL3_PORT_0_IDX);

    stat2 = inb(OPL3_PORT_0_IDX);
    opl3_write(0x04, 0x60); /* Reset Timers */

    if ((stat1 & 0xE0) == 0x00 && (stat2 & 0xE0) == 0xC0) {
        opl3_present = 1;
        return 0;
    }
    return -2;
}

/* ==========================================
 * Initialization & Reset
 * ========================================== */
void opl3_reset(void) {
    for (uint16_t i = 0x01; i <= 0xF5; i++) opl3_write(i, 0x00);
}

void opl3_init(void) {
    opl3_reset();
    opl3_write(0x01, 0x20); /* Enable Waveform Select */
    opl3_write(0xBD, 0x00); /* Melodic mode (no percussion) */
    opl3_present = 1;
}

/* ==========================================
 * The Loud "Bell" Test Chime
 * Plays a C-Major Arpeggio (C4, E4, G4, C5)
 * ========================================== */
void opl3_test_chime(void) {
    if (!opl3_present) {
        if (opl3_detect() != 0) return; /* Chip not found */
        opl3_init();
    }

    uint8_t ch = 0;
    uint8_t op1 = ch;       /* Modulator */
    uint8_t op2 = ch + 3;   /* Carrier */

    /* 1. Program the "Bell" Instrument */
    opl3_write(0x20 + op1, 0x31); /* Tremolo, Vibrato, Sustain, KSR, Mult=1 */
    opl3_write(0x20 + op2, 0x31);
    
    opl3_write(0x40 + op1, 0x10); /* Modulator volume (lower = louder) */
    opl3_write(0x40 + op2, 0x00); /* Carrier volume MAX */
    
    opl3_write(0x60 + op1, 0xF0); /* Fast attack, no decay */
    opl3_write(0x60 + op2, 0xF0);
    
    opl3_write(0x80 + op1, 0x05); /* Max sustain, medium release */
    opl3_write(0x80 + op2, 0x05);
    
    opl3_write(0xE0 + op1, 0x01); /* Half-Sine wave (adds harmonics) */
    opl3_write(0xE0 + op2, 0x01);
    
    opl3_write(0xC0 + ch, 0x00);  /* FM mode (Op1 modulates Op2) */

    /* 2. Play the Arpeggio */
    /* C4 (Block 4, Fnum 343/0x157) */
    opl3_write(0xA0 + ch, 0x57);
    opl3_write(0xB0 + ch, 0x20 | (4 << 2) | 0x01);
    opl3_delay_ms(200);
    opl3_write(0xB0 + ch, 0x00 | (4 << 2) | 0x01); /* Note off */

    /* E4 (Block 4, Fnum 432/0x1B0) */
    opl3_write(0xA0 + ch, 0xB0);
    opl3_write(0xB0 + ch, 0x20 | (4 << 2) | 0x01);
    opl3_delay_ms(200);
    opl3_write(0xB0 + ch, 0x00 | (4 << 2) | 0x01);

    /* G4 (Block 4, Fnum 515/0x203) */
    opl3_write(0xA0 + ch, 0x03);
    opl3_write(0xB0 + ch, 0x20 | (4 << 2) | 0x02);
    opl3_delay_ms(200);
    opl3_write(0xB0 + ch, 0x00 | (4 << 2) | 0x02);

    /* C5 (Block 5, Fnum 343/0x157) */
    opl3_write(0xA0 + ch, 0x57);
    opl3_write(0xB0 + ch, 0x20 | (5 << 2) | 0x01);
    opl3_delay_ms(400);
    opl3_write(0xB0 + ch, 0x00 | (5 << 2) | 0x01);
}

/* ==========================================
 * THE OPL3 NON-BLOCKING SEQUENCER
 * ========================================== */
static uint8_t *opl_seq_data = 0;
static uint32_t opl_seq_len = 0;
static uint32_t opl_seq_pos = 0;
static uint32_t opl_seq_delay = 0;
static int opl_seq_active = 0;

void opl3_play_raw(uint8_t *file_data, uint32_t file_size) {
    opl3_reset(); /* Clear any lingering notes from the boot chime */
    opl_seq_data = file_data;
    opl_seq_len = file_size;
    opl_seq_pos = 0;
    opl_seq_delay = 0;
    opl_seq_active = 1;
}

void opl3_stop(void) {
    opl_seq_active = 0;
    opl3_reset();
}

/* Called directly from the PIT IRQ0 handler */
void opl3_sequencer_tick(uint32_t delta_ms) {
    uint16_t next_delay;
    uint8_t reg, val;

    if (!opl_seq_active) return;

    /* 1. Consume delta from pending delay */
    if (opl_seq_delay > 0) {
        if (opl_seq_delay > delta_ms) {
            opl_seq_delay -= delta_ms;
            return; /* Still waiting, exit immediately */
        } else {
            delta_ms -= opl_seq_delay;
            opl_seq_delay = 0;
        }
    }

    /* 2. Process commands as long as we have time remaining in this tick */
    while (delta_ms > 0 && opl_seq_pos + 4 <= opl_seq_len) {
        /* Parse RAW Chunk: [Delay: 2 bytes LE] [Reg: 1 byte] [Val: 1 byte] */
        next_delay = (uint16_t)opl_seq_data[opl_seq_pos] | 
                     ((uint16_t)opl_seq_data[opl_seq_pos + 1] << 8);
        reg = opl_seq_data[opl_seq_pos + 2];
        val = opl_seq_data[opl_seq_pos + 3];
        opl_seq_pos += 4;

        /* Poke the silicon */
        opl3_write(reg, val);

        /* 3. Queue the next delay */
        if (next_delay > delta_ms) {
            opl_seq_delay = next_delay - delta_ms;
            return; /* Time's up for this tick, carry the rest to the next */
        } else {
            delta_ms -= next_delay;
        }
    }

    /* 4. End of track reached */
    if (opl_seq_pos + 4 > opl_seq_len) {
        opl_seq_active = 0;
        opl3_reset();
    }
}