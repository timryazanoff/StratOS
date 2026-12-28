#include <types.h>
#include <graphics/framebuffer.h>
#include <graphics/font5x7.h>
#include <core/fault.h>

extern const uint32_t fault_stub_table[32];   /* fault_entry.asm */
extern int swap_handle_page_fault(uint32_t cr2);

/* ---------- Port I/O ---------- */
static uint8_t inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static void outb(uint16_t port, uint8_t val)
{
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* ---------- COM1 mirror (38400-ish, no interrupts, bounded waits) ---------- */
static void ser_init(void)
{
    outb(0x3FB, 0x00);
    outb(0x3FB, 0x80);          /* DLAB on */
    outb(0x3F8, 0x01);          /* divisor 1 */
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03);          /* 8N1, DLAB off */
    outb(0x3FC, 0x00);
    outb(0x3FA, 0xC7);          /* FIFO on */
    outb(0x3FC, 0x0B);
}

static void ser_put(char c)
{
    int i;
    for (i = 0; i < 100000; i++) {
        if (inb(0x3FD) & 0x20) break;
    }
    outb(0x3F8, (uint8_t)c);
}

static void ser_str(const char *s)
{
    while (*s) {
        if (*s == '\n') ser_put('\r');
        ser_put(*s++);
    }
}

/* ---------- Number speech ---------- */
static void hex8(uint32_t v, char *out)
{
    static const char d[] = "0123456789ABCDEF";
    int i;
    for (i = 0; i < 8; i++) out[i] = d[(v >> (28 - 4 * i)) & 0xF];
    out[8] = 0;
}

static void hex2(uint32_t v, char *out)
{
    static const char d[] = "0123456789ABCDEF";
    out[0] = d[(v >> 4) & 0xF];
    out[1] = d[v & 0xF];
    out[2] = 0;
}

static void apnd(char *dst, const char *src)
{
    while (*dst) dst++;
    while (*src) *dst++ = *src++;
    *dst = 0;
}

/* ---------- The names of death ---------- */
static const char *fault_names[32] = {
    "DIVIDE ERROR", "DEBUG", "NMI", "BREAKPOINT",
    "OVERFLOW", "BOUND RANGE", "INVALID OPCODE", "DEVICE NOT AVAILABLE",
    "DOUBLE FAULT", "COPROC SEG OVERRUN", "INVALID TSS", "SEGMENT NOT PRESENT",
    "STACK SEGMENT FAULT", "GENERAL PROTECTION", "PAGE FAULT", "RESERVED 0F",
    "X87 FPU ERROR", "ALIGNMENT CHECK", "MACHINE CHECK", "SIMD FLOAT ERROR",
    "VIRTUALIZATION", "CONTROL PROTECTION", "RESERVED 16", "RESERVED 17",
    "RESERVED 18", "RESERVED 19", "RESERVED 1A", "RESERVED 1B",
    "RESERVED 1C", "RESERVED 1D", "RESERVED 1E", "RESERVED 1F"
};

static int in_fault = 0;

