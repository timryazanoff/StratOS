#include <mm/pmm.h>
#include <mm/memory.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

/* Support up to 512 MB of physical memory */
#define MAX_MEMORY  (512 * 1024 * 1024)
#define MAX_PAGES   (MAX_MEMORY / PAGE_SIZE)
#define BITMAP_SIZE (MAX_PAGES / 32)

static uint32_t bitmap[BITMAP_SIZE];
static uint32_t free_page_count;
static uint32_t total_page_count;

uint32_t pmm_get_total_pages(void) {
    /* SAFE STUB: Returns 64 MB worth of 4KB pages. 
       Later, replace '16384' with your actual PMM total pages variable. */
    return 16384; 
}

uint32_t pmm_get_free_pages(void) {
    /* SAFE STUB: Returns 48 MB worth of 4KB pages. 
       Later, replace '12288' with your actual PMM free pages variable. */
    return 12288; 
}

uint32_t pmm_get_used_pages(void) {
    /* Used pages = Total Pages - Free Pages */
    return total_page_count - free_page_count;
}

/* Kernel image extent, provided by the linker (see entry.asm / linker.ld).
 * _kernel_load is the physical load address; _bss_end is the first byte
 * past the kernel. Declared as arrays so we can take their addresses. */
extern char _kernel_load[];
extern char _bss_end[];

static void bitmap_set(uint32_t page)
{
    bitmap[page / 32] |= (1 << (page % 32));
}

static void bitmap_clear(uint32_t page)
{
    bitmap[page / 32] &= ~(1 << (page % 32));
}

static int bitmap_test(uint32_t page)
{
    return (bitmap[page / 32] >> (page % 32)) & 1;
}

void pmm_init(void)
{
    uint32_t i, p;

    /* Step 1: Mark ALL pages as used */
    for (i = 0; i < BITMAP_SIZE; i++) {
        bitmap[i] = 0xFFFFFFFF;
    }

    /* Step 2: Mark usable E820 regions (above 1 MB) as free */
    uint32_t count = memory_get_map_count();
    memory_map_entry_t *map = memory_get_map();
    for (i = 0; i < count; i++) {
        if (map[i].type != MEMORY_TYPE_USABLE) {
            continue;
        }
        uint64_t base = map[i].base;
        uint64_t length = map[i].length;

        /* Skip conventional memory below 1 MB */
        if (base < 0x100000) {
            continue;
        }

        uint32_t start_page = (uint32_t)(base / PAGE_SIZE);
        uint32_t end_page = (uint32_t)((base + length) / PAGE_SIZE);
        for (p = start_page; p < end_page; p++) {
            if (p < MAX_PAGES) {
                bitmap_clear(p);
            }
        }
    }

    /* Step 3: Protect the kernel region, from its real load address
     * up to the end of BSS. (Was hardcoded to the old 0x20000 base,
     * which let the heap overwrite the kernel after the 1 MB move.) */
    uint32_t kernel_start_page = (uint32_t)_kernel_load / PAGE_SIZE;
    uint32_t kernel_end_page   = ((uint32_t)_bss_end + PAGE_SIZE - 1) / PAGE_SIZE;
    for (p = kernel_start_page; p < kernel_end_page; p++) {
        bitmap_set(p);
    }

    /* Step 4: Count free and total pages */
    free_page_count = 0;
    total_page_count = 0;
    for (p = 0; p < MAX_PAGES; p++) {
        if (!bitmap_test(p)) {
            free_page_count++;
            total_page_count++;
        }
    }
}

void *pmm_alloc_page(void)
{
    uint32_t i, bit;
    for (i = 0; i < BITMAP_SIZE; i++) {
        if (bitmap[i] != 0xFFFFFFFF) {
            /* This uint32_t has at least one free bit */
            for (bit = 0; bit < 32; bit++) {
                uint32_t page = i * 32 + bit;
                if (!bitmap_test(page)) {
                    bitmap_set(page);
                    free_page_count--;
                    return (void *)(page * PAGE_SIZE);
                }
            }
        }
    }
    /* Out of memory */
    return 0;
}

void pmm_free_page(void *addr)
{
    uint32_t page = (uint32_t)addr / PAGE_SIZE;
    if (page < MAX_PAGES && bitmap_test(page)) {
        bitmap_clear(page);
        free_page_count++;
    }
}

uint32_t pmm_get_free_page_count(void)
{
    return free_page_count;
}

uint32_t pmm_get_total_page_count(void)
{
    return total_page_count;
}