#ifndef OPL3_H
#define OPL3_H

#include <stdint.h>

/* ==========================================
 * OPL3 (Yamaha YMF262) FM Synthesis Driver
 * ========================================== */

#define OPL3_PORT_0_IDX  0x388
#define OPL3_PORT_0_DATA 0x389

int  opl3_detect(void);
void opl3_init(void);
void opl3_reset(void);
void opl3_write(uint16_t reg, uint8_t val);

/* The Loud, Unmistakable Test Chime */
void opl3_test_chime(void);

void opl3_play_raw(uint8_t *file_data, uint32_t file_size);
void opl3_stop(void);
void opl3_sequencer_tick(uint32_t delta_ms);

#endif /* OPL3_H */