#include <lib/libstrat.h>

/* ========== String Operations ========== */
int strat_strlen(const char *s) {
    int len = 0;
    if (!s) return 0;
    while (s[len]) len++;
    return len;
}

int strat_strcmp(const char *a, const char *b) {
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strat_strncmp(const char *a, const char *b, int n) {
    if (n <= 0) return 0;
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    while (n-- && *a && *a == *b) { a++; b++; }
    if (n < 0) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}

void strat_strcpy(char *dst, const char *src) {
    if (!dst || !src) return;
    while ((*dst++ = *src++));
}

void strat_strncpy(char *dst, const char *src, int n) {
    if (!dst || n <= 0) return;
    if (!src) src = "";
    int i;
    for (i = 0; i < n - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = '\0';
}

char *strat_strchr(const char *s, int c) {
    if (!s) return 0;
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == '\0') ? (char *)s : 0;
}

char *strat_strrchr(const char *s, int c) {
    if (!s) return 0;
    const char *last = 0;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    if (c == '\0') return (char *)s;
    return (char *)last;
}

void strat_memcpy(void *dst, const void *src, uint32_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (!d || !s) return;
    while (n--) *d++ = *s++;
}

void strat_memset(void *dst, uint8_t val, uint32_t n) {
    uint8_t *d = (uint8_t *)dst;
    if (!d) return;
    while (n--) *d++ = val;
}

int strat_memcmp(const void *a, const void *b, uint32_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    if (!pa || !pb) return (pa == pb) ? 0 : (pa ? 1 : -1);
    while (n--) {
        if (*pa != *pb) return *pa - *pb;
        pa++; pb++;
    }
    return 0;
}

/* ========== Numeric Conversions ========== */
void strat_utoa(uint32_t val, char *buf, int base) {
    char tmp[12];
    int i = 0, n = 0;
    if (!buf) return;
    if (base < 2 || base > 16) base = 10;
    if (val == 0) { buf[n++] = '0'; buf[n] = '\0'; return; }
    while (val) {
        int digit = val % base;
        tmp[i++] = (digit < 10) ? ('0' + digit) : ('A' + digit - 10);
        val /= base;
    }
    while (i) buf[n++] = tmp[--i];
    buf[n] = '\0';
}

void strat_itoa(int32_t val, char *buf, int base) {
    if (!buf) return;
    if (base == 10 && val < 0) {
        *buf++ = '-';
        val = -val;
    }
    strat_utoa((uint32_t)val, buf, base);
}

uint32_t strat_atou(const char *s) {
    uint32_t val = 0;
    if (!s) return 0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return val;
}

int32_t strat_atoi(const char *s) {
    int32_t val = 0;
    int neg = 0;
    if (!s) return 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return neg ? -val : val;
}

/* ========== 64-bit Math (Compiler Intrinsics) ========== */
static unsigned long long udiv64(unsigned long long num, unsigned long long den, unsigned long long *rem) {
    unsigned long long q = 0, r = 0;
    int i;
    if (den == 0) { if (rem) *rem = 0; return 0; }
    for (i = 63; i >= 0; i--) {
        r <<= 1;
        r |= (num >> i) & 1ULL;
        if (r >= den) { r -= den; q |= 1ULL << i; }
    }
    if (rem) *rem = r;
    return q;
}

unsigned long long __udivdi3(unsigned long long a, unsigned long long b) { return udiv64(a, b, 0); }
unsigned long long __umoddi3(unsigned long long a, unsigned long long b) { unsigned long long r; udiv64(a, b, &r); return r; }

long long __divdi3(long long a, long long b) {
    unsigned long long ua, ub, q;
    int neg = 0;
    if (a < 0) { neg = !neg; ua = (unsigned long long)(-(a + 1)) + 1ULL; } else ua = (unsigned long long)a;
    if (b < 0) { neg = !neg; ub = (unsigned long long)(-(b + 1)) + 1ULL; } else ub = (unsigned long long)b;
    q = udiv64(ua, ub, 0);
    return neg ? -((long long)q) : (long long)q;
}

long long __moddi3(long long a, long long b) {
    unsigned long long ua, ub, r;
    int neg = 0;
    if (a < 0) { neg = 1; ua = (unsigned long long)(-(a + 1)) + 1ULL; } else ua = (unsigned long long)a;
    if (b < 0) { ub = (unsigned long long)(-(b + 1)) + 1ULL; } else ub = (unsigned long long)b;
    udiv64(ua, ub, &r);
    return neg ? -((long long)r) : (long long)r;
}