/* ---------- The handler: speak, paint, freeze ---------- */
void fault_handler_c(const uint32_t *f)
{
    uint32_t vec  = f[8];
    uint32_t err  = f[9];
    uint32_t eip  = f[10];
    uint32_t cs   = f[11];
    uint32_t efl  = f[12];
    uint32_t cr2  = 0;
    char buf[72];
    char hx[12];
    int y;

    __asm__ volatile("cli");

    if (in_fault) {
        ser_str("\nFAULT NET: recursive fault, halting blind.\n");
        for (;;) __asm__ volatile("hlt");
    }
    in_fault = 1;

    if (vec == 14) {
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        
        /* Attempt Swap-In before throwing the BSOD */
        if (swap_handle_page_fault(cr2)) {
            in_fault = 0;
            return; /* Resume execution */
        }

        /* Ring 3 Triage */
        if (err & 0x4) {
            ser_str("\n[SEGFAULT] Ring 3 process killed.\n");
            /* TODO: Kill task instead of halting */
            for (;;) __asm__ volatile("hlt");
        }
    }

    /* Serial epitaph FIRST: it survives even a broken screen */
    ser_str("\nSTRATOS STOP\n");
    ser_str("vec=");   hex8(vec, hx);  ser_str(hx);
    ser_str(" err=");  hex8(err, hx);  ser_str(hx);
    ser_str(" eip=");  hex8(eip, hx);  ser_str(hx);
    ser_str(" cs=");   hex8(cs, hx);   ser_str(hx);
    if (vec == 14) {
        ser_str(" cr2="); hex8(cr2, hx); ser_str(hx);
    }
    ser_str("\n");

    /* The Stop screen, painted with raw framebuffer primitives only */
    fb_draw_rect(0, 0, FB_WIDTH, FB_HEIGHT, FB_BLUE);
    font5x7_draw_string(40, 36, "STRATOS STOP", 3, FB_WHITE);
    font5x7_draw_string(40, 72, "The machine caught a fault and halted itself,", 1, FB_WHITE);
    font5x7_draw_string(40, 82, "so that it could explain. Photograph this screen.", 1, FB_WHITE);

    y = 112;

    buf[0] = 0;
    apnd(buf, "EXCEPTION ");
    hex2(vec, hx); apnd(buf, hx);
    apnd(buf, " - ");
    apnd(buf, fault_names[vec & 31]);
    font5x7_draw_string(40, y, buf, 1, FB_YELLOW);
    y += 14;

    buf[0] = 0;
    apnd(buf, "ERROR CODE ");
    hex8(err, hx); apnd(buf, hx);
    font5x7_draw_string(40, y, buf, 1, FB_WHITE);
    y += 14;

    if (vec == 14) {
        buf[0] = 0;
        apnd(buf, "CR2 ");
        hex8(cr2, hx); apnd(buf, hx);
        apnd(buf, "   <- the address that killed us");
        font5x7_draw_string(40, y, buf, 1, FB_WHITE);
        y += 14;
    }

    buf[0] = 0;
    apnd(buf, "EIP ");
    hex8(cs, hx); apnd(buf, hx);
    apnd(buf, ":");
    hex8(eip, hx); apnd(buf, hx);
    apnd(buf, "   EFLAGS ");
    hex8(efl, hx); apnd(buf, hx);
    font5x7_draw_string(40, y, buf, 1, FB_WHITE);
    y += 14;

    buf[0] = 0;
    apnd(buf, "EAX "); hex8(f[7], hx); apnd(buf, hx);
    apnd(buf, "  EBX "); hex8(f[4], hx); apnd(buf, hx);
    apnd(buf, "  ECX "); hex8(f[6], hx); apnd(buf, hx);
    apnd(buf, "  EDX "); hex8(f[5], hx); apnd(buf, hx);
    font5x7_draw_string(40, y, buf, 1, FB_WHITE);
    y += 14;

    buf[0] = 0;
    apnd(buf, "ESI "); hex8(f[1], hx); apnd(buf, hx);
    apnd(buf, "  EDI "); hex8(f[0], hx); apnd(buf, hx);
    apnd(buf, "  EBP "); hex8(f[2], hx); apnd(buf, hx);
    apnd(buf, "  ESP "); hex8(f[3], hx); apnd(buf, hx);
    font5x7_draw_string(40, y, buf, 1, FB_WHITE);
    y += 20;

    font5x7_draw_string(40, y, "The same hex went out of COM1. The week continues.", 1, FB_LIGHT_GREY);

    fb_flush();

    for (;;) __asm__ volatile("hlt");
}

/* ---------- Install: rewrite gates 0..31, wake the serial ---------- */
typedef struct {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) idt_ptr_t;

typedef struct {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  type_attr;
    uint16_t offset_high;
} __attribute__((packed)) idt_gate_t;

void fault_net_install(void)
{
    idt_ptr_t idtr;
    idt_gate_t *g;
    int i;

    __asm__ volatile("sidt %0" : "=m"(idtr));
    g = (idt_gate_t *)idtr.base;

    for (i = 0; i < 32; i++) {
        uint32_t a = fault_stub_table[i];
        g[i].offset_low  = (uint16_t)(a & 0xFFFF);
        g[i].selector    = 0x08;
        g[i].zero        = 0;
        g[i].type_attr   = 0x8E;
        g[i].offset_high = (uint16_t)((a >> 16) & 0xFFFF);
    }

    in_fault = 0;
    ser_init();
}

/* ---------- On-command fall, for testing the net ---------- */
void fault_selftest(void)
{
    volatile int z = 0;
    int x;
    x = 1 / z;
    (void)x;
}