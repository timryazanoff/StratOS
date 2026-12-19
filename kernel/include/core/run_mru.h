#ifndef STRATOS_RUN_MRU_H
#define STRATOS_RUN_MRU_H

#define RUN_MRU_MAX 5
#define RUN_MRU_ENTRY_LEN 60

/* Initialize MRU engine and load history from disk */
void run_mru_init(void);

/* Add a new entry to the top of the history (deduplicates automatically) */
void run_mru_add(const char *entry);

/* Get an entry by index (0 = most recent). Returns NULL if out of bounds. */
const char* run_mru_get(int index);

/* Get the current number of valid entries */
int run_mru_count(void);

#endif /* STRATOS_RUN_MRU_H */