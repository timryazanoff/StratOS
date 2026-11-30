#ifndef OPL3_SEQ_H
#define OPL3_SEQ_H

#include <stdint.h>

/* ==========================================
 * OPL3 Polyphonic Sequencer Engine
 * Maps MIDI notes to OPL3 hardware channels.
 * ========================================== */

#define OPL_MAX_VOICES 9  /* Standard OPL2/Melodic OPL3 limit */

void opl3_seq_init(void);
void opl3_seq_note_on(uint8_t midi_note, uint8_t velocity);
void opl3_seq_note_off(uint8_t midi_note);
void opl3_seq_all_notes_off(void);

/* Called by the PIT timer to handle future envelopes/sequencing */
void opl3_seq_tick(void);

#endif /* OPL3_SEQ_H */