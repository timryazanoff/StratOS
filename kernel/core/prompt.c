#include <types.h>
#include <graphics/wm.h>
#include <core/prompt.h>

static int prompt_mode = MODE_RUN;
static int run_open = 0;
static char run_buf[64];
static int run_len = 0;
static prompt_done_fn handlers[4] = { 0, 0, 0, 0 };

void prompt_set_handler(int mode, prompt_done_fn fn)
{
    if (mode >= MODE_RUN && mode <= MODE_OPEN) {
        handlers[mode] = fn;
    }
}

int prompt_is_open(void)
{
    return run_open;
}

void prompt_open(int mode, const char *title, const char *initial)
{
    prompt_mode = mode;
    run_open = 1;
    run_len = 0;
    run_buf[0] = 0;
    wm_run_open(title, initial);
}

static void prompt_execute(void)
{
    int mode = prompt_mode;

    wm_run_close();
    run_open = 0;
    prompt_mode = MODE_RUN;

    if (handlers[mode]) {
        handlers[mode](run_buf);
    }

    run_len = 0;
    run_buf[0] = 0;
}

void prompt_close(void)
{
    if (!run_open) return;
    wm_run_close();
    run_open = 0;
    run_len = 0;
    run_buf[0] = 0;
    prompt_mode = MODE_RUN;
}

int prompt_key(char kc)
{
    if (!run_open) return 0;

    if (kc == 8) {
        if (run_len > 0) {
            run_len--;
            run_buf[run_len] = 0;
            wm_run_set_text(run_buf);
        }
        return 1;
    }
    if (kc == '\n') {
        prompt_execute();
        return 1;
    }
    if (kc >= ' ' && run_len < 60) {
        run_buf[run_len++] = kc;
        run_buf[run_len] = 0;
        wm_run_set_text(run_buf);
    }
    return 1;
}

int prompt_click(int x, int y)
{
    if (!run_open) return 0;
    if (wm_run_ok_at(x, y)) {
        prompt_execute();
    } else {
        prompt_close();
    }
    return 1;
}