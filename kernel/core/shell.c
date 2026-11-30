#include <core/shell.h>
#include <core/exec.h>
#include <graphics/framebuffer.h>
#include <graphics/gfx_text.h>

int shell_active = 0;

/* ---------- Case-Insensitive String Helpers ---------- */
static int str_ieq(const char *a, const char *b)
{
    while (*a && *b) {
        char ca = *a;
        char cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == *b;
}

static int starts_with_ci(const char *s, const char *prefix)
{
    while (*prefix) {
        char cs = *s;
        char cp = *prefix;
        if (cs >= 'A' && cs <= 'Z') cs += 32;
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        if (cs != cp) return 0;
        s++; prefix++;
    }
    return 1;
}

/* ---------- Program execution ---------- */
static rex_services_t shell_services = {
    gfx_write_string,
    gfx_putchar,
    gfx_set_color
};

static void exec_program(const char *name)
{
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
void shell_print_prompt(void)
{
    gfx_set_color(FB_YELLOW, FB_BLACK);
    gfx_write_string("riga> ");
    gfx_set_color(FB_WHITE, FB_BLACK);
}

/* Temporary stub until gfx_text.o links correctly */
void __attribute__((weak)) gfx_text_init(void) { }

/* ---------- Keyboard driver hands us a finished line ---------- */
void shell_process_input(char *input)
{
    if (!input || input[0] == 0) {
        return;
    }
    if (str_ieq(input, "help")) {
        gfx_write_string("Commands:\n");
        gfx_write_string("  help          - show this list\n");
        gfx_write_string("  run <file>    - load and execute a REXF program\n");
        gfx_write_string("  clear         - clear the screen\n");
        gfx_write_string("  halt          - stop the system\n");
    } else if (str_ieq(input, "clear")) {
        fb_clear(FB_BLACK);
        gfx_text_init();
    } else if (str_ieq(input, "halt")) {
        gfx_set_color(FB_LIGHT_RED, FB_BLACK);
        gfx_write_string("Goodbye.\n");
        gfx_set_color(FB_WHITE, FB_BLACK);
        for (;;) {
            __asm__("hlt");
        }
    } else if (starts_with_ci(input, "run ")) {
        exec_program(input + 4);
    } else {
        gfx_write_string("Unknown command: ");
        gfx_write_string(input);
        gfx_write_string("\n");
    }
}

/* ---------- Shell entry ---------- */
void shell_run(void)
{
    shell_active = 1;
    gfx_set_color(FB_LIGHT_CYAN, FB_BLACK);
    gfx_write_string("RIGA shell v1.0\n");
    gfx_set_color(FB_WHITE, FB_BLACK);
    gfx_write_string("Type 'help' for a list of commands.\n");
    shell_print_prompt();

    /* Let the keyboard interrupts in, then sleep between keys */
    __asm__ volatile("sti");
    for (;;) {
        __asm__("hlt");
    }
}