#include <core/shell.h>
#include <core/exec.h>
#include <core/timer.h>
#include <hal/audio.h>
#include <hal/input.h>
#include <graphics/framebuffer.h>
#include <graphics/gfx_text.h>

int shell_active = 0;

/* ---------- Case-Insensitive String Helpers ---------- */
static int str_ieq(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == *b;
}

static int starts_with_ci(const char *s, const char *prefix) {
    while (*prefix) {
        char cs = *s, cp = *prefix;
        if (cs >= 'A' && cs <= 'Z') cs += 32;
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        if (cs != cp) return 0;
        s++; prefix++;
    }
    return 1;
}

/* ---------- Program execution ---------- */
static rex_services_t shell_services = {
    gfx_write_string, gfx_putchar, gfx_set_color
};

static void exec_program(const char *name) {
    rex_program_t prog;
    if (rex_load(name, &prog) != 0) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("[FAIL] Could not load program.\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        return;
    }
    rex_execute(&prog, &shell_services);
    rex_unload(&prog);
    gfx_set_color(FB_LIGHT_GREEN, FB_BLACK);
    gfx_write_string("[OK] Program finished and unloaded.\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
}

/* ---------- Prompt ---------- */
void shell_print_prompt(void) {
    gfx_set_color(FB_YELLOW, FB_BLACK);
    gfx_write_string("riga> ");
    gfx_set_color(FB_WHITE, FB_BLACK);
}

void __attribute__((weak)) gfx_text_init(void) { }

/* ---------- Integer to String Helper ---------- */
static void uint_to_str(uint32_t v, char *buf) {
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { tmp[i++] = (char)('0' + v % 10); v /= 10; }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

/* ---------- Keyboard driver hands us a finished line ---------- */
void shell_process_input(char *input) {
    if (!input || input[0] == 0) return;

    if (str_ieq(input, "help")) {
        gfx_write_string("Commands:\n");
        gfx_write_string("  help          - show this list\n");
        gfx_write_string("  sysinfo       - display system telemetry\n");
        gfx_write_string("  run <file>    - load and execute a REXF program\n");
        gfx_write_string("  clear         - clear the screen\n");
        gfx_write_string("  halt          - stop the system\n");
    } 
    else if (str_ieq(input, "sysinfo")) {
        gfx_set_color(FB_LIGHT_CYAN, FB_BLACK);
        gfx_write_string("=== StratOS System Telemetry ===\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        
        char buf[32];
        
        /* 1. Uptime */
        gfx_write_string("Uptime: ");
        uint_to_str(timer_get_seconds(), buf);
        gfx_write_string(buf);
        gfx_write_string(" seconds\n");

        /* 2. Audio HAL */
        gfx_write_string("Audio Backend: ");
        gfx_write_string(hal_audio_get_name());
        gfx_write_string("\n");

        /* 3. Input HAL */
        gfx_write_string("Input Events Captured: ");
        uint_to_str(hal_input_get_stats(), buf);
        gfx_write_string(buf);
        gfx_write_string("\n");
    }
    else if (str_ieq(input, "clear")) {
        fb_clear(FB_BLACK);
        gfx_text_init();
    } 
    else if (str_ieq(input, "halt")) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("Goodbye.\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        for (;;) { __asm__("hlt"); }
    } 
    else if (starts_with_ci(input, "run ")) {
        exec_program(input + 4);
    } 
    else {
        gfx_write_string("Unknown command: ");
        gfx_write_string(input);
        gfx_write_string("\n");
    }
}

/* ---------- Shell entry ---------- */
void shell_run(void) {
    shell_active = 1;
    gfx_set_color(FB_LIGHT_CYAN, FB_BLACK);
    gfx_write_string("RIGA shell v1.1 (HAL Telemetry Online)\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
    gfx_write_string("Type 'help' for a list of commands.\n");
    shell_print_prompt();
    __asm__ volatile("sti");
    for (;;) { __asm__("hlt"); }
}