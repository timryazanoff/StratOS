#ifndef RIGA_MEMORY_H
#define RIGA_MEMORY_H

#include <types.h>

#define MEMORY_MAP_ADDR 0x10000

#define MEMORY_TYPE_USABLE            1
#define MEMORY_TYPE_RESERVED          2
#define MEMORY_TYPE_ACPI_RECLAIMABLE  3
#define MEMORY_TYPE_ACPI_NVS          4
#define MEMORY_TYPE_BAD               5

typedef struct {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed)) memory_map_entry_t;

void memory_init(void);
uint32_t memory_get_map_count(void);
memory_map_entry_t *memory_get_map(void);
uint64_t memory_get_total_usable(void);

extern uint32_t total_extended_kb;
uint32_t memory_get_extended_kb(void);

#endif /* RIGA_MEMORY_H */