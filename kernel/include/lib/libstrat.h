#ifndef LIBSTRAT_H
#define LIBSTRAT_H

#include <types.h>

/* ========== String Operations ========== */
int     strat_strlen(const char *s);
int     strat_strcmp(const char *a, const char *b);
int     strat_strncmp(const char *a, const char *b, int n);
void    strat_strcpy(char *dst, const char *src);
void    strat_strncpy(char *dst, const char *src, int n);
char   *strat_strchr(const char *s, int c);
char   *strat_strrchr(const char *s, int c);
void    strat_memcpy(void *dst, const void *src, uint32_t n);
void    strat_memset(void *dst, uint8_t val, uint32_t n);
int     strat_memcmp(const void *a, const void *b, uint32_t n);

/* ========== Numeric Conversions ========== */
void    strat_utoa(uint32_t val, char *buf, int base);
void    strat_itoa(int32_t val, char *buf, int base);
uint32_t strat_atou(const char *s);
int32_t  strat_atoi(const char *s);

/* ========== 64-bit Math (Compiler Intrinsics) ========== */
unsigned long long __udivdi3(unsigned long long a, unsigned long long b);
unsigned long long __umoddi3(unsigned long long a, unsigned long long b);
long long __divdi3(long long a, long long b);
long long __moddi3(long long a, long long b);

#endif /* LIBSTRAT_H */