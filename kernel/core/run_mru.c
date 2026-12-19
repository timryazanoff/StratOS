#include <core/run_mru.h>
#include <fs/vfs.h>
#include <fs/pen.h>
#include <lib/libstrat.h>
#include <graphics/gfx_text.h>

static char mru_entries[RUN_MRU_MAX][RUN_MRU_ENTRY_LEN];
static int mru_count = 0;

/* ==========================================
 * INTERNAL HELPERS
 * ========================================== */
static void mru_shift_down(int start_idx) {
    for (int i = start_idx; i > 0; i--) {
        strat_strncpy(mru_entries[i], mru_entries[i - 1], RUN_MRU_ENTRY_LEN);
    }
}

static int mru_find(const char *entry) {
    for (int i = 0; i < mru_count; i++) {
        if (strat_strcmp(mru_entries[i], entry) == 0) return i;
    }
    return -1;
}

/* ==========================================
 * PUBLIC API
 * ========================================== */
void run_mru_init(void) {
    uint8_t buf[4 + (RUN_MRU_MAX * RUN_MRU_ENTRY_LEN)];
    int n = vfs_read_file("SYSTEM/RUN.CFG", buf, sizeof(buf));
    
    mru_count = 0;
    for (int i = 0; i < RUN_MRU_MAX; i++) mru_entries[i][0] = 0;
    
    if (n >= 4) {
        mru_count = buf[0];
        if (mru_count > RUN_MRU_MAX) mru_count = RUN_MRU_MAX;
        
        for (int i = 0; i < mru_count; i++) {
            int offset = 4 + (i * RUN_MRU_ENTRY_LEN);
            if (offset + RUN_MRU_ENTRY_LEN <= n) {
                for (int j = 0; j < RUN_MRU_ENTRY_LEN; j++) {
                    mru_entries[i][j] = buf[offset + j];
                }
            }
        }
    }
    gfx_write_string("[MRU] Run history loaded.\n");
}

void run_mru_add(const char *entry) {
    if (!entry || entry[0] == 0) return;
    
    /* Deduplicate: If it already exists, remove it from old position */
    int existing = mru_find(entry);
    if (existing >= 0) {
        for (int i = existing; i < mru_count - 1; i++) {
            strat_strncpy(mru_entries[i], mru_entries[i + 1], RUN_MRU_ENTRY_LEN);
        }
        mru_count--;
    }
    
    /* Shift everything down to make room at index 0 */
    if (mru_count >= RUN_MRU_MAX) mru_count = RUN_MRU_MAX - 1;
    mru_shift_down(mru_count);
    
    /* Insert new entry at the top */
    strat_strncpy(mru_entries[0], entry, RUN_MRU_ENTRY_LEN);
    mru_count++;
    
    /* Persist to disk immediately */
    uint8_t buf[4 + (RUN_MRU_MAX * RUN_MRU_ENTRY_LEN)];
    buf[0] = (uint8_t)mru_count;
    buf[1] = buf[2] = buf[3] = 0;
    
    for (int i = 0; i < mru_count; i++) {
        int offset = 4 + (i * RUN_MRU_ENTRY_LEN);
        for (int j = 0; j < RUN_MRU_ENTRY_LEN; j++) {
            buf[offset + j] = mru_entries[i][j];
        }
    }
    pen_write_file("SYSTEM/RUN.CFG", buf, 4 + (mru_count * RUN_MRU_ENTRY_LEN));
}

const char* run_mru_get(int index) {
    if (index < 0 || index >= mru_count) return 0;
    return mru_entries[index];
}

int run_mru_count(void) {
    return mru_count;
}