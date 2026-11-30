#ifndef RIGA_PEN_H
#define RIGA_PEN_H

#include <types.h>

#define PEN_ATTR_READ_ONLY 0x01
#define PEN_ATTR_HIDDEN    0x02
#define PEN_ATTR_SYSTEM    0x04
#define PEN_ATTR_VOLUME_ID 0x08
#define PEN_ATTR_DIRECTORY 0x10
#define PEN_ATTR_ARCHIVE   0x20

int pen_init(void);

int pen_write_file(const char *name, const uint8_t *data, uint32_t len);
int pen_read_file(const char *name, uint8_t *buf, uint32_t max);
int pen_delete_file(const char *name);
int pen_trash_file(const char *name);
int pen_rename_file(const char *oldname, const char *newname);

int pen_dir(char names[][13], char display_names[][64], uint8_t attrs[], int max);
int pen_mkdir(const char *name);
int pen_chdir(const char *name);
void pen_get_cwd(char *buf, int max);
int pen_rmdir(const char *name);

/* Add this near the other public API declarations */
void pen_get_disk_stats(uint32_t *total_bytes, uint32_t *free_bytes);

/* ---------- Raw LBA Access (For Setup Wizard) ---------- */
int pen_read_lba(uint32_t lba, uint8_t *buf);
int pen_write_lba(uint32_t lba, const uint8_t *buf);

#endif /* RIGA_PEN_H */