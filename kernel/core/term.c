#include <core/term.h>
#include <core/exec.h>
#include <core/sched.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include <fs/pen.h>
#include <mm/memory.h>
#include <mm/pmm.h>

#define TERM_MAXC 128
#define TERM_MAXR 64

extern volatile uint32_t hog_counter;

static char grid[TERM_MAXR][TERM_MAXC];
static int cur_row = 0;
static int cur_col = 0;
static int term_win = -1;
static char line_buf[TERM_MAXC + 2];
static int line_len = 0;

/* Mouse selection state (grid coordinates) */
static int sel_active = 0;
static int sel_pen_down = 0;
static int sel_ar = 0, sel_ac = 0;   /* anchor */
static int sel_r = 0, sel_c = 0;     /* current */

/* Last painted viewport, for input mapping */
static int vp_cols = 60, vp_rows = 24, vp_start = 0;

/* ---------- Buffer mechanics ---------- */
static void term_scroll(void)
{
    int r, c;
    for (r = 0; r < TERM_MAXR - 1; r++) {
        for (c = 0; c < TERM_MAXC; c++) {
            grid[r][c] = grid[r + 1][c];
        }
    }
    for (c = 0; c < TERM_MAXC; c++) {
        grid[TERM_MAXR - 1][c] = ' ';
    }
}

static void term_putc(char c)
{
    if (c == '\n') {
        cur_col = 0;
        cur_row++;
        if (cur_row >= TERM_MAXR) {
            cur_row = TERM_MAXR - 1;
            term_scroll();
        }
        return;
    }
    if (c == '\b') {
        if (cur_col > 0) {
            cur_col--;
        }
        return;
    }
    if (c < ' ') {
        return;
    }
    grid[cur_row][cur_col] = c;
    cur_col++;
    if (cur_col >= TERM_MAXC) {
        cur_col = 0;
        cur_row++;
        if (cur_row >= TERM_MAXR) {
            cur_row = TERM_MAXR - 1;
            term_scroll();
        }
    }
}

static void term_write_string(const char *s)
{
    while (*s) {
        term_putc(*s);
        s++;
    }
}

static void term_set_color(uint8_t fg, uint8_t bg)
{
    (void)fg;
    (void)bg;
}

static void term_clear(void)
{
    int r, c;
    for (r = 0; r < TERM_MAXR; r++) {
        for (c = 0; c < TERM_MAXC; c++) {
            grid[r][c] = ' ';
        }
    }
    cur_row = 0;
    cur_col = 0;
    sel_active = 0;
}

static void term_prompt(void)
{
    char cwd[64];
    pen_get_cwd(cwd, sizeof(cwd));
    term_write_string(cwd);
    term_write_string("> ");
}

/* ---------- Selection helpers ---------- */
static void sel_norm(int *r0, int *c0, int *r1, int *c1)
{
    if (sel_ar < sel_r || (sel_ar == sel_r && sel_ac <= sel_c)) {
        *r0 = sel_ar; *c0 = sel_ac; *r1 = sel_r; *c1 = sel_c;
    } else {
        *r0 = sel_r; *c0 = sel_c; *r1 = sel_ar; *c1 = sel_ac;
    }
}

static int sel_hit(int r, int c)
{
    int r0, c0, r1, c1;
    if (!sel_active) {
        return 0;
    }
    sel_norm(&r0, &c0, &r1, &c1);
    if (r < r0 || r > r1) {
        return 0;
    }
    if (r == r0 && c < c0) {
        return 0;
    }
    if (r == r1 && c > c1) {
        return 0;
    }
    return 1;
}

int term_copy_sel(char *dst, int max)
{
    int r0, c0, r1, c1, r, c, n = 0;
    if (!sel_active) {
        dst[0] = 0;
        return 0;
    }
    sel_norm(&r0, &c0, &r1, &c1);
    for (r = r0; r <= r1; r++) {
        int cs = (r == r0) ? c0 : 0;
        int ce = (r == r1) ? c1 : TERM_MAXC - 1;
        for (c = cs; c <= ce; c++) {
            if (n < max - 1) {
                dst[n++] = grid[r][c];
            }
        }
        if (r != r1 && n < max - 1) {
            dst[n++] = '\n';
        }
    }
    dst[n] = 0;
    return n;
}

