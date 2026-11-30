#include <mm/heap.h>
#include <mm/pmm.h>
#include <mm/paging.h>
#include <graphics/gfx_text.h>
#include <graphics/framebuffer.h>

#define ALIGN4(x) (((x) + 3) & ~3)

typedef struct block_header {
    uint32_t size;      /* Size of the data area (excluding this header) */
    uint32_t is_free;
    struct block_header *next;
} block_header_t;

static block_header_t *first_block = 0;

void heap_init(void)
{
    uint32_t i;

    /* Step 1: Allocate physical pages and map them to the heap virtual address */
    for (i = 0; i < KHEAP_INITIAL_SIZE; i += PAGE_SIZE) {
        void *phys = pmm_alloc_page();
        if (!phys) {
            gfx_set_color(FB_LIGHT_RED, FB_BLACK);
            gfx_write_string("[FAIL] Out of physical memory for heap!\n");
            gfx_set_color(FB_WHITE, FB_BLACK);
            return;
        }
        paging_map_page(KHEAP_START + i, (uint32_t)phys, PAGE_PRESENT | PAGE_WRITABLE);
    }

    /* Step 2: Initialize the first free block covering the entire heap */
    first_block = (block_header_t *)KHEAP_START;
    first_block->size = KHEAP_INITIAL_SIZE - sizeof(block_header_t);
    first_block->is_free = 1;
    first_block->next = 0;
}

void *kmalloc(uint32_t size)
{
    if (size == 0) return 0;

    size = ALIGN4(size);
    block_header_t *curr = first_block;

    while (curr) {
        if (curr->is_free && curr->size >= size) {
            /* Found a suitable block */
            
            /* Split the block if the remainder is large enough to hold another header + at least 4 bytes */
            if (curr->size >= size + sizeof(block_header_t) + 4) {
                block_header_t *new_block = (block_header_t *)((uint8_t *)curr + sizeof(block_header_t) + size);
                new_block->size = curr->size - size - sizeof(block_header_t);
                new_block->is_free = 1;
                new_block->next = curr->next;
                
                curr->size = size;
                curr->next = new_block;
            }

            curr->is_free = 0;
            return (void *)((uint8_t *)curr + sizeof(block_header_t));
        }
        curr = curr->next;
    }

    /* Out of heap memory */
    return 0;
}

void kfree(void *ptr)
{
    if (!ptr) return;

    block_header_t *curr = (block_header_t *)((uint8_t *)ptr - sizeof(block_header_t));
    curr->is_free = 1;

    /* Coalesce adjacent free blocks to prevent fragmentation */
    curr = first_block;
    while (curr && curr->next) {
        if (curr->is_free && curr->next->is_free) {
            curr->size += sizeof(block_header_t) + curr->next->size;
            curr->next = curr->next->next;
            continue; /* Check the new next block in case of 3+ consecutive free blocks */
        }
        curr = curr->next;
    }
}

void heap_get_stats(uint32_t *total_bytes, uint32_t *used_bytes)
{
    uint32_t used = 0;
    block_header_t *curr = first_block;
    *total_bytes = KHEAP_INITIAL_SIZE;
    while (curr) {
        if (!curr->is_free) used += curr->size;
        curr = curr->next;
    }
    *used_bytes = used;
}