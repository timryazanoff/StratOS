#ifndef ISO9660_H
#define ISO9660_H
#include <types.h>
int iso9660_init(void);
int iso9660_read_file(const char *path, void *buffer, uint32_t max_len);
#endif