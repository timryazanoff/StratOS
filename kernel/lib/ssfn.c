#include <types.h>

/* Map standard C allocation to StratOS kernel heap */
extern void *kmalloc(uint32_t size);
extern void kfree(void *ptr);
#define malloc(size) kmalloc(size)
#define free(ptr) kfree(ptr)

/* Freestanding string/memory functions required by SSFN */
extern void *memset(void *dest, int val, uint32_t n);
extern void *memcpy(void *dest, const void *src, uint32_t n);

#define SSFN_IMPLEMENTATION
#define SSFN_MAXLINES 1024 /* Static scanline buffer: no heap fragmentation */
#include <graphics/ssfn.h>