/* ---------- Mouse selection input ---------- */
static void term_input(int win, int ev, int x, int y)
{
    int col, row;
    (void)win;
    col = (x - 2) / 6;
    row = vp_start + (y - 2) / 8;
    if (col < 0) col = 0;
    if (col >= vp_cols) col = vp_cols - 1;
    if (row < 0) row = 0;
    if (row > cur_row) row = cur_row;

    if (ev == WM_EV_DOWN) {
        sel_pen_down = 1;
        sel_active = 1;
        sel_ar = row; sel_ac = col;
        sel_r = row; sel_c = col;
        wm_touch(term_win);
    } else if (ev == WM_EV_MOVE) {
        if (!sel_pen_down) {
            return;
        }
        if (row != sel_r || col != sel_c) {
            sel_r = row;
            sel_c = col;
            wm_touch(term_win);
        }
    } else if (ev == WM_EV_UP) {
        sel_pen_down = 0;
    }
}

/* ---------- Content painter: live slice with selection ---------- */
static void term_paint(int win, int x, int y, int w, int h)
{
    char one[2];
    int cols = (w - 4) / 6;
    int rows = (h - 4) / 8;
    int r, c, start;
    (void)win;
    if (cols > TERM_MAXC) cols = TERM_MAXC;
    if (rows > TERM_MAXR) rows = TERM_MAXR;
    if (cols < 1) cols = 1;
    if (rows < 1) rows = 1;
    vp_cols = cols;
    vp_rows = rows;

    wm_fill_rect(x, y, w, h, FB_BLACK);

    start = cur_row + 1 - rows;
    if (start < 0) {
        start = 0;
    }
    vp_start = start;

    one[1] = 0;
    for (r = 0; r < rows; r++) {
        int src = start + r;
        for (c = 0; c < cols; c++) {
            char ch = grid[src][c];
            if (sel_hit(src, c)) {
                wm_fill_rect(x + 2 + c * 6, y + 2 + r * 8, 6, 8, FB_BLUE);
                one[0] = ch;
                wm_draw_text(x + 2 + c * 6, y + 2 + r * 8, one, FB_WHITE);
            } else if (ch != ' ') {
                one[0] = ch;
                wm_draw_text(x + 2 + c * 6, y + 2 + r * 8, one, FB_LIGHT_GREEN);
            }
        }
    }
}

