#ifndef API_TAPIOCA_TIME_H
#define API_TAPIOCA_TIME_H

#include <types.h>

/* ==========================================
 * TAPIoca TIME & DATE MODULE
 * Reads the CMOS RTC directly from the silicon.
 * ========================================== */

typedef struct {
    int year;   /* e.g., 2026 */
    int month;  /* 1-12 */
    int day;    /* 1-31 */
    int hour;   /* 0-23 */
    int minute; /* 0-59 */
    int second; /* 0-59 */
} strat_time_t;

/* Fetches the current live time from the CMOS RTC */
void strat_time_get(strat_time_t *t);

#endif /* API_TAPIOCA_TIME_H */