#include <core/exec.h>
#include <fs/fat32.h>
#include <mm/heap.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

/* Simple memcpy implementation since we have no string library */
static void *memcpy(void *dest, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    
    while (n--) {
        *d++ = *s++;
    }
    
    return dest;
}

static void print_hex32(uint32_t value)
{
    char buf[9];
    int i;
    for (i = 7; i >= 0; i--) {
        int nibble = (value >> (i * 4)) & 0xF;
        buf[7 - i] = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
    }
    buf[8] = 0;
    gfx_write_string(buf);
}

int rex_load(const char *filename, rex_program_t *program)
{
    uint8_t *buffer = 0;
    uint32_t file_size;
    rex_header_t *header;
    uint32_t total_size;
    void *memory;
    fat32_file_t file_info;
    
    gfx_write_string("Loading: ");
    gfx_write_string(filename);
    gfx_write_string("\n");
    
    /* Step 1: Open the file */
    /* The function returns an int (0 for success) and fills the file_info struct */
    if (fat32_open_file(filename, &file_info) != 0) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] File not found\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        return -1;
    }
    
    file_size = file_info.file_size; 
    if (file_size == 0) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] File is empty\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        fat32_close_file(&file_info);
        return -1;
    }
    
    gfx_write_string("File size: ");
    print_hex32(file_size);
    gfx_write_string(" bytes\n");
    
    /* Step 2: Allocate buffer to read the file */
    buffer = (uint8_t *)kmalloc(file_size);
    if (!buffer) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] Memory allocation failed\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        fat32_close_file(&file_info);
        return -1;
    }
    
    /* Step 3: Read the file into buffer */
    if (fat32_read_file(&file_info, buffer, file_size) != file_size) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] File read failed\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        kfree(buffer);
        fat32_close_file(&file_info);
        return -1;
    }
    
    fat32_close_file(&file_info);
    
    gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
    gfx_write_string("[OK] File loaded into buffer\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
    
    /* Step 4: Validate REXF header */
    header = (rex_header_t *)buffer;
    if (!rex_validate(header)) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] Invalid REXF header\n");
        gfx_write_string("Magic: ");
        print_hex32(header->magic);
        gfx_write_string("\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        kfree(buffer);
        return -1;
    }
    
    gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
    gfx_write_string("[OK] REXF header valid\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
    
    gfx_write_string("Entry point offset: ");
    print_hex32(header->entry_point);
    gfx_write_string("\n");
    gfx_write_string("Code size: ");
    print_hex32(header->code_size);
    gfx_write_string("\n");
    
    /* Step 5: Allocate memory for the program */
    total_size = header->code_size + header->data_size;
    memory = kmalloc(total_size);
    if (!memory) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] Program memory allocation failed\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        kfree(buffer);
        return -1;
    }
    
    /* Step 6: Copy code segment to allocated memory */
    memcpy(memory, buffer + sizeof(rex_header_t), header->code_size);
    
    gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
    gfx_write_string("[OK] Program loaded at: ");
    print_hex32((uint32_t)memory);
    gfx_write_string("\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
    
    /* Step 7: Fill in program structure */
    program->code = memory;
    program->entry_point = (uint32_t)memory;
    program->size = total_size;
    
    /* Clean up */
    kfree(buffer);
    
    return 0;
}

void rex_unload(rex_program_t *program)
{
    if (program->code) {
        kfree(program->code);
        program->code = 0;
        program->entry_point = 0;
        program->size = 0;
    }
}

typedef void (*rex_entry_t)(const rex_services_t *services);

int rex_execute(rex_program_t *program, const rex_services_t *services)
{
    if (!program || !program->entry_point) {
        return -1;
    }

    gfx_set_color(FB_YELLOW, FB_BLACK);
    gfx_write_string(">> Transferring control to program...\n");
    gfx_set_color(FB_WHITE, FB_BLACK);

    /* Call the program's entry point, passing the service table in EAX */
    rex_entry_t entry = (rex_entry_t)program->entry_point;
    entry(services);

    gfx_set_color(FB_YELLOW, FB_BLACK);
    gfx_write_string("<< Program returned control to kernel.\n");
    gfx_set_color(FB_WHITE, FB_BLACK);

    return 0;
}