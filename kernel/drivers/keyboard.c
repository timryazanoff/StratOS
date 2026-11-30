#include <types.h>
#include <arch/x86/pic.h>

extern void keyboard_entry(void);

static uint8_t inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

/* ---------- Event ring ---------- */
#define KBD_RING_SIZE 64

static char kbd_ring[KBD_RING_SIZE];
static volatile int kbd_head = 0;
static volatile int kbd_tail = 0;

static void kbd_ring_push(char c)
{
    int next = (kbd_head + 1) % KBD_RING_SIZE;
    if (next == kbd_tail) return;
    kbd_ring[kbd_head] = c;
    kbd_head = next;
}

int kbd_ring_get(char *out)
{
    if (kbd_tail == kbd_head) return 0;
    *out = kbd_ring[kbd_tail];
    kbd_tail = (kbd_tail + 1) % KBD_RING_SIZE;
    return 1;
}

/* Reserved codes:
 * 0x01 Alt-Tab   0x02 Alt-F4   0x03 Ctrl-Alt-Del
 * 0x04 Ctrl-D    0x05 Alt-R    0x06 Escape
 * 0x07 Ctrl-C    0x0B Ctrl-V
 * 0x10 Left  0x11 Right  0x12 Up  0x13 Down  0x14 Home  0x15 End
 * 0x17 Ctrl-S    0x18 Ctrl-O   0x19 Ctrl-N
 * 0x1A F1 (help) 0x1B F2 (piano)
 * Piano keys: make = 0x80..0x97, break = 0xC0..0xD7 (negative chars) */

static int ctrl_down = 0;
static int alt_down = 0;
static int e0 = 0;

static const char kb_normal[58] = {
    0, 0, '1','2','3','4','5','6','7','8','9','0','-','=',
    8, 0, 'q','w','e','r','t','y','u','i','o','p','[',']',
    '\n', 0, 'a','s','d','f','g','h','j','k','l',';','\'','`',
    0, '\\','z','x','c','v','b','n','m',',','.','/', 0, 0, 0, ' '
};

static const char kb_shift[58] = {
    0, 0, '!','@','#','$','%','^','&','*','(',')','_','+',
    8, 0, 'Q','W','E','R','T','Y','U','I','O','P','{','}',
    '\n', 0, 'A','S','D','F','G','H','J','K','L',':','"','~',
    0, '|','Z','X','C','V','B','N','M','<','>','?', 0, 0, 0, ' '
};

static char kb_ascii(uint8_t sc, uint8_t shift)
{
    if (sc >= 58) return 0;
    return shift ? kb_shift[sc] : kb_normal[sc];
}

int kbd_alt_down(void)
{
    return alt_down;
}

/* QWERTY rows -> piano offsets 0..23 (C3..B4) */
static int8_t piano_map(uint8_t sc)
{
    switch (sc) {
    case 0x2C: return 0;    /* z  C3  */
    case 0x1F: return 1;    /* s  C#3 */
    case 0x2D: return 2;    /* x  D3  */
    case 0x20: return 3;    /* d  D#3 */
    case 0x2E: return 4;    /* c  E3  */
    case 0x2F: return 5;    /* v  F3  */
    case 0x22: return 6;    /* g  F#3 */
    case 0x30: return 7;    /* b  G3  */
    case 0x23: return 8;    /* h  G#3 */
    case 0x31: return 9;    /* n  A3  */
    case 0x24: return 10;   /* j  A#3 */
    case 0x32: return 11;   /* m  B3  */
    case 0x10: return 12;   /* q  C4  */
    case 0x03: return 13;   /* 2  C#4 */
    case 0x11: return 14;   /* w  D4  */
    case 0x04: return 15;   /* 3  D#4 */
    case 0x12: return 16;   /* e  E4  */
    case 0x13: return 17;   /* r  F4  */
    case 0x06: return 18;   /* 5  F#4 */
    case 0x14: return 19;   /* t  G4  */
    case 0x07: return 20;   /* 6  G#4 */
    case 0x15: return 21;   /* y  A4  */
    case 0x08: return 22;   /* 7  A#4 */
    case 0x16: return 23;   /* u  B4  */
    default:   return -1;
    }
}

void keyboard_callback(void)
{
    static uint8_t shift = 0;
    uint8_t status = inb(0x64);
    int8_t pi;

    if (!(status & 0x01)) return;
    if (status & 0x20) return;

    uint8_t sc = inb(0x60);

    if (sc == 0xE0) { e0 = 1; return; }

    if (e0) {
        e0 = 0;
        if (sc & 0x80) return;
        if (sc == 0x4B) { kbd_ring_push(0x10); return; }
        if (sc == 0x4D) { kbd_ring_push(0x11); return; }
        if (sc == 0x48) { kbd_ring_push(0x12); return; }
        if (sc == 0x50) { kbd_ring_push(0x13); return; }
        if (sc == 0x47) { kbd_ring_push(0x14); return; }
        if (sc == 0x4F) { kbd_ring_push(0x15); return; }
        return;
    }

    if (sc == 0x1D) { ctrl_down = 1; return; }
    if (sc == 0x9D) { ctrl_down = 0; return; }
    if (sc == 0x38) { alt_down = 1; return; }
    if (sc == 0xB8) { alt_down = 0; return; }

    if (sc == 0x2A || sc == 0x36) { shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return; }

    /* Piano make/break events (pushed alongside the plain character) */
    pi = piano_map(sc & 0x7F);
    if (pi >= 0) {
        if (sc & 0x80) kbd_ring_push((char)(0xC0 + pi));
        else kbd_ring_push((char)(0x80 + pi));
    }

    if (sc & 0x80) return;

    if (alt_down && sc == 0x0F) { kbd_ring_push(0x01); return; }
    if (alt_down && sc == 0x3E) { kbd_ring_push(0x02); return; }
    if (ctrl_down && alt_down && sc == 0x53) { kbd_ring_push(0x03); return; }
    if (ctrl_down && sc == 0x20) { kbd_ring_push(0x04); return; }
    if (alt_down && sc == 0x13) { kbd_ring_push(0x05); return; }
    if (sc == 0x01) { kbd_ring_push(0x06); return; }
    if (ctrl_down && sc == 0x2E) { kbd_ring_push(0x07); return; }
    if (ctrl_down && sc == 0x2F) { kbd_ring_push(0x0B); return; }
    if (ctrl_down && sc == 0x1F) { kbd_ring_push(0x17); return; }
    if (ctrl_down && sc == 0x18) { kbd_ring_push(0x18); return; }
    if (ctrl_down && sc == 0x31) { kbd_ring_push(0x19); return; }
    if (sc == 0x3B) { kbd_ring_push(0x1A); return; }   /* F1 help  */
    if (sc == 0x3C) { kbd_ring_push(0x1B); return; }   /* F2 piano */

    {
        char c = kb_ascii(sc, shift);
        if (c) kbd_ring_push(c);
    }
}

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

void keyboard_init(void)
{
    idt_ptr_t idtr;
    idt_gate_t *gate;

    __asm__ volatile("sidt %0" : "=m"(idtr));
    gate = (idt_gate_t *)idtr.base + 0x21;

    gate->offset_low  = (uint16_t)((uint32_t)keyboard_entry & 0xFFFF);
    gate->selector    = 0x08;
    gate->zero        = 0;
    gate->type_attr   = 0x8E;
    gate->offset_high = (uint16_t)(((uint32_t)keyboard_entry >> 16) & 0xFFFF);

    pic_unmask(1);
}