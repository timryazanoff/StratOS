#include <core/dr_no.h>
#include <types.h>
#include <graphics/framebuffer.h>
#include <graphics/font5x7.h>
#include <arch/x86/idt.h>

/* ==========================================
 * THE CPU STATE SNAPSHOT
 * ========================================== */
typedef struct {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax; /* Pushed by pusha */
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags, useresp, ss;
} dr_no_regs_t;


/* Forward declaration for the assembly stub */
void dr_no_fatal_handler(dr_no_regs_t *regs);

/* ==========================================
 * x86 ASSEMBLY STUBS (The Trap)
 * ========================================== */
__attribute__((naked)) void dr_no_common_stub(void) {
    __asm__ volatile(
        "pusha\n\t"             /* Push EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI */
        "push %ds\n\t"
        "push %es\n\t"
        "push %fs\n\t"
        "push %gs\n\t"
        "mov $0x10, %ax\n\t"    /* Load Kernel Data Segment */
        "mov %ax, %ds\n\t"
        "mov %ax, %es\n\t"
        "mov %ax, %fs\n\t"
        "mov %ax, %gs\n\t"
        "push %esp\n\t"         /* Push pointer to dr_no_regs_t */
        "call dr_no_fatal_handler\n\t"
        "add $4, %esp\n\t"      /* Clean up the pointer */
        "pop %gs\n\t"
        "pop %fs\n\t"
        "pop %es\n\t"
        "pop %ds\n\t"
        "popa\n\t"
        "add $8, %esp\n\t"      /* Clean up int_no and err_code */
        "iret\n\t"
    );
}

__attribute__((naked)) void isr13_stub(void) {
    __asm__ volatile(
        "push $13\n\t"          /* General Protection Fault */
        "jmp dr_no_common_stub\n\t"
    );
}

__attribute__((naked)) void isr14_stub(void) {
    __asm__ volatile(
        "push $14\n\t"          /* Page Fault */
        "jmp dr_no_common_stub\n\t"
    );
}

/* ==========================================
 * BARE-METAL UI RENDERER (The Cinematic Freeze)
 * ========================================== */
static void draw_hex(uint32_t x, uint32_t y, uint32_t val, uint8_t scale, uint8_t col) {
    char buf[11];
    buf[0] = '0'; buf[1] = 'x';
    for (int i = 9; i >= 2; i--) {
        buf[i] = "0123456789ABCDEF"[val & 0xF];
        val >>= 4;
    }
    buf[10] = 0;
    font5x7_draw_string(x, y, buf, scale, col);
}

static void dr_no_render(dr_no_regs_t *regs) {
    /* 1. Kill the lights */
    fb_clear(FB_BLACK);

    int cx = FB_WIDTH / 2;
    
    /* 2. The Title */
    font5x7_draw_string(cx - 120, 60, "DR. NO", 6, FB_RED);
    
    /* 3. The Suave Greeting */
    font5x7_draw_string(40, 140, "I'm afraid your kernel has made a fatal misstep.", 2, FB_WHITE);
    font5x7_draw_string(40, 170, "The silicon has been silenced to protect the integrity of the system.", 1, FB_LIGHT_GREY);
    
    /* 4. The Diagnosis */
    int ty = 220;
    if (regs->int_no == 14) {
        font5x7_draw_string(40, ty, "Exception: Page Fault (0x0E)", 2, FB_YELLOW);
        ty += 30;
        font5x7_draw_string(40, ty, "Dr. No's Analysis:", 1, FB_LIGHT_GREY); ty += 16;
        
        if (regs->err_code & 0x1) font5x7_draw_string(60, ty, "- Protection violation (Page was present).", 1, FB_WHITE);
        else font5x7_draw_string(60, ty, "- Missing page (Page was not present).", 1, FB_WHITE);
        ty += 14;
        
        if (regs->err_code & 0x2) font5x7_draw_string(60, ty, "- Write operation.", 1, FB_WHITE);
        else font5x7_draw_string(60, ty, "- Read operation.", 1, FB_WHITE);
        ty += 14;
        
        if (regs->err_code & 0x4) font5x7_draw_string(60, ty, "- User mode (Ring 3).", 1, FB_WHITE);
        else font5x7_draw_string(60, ty, "- Kernel mode (Ring 0).", 1, FB_WHITE);
        ty += 24;
    } else {
        font5x7_draw_string(40, ty, "Exception: General Protection Fault (0x0D)", 2, FB_YELLOW);
        ty += 30;
    }

    /* 5. The Telemetry (Registers) */
    font5x7_draw_string(40, ty, "Crime Scene Telemetry:", 1, FB_LIGHT_GREY); ty += 20;
    
    font5x7_draw_string(60, ty, "EIP:", 1, FB_DARK_GREY); draw_hex(100, ty, regs->eip, 1, FB_GREEN);
    font5x7_draw_string(260, ty, "ESP:", 1, FB_DARK_GREY); draw_hex(300, ty, regs->esp, 1, FB_GREEN);
    ty += 16;
    
    font5x7_draw_string(60, ty, "ERR:", 1, FB_DARK_GREY); draw_hex(100, ty, regs->err_code, 1, FB_GREEN);
    font5x7_draw_string(260, ty, "EFLAGS:", 1, FB_DARK_GREY); draw_hex(320, ty, regs->eflags, 1, FB_GREEN);
    ty += 30;

    /* 6. The Final Word */
    font5x7_draw_string(40, 420, "System Halted. Press the RESET button on your machine to continue.", 1, FB_DARK_GREY);
    
    fb_flush();
}

/* ==========================================
 * THE C HANDLER (The Interrogation)
 * ========================================== */
void dr_no_fatal_handler(dr_no_regs_t *regs) {
    /* Disable interrupts immediately */
    __asm__ volatile("cli");
    
    /* Render the cinematic crash screen */
    dr_no_render(regs);
    
    /* Infinite loop. The system is dead. */
    for (;;) {
        __asm__ volatile("hlt");
    }
}

/* ==========================================
 * INITIALIZATION (Arming the Trap)
 * ========================================== */
void dr_no_init(void) {
    /* Hook ISR 13 (#GP) and ISR 14 (#PF) */
    /* Note: We use idt_set_gate_user because the x86 CPU ignores the DPL 
       (Ring level) for hardware exceptions like Page Faults and GPFs. 
       It will route the crash directly to Dr. No safely. */
    idt_set_gate_user(13, (uint32_t)isr13_stub, 0x08);
    idt_set_gate_user(14, (uint32_t)isr14_stub, 0x08);
}