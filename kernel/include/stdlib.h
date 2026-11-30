#ifndef _KERNEL_STDLIB_H
#define _KERNEL_STDLIB_H
#include <types.h>
void *malloc(size_t size);
void free(void *ptr);
void *realloc(void *ptr, size_t size);
#endif