/* ---------- Formatting helpers ---------- */
static void term_u32_str(uint32_t v, char *buf)
{
    char tmp[12];
    int i = 0, n = 0;
    if (v == 0) buf[n++] = '0';
    while (v) {
        tmp[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
}

/* Label (padded to 20 chars by the caller) + right-aligned value + unit. */
static void term_kv(const char *label, uint32_t v, const char *unit)
{
    char num[12];
    int len = 0, pad;
    term_u32_str(v, num);
    while (num[len]) len++;
    term_write_string(label);
    for (pad = len; pad < 8; pad++) term_putc(' ');
    term_write_string(num);
    if (unit) {
        term_putc(' ');
        term_write_string(unit);
    }
    term_putc('\n');
}

/* ---------- Commands ---------- */

/* Case-insensitive string comparison */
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

static int starts_with_ci(const char *s, const char *p)
{
    while (*p) {
        char cs = *s;
        char cp = *p;
        if (cs >= 'A' && cs <= 'Z') cs += 32;
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        if (cs != cp) return 0;
        s++; p++;
    }
    return 1;
}

/* MEM: base / extended split derived from the E820 map. */
static void term_cmd_mem(void)
{
    memory_map_entry_t *map = memory_get_map();
    uint32_t n = memory_get_map_count();
    uint64_t base_bytes = 0, ext_bytes = 0, tot_bytes = 0;
    uint32_t i, total_pages, free_pages;
    const uint64_t ONE_MB = 0x100000ULL;

    if (!map || n == 0) {
        term_write_string("mem: no memory map available\n");
        return;
    }

    for (i = 0; i < n; i++) {
        uint64_t b, len, end;
        if (map[i].type != MEMORY_TYPE_USABLE) continue;
        len = map[i].length;
        if (len == 0) continue;
        b = map[i].base;
        end = b + len;

        if (b < ONE_MB) {
            uint64_t lo_end = (end < ONE_MB) ? end : ONE_MB;
            if (lo_end > b) base_bytes += (lo_end - b);
        }
        if (end > ONE_MB) {
            uint64_t hi_start = (b > ONE_MB) ? b : ONE_MB;
            if (end > hi_start) ext_bytes += (end - hi_start);
        }
        tot_bytes += len;
    }

    term_write_string("Memory report\n");
    term_kv("  Base memory     : ", (uint32_t)(base_bytes >> 10), "KB");
    term_kv("  Extended memory : ", (uint32_t)(ext_bytes  >> 10), "KB");
    term_kv("  Total usable    : ", (uint32_t)(tot_bytes  >> 10), "KB");

    total_pages = pmm_get_total_page_count();
    free_pages  = pmm_get_free_page_count();
    term_kv("  PMM total pages : ", total_pages, "(4 KB each)");
    term_kv("  PMM free pages  : ", free_pages, 0);
    term_kv("  PMM managed     : ", total_pages * 4u, "KB");
}

/* TASKS: read-only walk of the scheduler's slots. */
static void term_cmd_tasks(void)
{
    int i, live = 0, state;
    char name[20];
    char num[12];
    term_write_string("ID  STATE    NAME\n");
    for (i = 0; i < MAX_TASKS; i++) {
        if (!sched_get_task(i, name, sizeof(name), &state)) continue;
        live++;
        term_u32_str((uint32_t)i, num);
        if (i < 10) term_putc(' ');
        term_write_string(num);
        term_write_string("  ");
        switch (state) {
            case TASK_RUNNING: term_write_string("RUNNING  "); break;
            case TASK_READY:   term_write_string("READY    "); break;
            case TASK_DEAD:    term_write_string("DEAD     "); break;
            default:           term_write_string("UNKNOWN  "); break;
        }
        term_write_string(name[0] ? name : "(unnamed)");
        term_putc('\n');
    }
    if (live == 0) {
        term_write_string("(no live tasks)\n");
        return;
    }
    term_u32_str((uint32_t)live, num);
    term_write_string(num);
    term_write_string(live == 1 ? " task\n" : " tasks\n");
}

static rex_services_t term_services = {
    term_write_string,
    term_putc,
    term_set_color
};

int term_run(const char *name)
{
    rex_program_t prog;
    term_write_string("Loading: ");
    term_write_string(name);
    term_write_string("\n");
    if (rex_load(name, &prog) != 0) {
        term_write_string("[FAIL] could not load program\n");
        return -1;
    }
    rex_execute(&prog, &term_services);
    rex_unload(&prog);
    term_write_string("[OK] program finished\n");
    return 0;
}

static void term_dispatch(const char *cmd)
{
    if (cmd[0] == 0) {
        return;
    }
    if (str_ieq(cmd, "help")) {
        term_write_string("Commands:\n");
        term_write_string("  help          - show this list\n");
        term_write_string("  pwd           - print working directory\n");
        term_write_string("  cd <dir>      - change directory\n");
        term_write_string("  mkdir <name>  - create directory\n");
        term_write_string("  dir / ls      - list files and folders\n");
        term_write_string("  cat <file>    - print file contents\n");
        term_write_string("  rm <file>     - delete a file\n");
        term_write_string("  touch <file>  - create an empty file\n");
        term_write_string("  run <file>    - execute a REXF program\n");
        term_write_string("  mem           - base / extended memory report\n");
        term_write_string("  tasks         - list kernel tasks\n");
        term_write_string("  clear         - clear the terminal\n");
        term_write_string("  about         - about this OS\n");
    }
    else if (str_ieq(cmd, "clear")) {
        term_clear();
    }
    else if (str_ieq(cmd, "about")) {
        term_write_string("StratOS - born as CODENAME RIGA\n");
        term_write_string("A hobby OS from sector zero\n");
    }
    else if (str_ieq(cmd, "mem")) {
        term_cmd_mem();
    }
    else if (str_ieq(cmd, "tasks")) {
        term_cmd_tasks();
    }
    else if (str_ieq(cmd, "pwd")) {
        char cwd[64];
        pen_get_cwd(cwd, sizeof(cwd));
        term_write_string(cwd);
        term_write_string("\n");
    }
    else if (starts_with_ci(cmd, "cd ")) {
        const char *arg = cmd + 3;
        while (*arg == ' ') arg++;
        if (*arg == 0) {
            term_write_string("cd: missing directory\n");
        } else {
            if (pen_chdir(arg) == 0) {
                char cwd[64];
                pen_get_cwd(cwd, sizeof(cwd));
                term_write_string("Changed to: ");
                term_write_string(cwd);
                term_write_string("\n");
            } else {
                term_write_string("cd: no such directory\n");
            }
        }
    }
    else if (starts_with_ci(cmd, "mkdir ")) {
        const char *arg = cmd + 6;
        while (*arg == ' ') arg++;
        if (*arg == 0) {
            term_write_string("mkdir: missing name\n");
        } else {
            if (pen_mkdir(arg) == 0) {
                term_write_string("Directory created\n");
            } else {
                term_write_string("mkdir: failed to create\n");
            }
        }
    }
    else if (str_ieq(cmd, "dir") || str_ieq(cmd, "ls")) {
        char names[32][13];
        uint8_t attrs[32];
        char dummy_lfn[32][64];
        int n = pen_dir(names, dummy_lfn, attrs, 32);
        int i;
        if (n == 0) {
            term_write_string("(empty)\n");
        }
        for (i = 0; i < n; i++) {
            if (attrs[i] & 0x10) { /* PEN_ATTR_DIRECTORY */
                term_write_string("  [DIR] ");
            } else {
                term_write_string("        ");
            }
            term_write_string(names[i]);
            term_write_string("\n");
        }
    }
    else if (starts_with_ci(cmd, "cat ")) {
        const char *name = cmd + 4;
        while (*name == ' ') name++;
        if (*name == 0) {
            term_write_string("cat: missing file name\n");
        } else {
            uint8_t buf[4096];
            int n = pen_read_file(name, buf, sizeof(buf) - 1);
            if (n < 0) {
                term_write_string("cat: could not read file\n");
            } else {
                buf[n] = 0;
                term_write_string((const char *)buf);
                if (n > 0 && buf[n-1] != '\n') {
                    term_write_string("\n");
                }
            }
        }
    }
    else if (starts_with_ci(cmd, "rm ")) {
        const char *name = cmd + 3;
        while (*name == ' ') name++;
        if (*name == 0) {
            term_write_string("rm: missing file name\n");
        } else {
            if (pen_delete_file(name) == 0) {
                term_write_string("removed\n");
            } else {
                term_write_string("rm: failed to remove\n");
            }
        }
    }
    else if (starts_with_ci(cmd, "touch ")) {
        const char *name = cmd + 6;
        while (*name == ' ') name++;
        if (*name == 0) {
            term_write_string("touch: missing file name\n");
        } else {
            if (pen_write_file(name, (const uint8_t *)"", 0) == 0) {
                term_write_string("created\n");
            } else {
                term_write_string("touch: failed to create\n");
            }
        }
    }
    else if (starts_with_ci(cmd, "run ")) {
        const char *name = cmd + 4;
        while (*name == ' ') name++;
        if (*name == 0) {
            term_write_string("run: missing file name\n");
        } else {
            term_run(name);
        }
    }
    else {
        term_write_string("Unknown command: ");
        term_write_string(cmd);
        term_write_string("\n");
    }
}

/* ---------- Input ---------- */
void term_handle_char(char c)
{
    if (term_window() < 0) {
        return;
    }
    if (c == '\n' || c == '\r') {
        term_putc('\n');
        line_buf[line_len] = 0;
        term_dispatch(line_buf);
        line_len = 0;
        term_prompt();
    } else if (c == 8) {
        if (line_len > 0) {
            line_len--;
            term_putc('\b');
            term_putc(' ');
            term_putc('\b');
        }
    } else if (c >= ' ') {
        if (line_len < TERM_MAXC) {
            line_buf[line_len++] = c;
            term_putc(c);
        }
    }
    wm_touch(term_win);
}

/* ---------- Creation ---------- */
int term_create(int x, int y)
{
    int w = 60 * 6 + 8;
    int h = 24 * 8 + WM_TITLE_HEIGHT + 8;
    term_clear();
    term_win = wm_create_window("Terminal", x, y, w, h);
    if (term_win < 0) {
        return -1;
    }
    wm_set_content_handler(term_win, term_paint);
    wm_set_input_handler(term_win, term_input);
    term_write_string("StratOS terminal\n");
    term_write_string("Type 'help' for commands\n");
    term_write_string("\n");
    term_prompt();
    wm_touch(term_win);
    return term_win;
}

int term_window(void)
{
    if (term_win >= 0 && !wm_window_alive(term_win)) {
        term_win = -1;
    }
    return term_win;
}