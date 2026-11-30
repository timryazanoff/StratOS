#ifndef _LIB_STRING_H
#define _LIB_STRING_H

#include <types.h>

void *memcpy(void *dest, const void *src, uint32_t n);
void *memset(void *dest, int val, uint32_t n); /* Changed to int */
int memcmp(const void *s1, const void *s2, uint32_t n);
uint32_t strlen(const char *s);
char *strcpy(char *dest, const char *src);
char *strcat(char *dest, const char *src);
int strcmp(const char *s1, const char *s2);

#endif