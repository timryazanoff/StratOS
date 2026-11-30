#include <mm/memory.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

static uint32_t map_count;
static memory_map_entry_t *map_entries;

/* Global variable to hold the true extended memory count */
uint32_t total_extended_kb = 0; 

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

void memory_init(void)
{
    /* The CD bootloader stashes the 16-bit count at 0x7FFE and the map at 0x8000.
       The HDD bootloader stashes the 32-bit count at 0x10000 and the map at 0x10004.
       We check both to ensure compatibility across boot methods. */
       
    uint16_t cd_count = *(uint16_t *)0x7FFE;
    uint32_t hdd_count = *(uint32_t *)0x10000;
    
    if (cd_count > 0 && cd_count < 64) {
        map_count = cd_count;
        map_entries = (memory_map_entry_t *)0x8000;
    } else if (hdd_count > 0 && hdd_count < 64) {
        map_count = hdd_count;
        map_entries = (memory_map_entry_t *)0x10004;
    } else {
        map_count = 0;
        map_entries = 0;
    }

    gfx_set_color(FB_LIGHT_CYAN, FB_BLACK);
    gfx_write_string("Memory Map (E820):\n");
    gfx_set_color(FB_WHITE, FB_BLACK);

    if (map_count == 0) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("  WARNING: No memory map detected!\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        return;
    }

    uint64_t total_usable_bytes = 0;
    uint32_t i;
    for (i = 0; i < map_count; i++) {
        gfx_write_string("  [");
        print_hex32((uint32_t)(map_entries[i].base >> 32));
        print_hex32((uint32_t)(map_entries[i].base & 0xFFFFFFFF));
        gfx_write_string(" - ");
        print_hex32((uint32_t)(map_entries[i].length >> 32));
        print_hex32((uint32_t)(map_entries[i].length & 0xFFFFFFFF));
        gfx_write_string("] ");
        
        switch (map_entries[i].type) {
            case MEMORY_TYPE_USABLE:
                gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
                gfx_write_string("Usable");
                total_usable_bytes += map_entries[i].length;
                break;
            case MEMORY_TYPE_RESERVED:
                gfx_set_color(FB_LIGHT_RED, FB_BLACK);
                gfx_write_string("Reserved");
                break;
            case MEMORY_TYPE_ACPI_RECLAIMABLE:
                gfx_set_color(FB_YELLOW, FB_BLACK);
                gfx_write_string("ACPI Reclaim");
                break;
            case MEMORY_TYPE_ACPI_NVS:
                gfx_set_color(FB_MAGENTA, FB_BLACK);
                gfx_write_string("ACPI NVS");
                break;
            case MEMORY_TYPE_BAD:
                gfx_set_color(FB_RED, FB_BLACK);
                gfx_write_string("Bad Memory");
                break;
            default:
                gfx_set_color(FB_DARK_GREY, FB_BLACK);
                gfx_write_string("Unknown");
                break;
        }
        gfx_set_color(FB_WHITE, FB_BLACK);
        gfx_write_string("\n");
    }
    
    /* Calculate Extended Memory (Total Usable - 1MB for base/BIOS) */
    if (total_usable_bytes > 0x100000) {
        total_extended_kb = (uint32_t)((total_usable_bytes - 0x100000) / 1024);
    } else {
        total_extended_kb = 0;
    }
    
    gfx_write_string("\n");
}

uint32_t memory_get_map_count(void)
{
    return map_count;
}

memory_map_entry_t *memory_get_map(void)
{
    return map_entries;
}

uint64_t memory_get_total_usable(void)
{
    uint64_t total = 0;
    uint32_t i;
    if (!map_entries) return 0;
    for (i = 0; i < map_count; i++) {
        if (map_entries[i].type == MEMORY_TYPE_USABLE) {
            total += map_entries[i].length;
        }
    }
    return total;
}

/* New helper for the MEM command and Task Manager */
uint32_t memory_get_extended_kb(void)
{
    return total_extended_kb;
}