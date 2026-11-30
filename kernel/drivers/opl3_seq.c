#include <drivers/opl3_seq.h>
#include <drivers/opl3.h>
#include <lib/libstrat.h> /* For memory clearing if needed, or manual loop */

/* ==========================================
 * The Integer Math Lookup Table
 * Base F-Numbers for Block 4 (Octave 4, MIDI 60-71)
 * Calculated via: F = (Freq * 65536) / 49716
 * ========================================== */
static const uint16_t base_fnum[12] = {
    344, /* C  */ 365, /* C# */ 387, /* D  */ 410, /* D# */
    434, /* E  */ 460, /* F  */ 487, /* F# */ 516, /* G  */
    547, /* G# */ 580, /* A  */ 614, /* A# */ 651  /* B  */
};

/* ==========================================
 * Voice Tracking (Polyphony & Voice Stealing)
 * ========================================== */
typedef struct {
    uint8_t active;
    uint8_t midi_note;
    uint32_t age; /* For voice stealing (oldest note gets killed) */
} opl_voice_t;

static opl_voice_t voices[OPL_MAX_VOICES];
static uint32_t global_age = 0;

/* ---------- Internal Hardware Helpers ---------- */
static void opl3_set_instrument(uint8_t ch) {
    uint8_t op1 = ch;
    uint8_t op2 = ch + 3;

    /* Default "Bright Bell" Patch for now. 
     * Later, this will be loaded from CMF/SoundFont banks! */
    opl3_write(0x20 + op1, 0x31); 
    opl3_write(0x20 + op2, 0x31);
    opl3_write(0x40 + op1, 0x10); /* Modulator vol */
    opl3_write(0x40 + op2, 0x00); /* Carrier vol (MAX) */
    opl3_write(0x60 + op1, 0xF0); /* Fast Attack */
    opl3_write(0x60 + op2, 0xF0);
    opl3_write(0x80 + op1, 0x05); /* Sustain/Release */
    opl3_write(0x80 + op2, 0x05);
    opl3_write(0xE0 + op1, 0x01); /* Half-Sine */
    opl3_write(0xE0 + op2, 0x01);
    opl3_write(0xC0 + ch,  0x00); /* FM Mode */
}

/* ==========================================
 * MIDI to OPL Conversion (Pure Integer Math)
 * ========================================== */
static void midi_to_opl(uint8_t midi_note, uint8_t *out_block, uint16_t *out_fnum) {
    int semitone = midi_note % 12;
    int octave = (midi_note / 12) - 1; /* MIDI 60 (C4) = OPL Block 4 */
    
    uint16_t fnum = base_fnum[semitone];
    int block = 4;

    /* Shift F-Num and Block to keep F-Num within 0-1023 bounds */
    while (octave > block && block < 7) {
        fnum <<= 1;
        if (fnum > 1023) {
            fnum >>= 1;
            break;
        }
        block++;
    }
    while (octave < block && block > 0) {
        fnum >>= 1;
        block--;
    }

    *out_block = (uint8_t)block;
    *out_fnum = fnum & 0x3FF; /* 10-bit mask */
}

/* ==========================================
 * Public API: Polyphonic Note On
 * ========================================== */
void opl3_seq_note_on(uint8_t midi_note, uint8_t velocity) {
    int i, target = -1;
    uint8_t block;
    uint16_t fnum;
    uint32_t oldest_age = 0xFFFFFFFF;

    if (midi_note > 127) return;

    /* 1. Find a free voice, or steal the oldest one */
    for (i = 0; i < OPL_MAX_VOICES; i++) {
        if (!voices[i].active) {
            target = i;
            break;
        }
        if (voices[i].age < oldest_age) {
            oldest_age = voices[i].age;
            target = i; /* Steal this voice if no free ones */
        }
    }

    if (target < 0) return; /* Should never happen */

    /* 2. Kill the old note on this channel if stealing */
    if (voices[target].active) {
        opl3_write(0xB0 + target, 0x00); /* Key Off */
    }

    /* 3. Program the channel and calculate pitch */
    opl3_set_instrument(target);
    midi_to_opl(midi_note, &block, &fnum);

    /* 4. Write Frequency Low */
    opl3_write(0xA0 + target, (uint8_t)(fnum & 0xFF));

    /* 5. Write Frequency High, Block, and KEY ON */
    uint8_t key_on = 0x20;
    uint8_t block_shifted = (block & 0x07) << 2;
    uint8_t fnum_high = (fnum >> 8) & 0x03;
    
    opl3_write(0xB0 + target, key_on | block_shifted | fnum_high);

    /* 6. Update Voice Tracker */
    voices[target].active = 1;
    voices[target].midi_note = midi_note;
    voices[target].age = global_age++;
}

/* ==========================================
 * Public API: Polyphonic Note Off
 * ========================================== */
void opl3_seq_note_off(uint8_t midi_note) {
    int i;
    for (i = 0; i < OPL_MAX_VOICES; i++) {
        if (voices[i].active && voices[i].midi_note == midi_note) {
            /* Turn off Key-On bit, leave Block/FNum intact for release envelope */
            uint8_t current_b0 = 0x00; /* Simplified: just kill it */
            opl3_write(0xB0 + i, current_b0);
            voices[i].active = 0;
            break; /* Only kill the first matching voice */
        }
    }
}

void opl3_seq_all_notes_off(void) {
    int i;
    for (i = 0; i < OPL_MAX_VOICES; i++) {
        opl3_write(0xB0 + i, 0x00);
        voices[i].active = 0;
    }
}

void opl3_seq_tick(void) {
    /* Reserved for future ADSR envelope processing and sequencer file parsing */
}

void opl3_seq_init(void) {
    int i;
    opl3_init(); /* Reset the chip */
    for (i = 0; i < OPL_MAX_VOICES; i++) {
        voices[i].active = 0;
        voices[i].age = 0;
    }
    global_age = 0;
}