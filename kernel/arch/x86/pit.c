#include <types.h>
#include <arch/x86/pic.h>
#include <core/sched.h>

extern void pit_entry(void);   /* defined by the inline-asm trampoline below */

/* ---------- The heartbeat counter ---------- */
volatile uint32_t pit_ticks = 0;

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

/* ---------- Tick body (plain C, called by the trampoline) ----------
   Runs in interrupt context. sched_tick() only raises a flag; the actual
   stack switch is deferred to sched_yield() at a safe point, because the
   trampoline below still needs its interrupt frame intact for popa/iret. */
void pit_tick_c(void)
{
    pit_ticks++;
    sched_tick();
}

/* ---------- The trampoline, defined here in inline asm ----------
 * pusha / call / EOI / popa / iret  -  no external .asm file needed. */
__asm__(
    ".globl pit_entry\n\t"
    "pit_entry:\n\t"
    "    pusha\n\t"
    "    call pit_tick_c\n\t"
    "    mov $0x20, %al\n\t"
    "    out %al, $0x20\n\t"
    "    popa\n\t"
    "    iret\n\t"
);

/* Legacy aliases, in case an old asm stub in the tree still calls them.
 * Convention: the stub itself sends the EOI, so these only count. */
void pit_callback(void)
{
    pit_ticks++;
    sched_tick();
}

void pit_handler(void)
{
    pit_ticks++;
    sched_tick();
}

void timer_handler(void)
{
    pit_ticks++;
    sched_tick();
}

/* ---------- IDT gate installation (same sidt trick as keyboard/mouse) ---------- */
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

/* ---------- Init: gate first, then start the channel ---------- */
void pit_init(uint32_t hz)
{
    idt_ptr_t idtr;
    idt_gate_t *gate;
    uint32_t div;

    if (hz == 0) {
        hz = 100;
    }

    /* Install the gate BEFORE the channel starts ticking */
    __asm__ volatile("sidt %0" : "=m"(idtr));
    gate = (idt_gate_t *)idtr.base + 0x20;
    gate->offset_low  = (uint16_t)((uint32_t)pit_entry & 0xFFFF);
    gate->selector    = 0x08;
    gate->zero        = 0;
    gate->type_attr   = 0x8E;
    gate->offset_high = (uint16_t)(((uint32_t)pit_entry >> 16) & 0xFFFF);

    /* Channel 0, lo/hi, square wave */
    div = 1193182 / hz;
    outb(0x43, 0x36);
    outb(0x40, (uint8_t)(div & 0xFF));
    outb(0x40, (uint8_t)((div >> 8) & 0xFF));
    pic_unmask(0);
}