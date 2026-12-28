#ifndef USER_SYSCALL_H
#define USER_SYSCALL_H

/* ==========================================
 * STRATOS USER-SPACE ABI
 * The bridge between Ring 3 C code and the Ring 0 Airlock.
 * ========================================== */

/* Standard bare-metal types (No kernel dependencies) */
typedef unsigned int uint32_t;
typedef int int32_t;
typedef unsigned short uint16_t;
typedef unsigned char uint8_t;
typedef int ssize_t;

/* ==========================================
 * SYSCALL IDs (Must match kernel/core/syscall.c)
 * ========================================== */
#define SYS_EXIT   1
#define SYS_WRITE  4
#define SYS_GETPID 20
#define SYS_YIELD  24

/* ==========================================
 * THE RAW SILICON TRAMPOLINES
 * These safely route C arguments into the CPU registers 
 * and trigger the int 0x80 Airlock.
 * ========================================== */

static inline int syscall_0(int num) {
    int ret;
    __asm__ volatile("int $0x80" 
        : "=a"(ret) 
        : "a"(num) 
        : "memory");
    return ret;
}

static inline int syscall_1(int num, int arg1) {
    int ret;
    __asm__ volatile("int $0x80" 
        : "=a"(ret) 
        : "a"(num), "b"(arg1) 
        : "memory");
    return ret;
}

static inline int syscall_2(int num, int arg1, int arg2) {
    int ret;
    __asm__ volatile("int $0x80" 
        : "=a"(ret) 
        : "a"(num), "b"(arg1), "c"(arg2) 
        : "memory");
    return ret;
}

static inline int syscall_3(int num, int arg1, int arg2, int arg3) {
    int ret;
    __asm__ volatile("int $0x80" 
        : "=a"(ret) 
        : "a"(num), "b"(arg1), "c"(arg2), "d"(arg3) 
        : "memory");
    return ret;
}

/* ==========================================
 * STANDARD C-LIKE WRAPPERS
 * ========================================== */

/* Process Control */
static inline void exit(int status) {
    syscall_1(SYS_EXIT, status);
    __builtin_unreachable(); /* Tells GCC this function never returns */
}

static inline int getpid(void) {
    return syscall_0(SYS_GETPID);
}

static inline void yield(void) {
    syscall_0(SYS_YIELD);
}

/* File / I/O Operations */
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

static inline ssize_t write(int fd, const void *buf, uint32_t len) {
    return syscall_3(SYS_WRITE, fd, (int)buf, len);
}

/* ==========================================
 * STRATOS MINI-LIB UTILITIES
 * ========================================== */

static inline uint32_t strlen(const char *str) {
    uint32_t len = 0;
    while (str[len]) len++;
    return len;
}

/* A simple print function for Ring 3 apps */
static inline void kprint(const char *str) {
    write(STDOUT_FILENO, str, strlen(str));
}

#endif /* USER_SYSCALL_H */