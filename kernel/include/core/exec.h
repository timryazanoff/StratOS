#ifndef RIGA_EXEC_H
#define RIGA_EXEC_H

#include <types.h>

/* Riga Executable Format (REXF) */
#define REXF_MAGIC 0x52455846
#define REXF_VERSION 1

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t entry_point;
    uint32_t code_size;
    uint32_t data_size;
    uint32_t reserved[3];
} __attribute__((packed)) rex_header_t;

typedef struct {
    void *code;
    uint32_t entry_point;
    uint32_t size;
} rex_program_t;

/* Kernel services handed to loaded programs (their "syscall table") */
typedef struct {
    void (*print_string)(const char *str);
    void (*print_char)(char c);
    void (*set_color)(uint8_t fg, uint8_t bg);
} rex_services_t;

static inline int rex_validate(const rex_header_t *header)
{
    return (header->magic == REXF_MAGIC && header->version == REXF_VERSION);
}

int rex_load(const char *filename, rex_program_t *program);
void rex_unload(rex_program_t *program);
int rex_execute(rex_program_t *program, const rex_services_t *services);

#endif /* RIGA_EXEC_H */