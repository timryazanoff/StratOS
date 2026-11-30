#include <types.h>
#include <graphics/wm.h>
#include <graphics/framebuffer.h>
#include "calc.h"

#define CALC_SCALE 10000LL

static int calc_win = -1;
static int calc_btn[20];
static char calc_entry[16];
static char calc_disp[24];
static long long calc_acc = 0;
static int calc_op = 0;
static int calc_new = 1;

static const char *calc_labels[20] = {
    "C", "+/-", "%", "/",
    "7", "8", "9", "*",
    "4", "5", "6", "-",
    "1", "2", "3", "+",
    "0", ".", "=", "B"
};

static long long calc_parse(const char *s)
{
    long long v = 0;
    long long scale = 1;
    int neg = 0, frac = 0, fd = 0, i = 0;

    if (s[i] == '-') { neg = 1; i++; }
    for (; s[i]; i++) {
        if (s[i] == '.') { frac = 1; continue; }
        if (s[i] < '0' || s[i] > '9') continue;
        if (!frac) {
            v = v * 10 + (s[i] - '0');
        } else if (fd < 4) {
            v = v * 10 + (s[i] - '0');
            fd++;
            scale *= 10;
        }
    }
    v *= (CALC_SCALE / scale);
    return neg ? -v : v;
}

static void calc_fmt(long long v, char *out)
{
    char tmp[24];
    long long ip, fp;
    int n = 0, i, j;

    if (v < 0) { out[n++] = '-'; v = -v; }
    ip = v / CALC_SCALE;
    fp = v % CALC_SCALE;
    j = 0;
    if (ip == 0) tmp[j++] = '0';
    while (ip) { tmp[j++] = (char)('0' + (int)(ip % 10)); ip /= 10; }
    for (i = j - 1; i >= 0; i--) out[n++] = tmp[i];
    if (fp) {
        out[n++] = '.';
        j = 0;
        for (i = 0; i < 4; i++) {
            fp *= 10;
            tmp[j++] = (char)('0' + (int)(fp / CALC_SCALE));
            fp %= CALC_SCALE;
        }
        while (j > 1 && tmp[j - 1] == '0') j--;
        for (i = 0; i < j; i++) out[n++] = tmp[i];
    }
    out[n] = 0;
}

static void calc_sync_disp(void)
{
    int i;
    if (calc_new) {
        calc_fmt(calc_acc, calc_disp);
    } else {
        for (i = 0; calc_entry[i] && i < 23; i++) calc_disp[i] = calc_entry[i];
        calc_disp[i] = 0;
    }
}

static void calc_clear(void)
{
    calc_entry[0] = 0;
    calc_disp[0] = '0';
    calc_disp[1] = 0;
    calc_acc = 0;
    calc_op = 0;
    calc_new = 1;
    wm_touch(calc_win);
}

static void calc_digit(char c)
{
    int l = 0;
    if (calc_new) { calc_entry[0] = 0; calc_new = 0; }
    while (calc_entry[l]) l++;
    if (l < 14) { calc_entry[l++] = c; calc_entry[l] = 0; }
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_dot(void)
{
    int l = 0;
    if (calc_new) { calc_entry[0] = '0'; calc_entry[1] = 0; calc_new = 0; }
    while (calc_entry[l]) {
        if (calc_entry[l] == '.') return;
        l++;
    }
    if (l < 14) { calc_entry[l++] = '.'; calc_entry[l] = 0; }
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_bs(void)
{
    int l = 0;
    if (calc_new) return;
    while (calc_entry[l]) l++;
    if (l > 0) {
        calc_entry[l - 1] = 0;
        if (l - 1 == 0) calc_new = 1;
    }
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_neg(void)
{
    int l = 0, i;
    while (calc_entry[l]) l++;
    if (calc_entry[0] == '-') {
        for (i = 0; calc_entry[i + 1]; i++) calc_entry[i] = calc_entry[i + 1];
        calc_entry[i] = 0;
    } else if (l < 14) {
        for (i = l; i >= 0; i--) calc_entry[i + 1] = calc_entry[i];
        calc_entry[0] = '-';
    }
    calc_new = 0;
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_pct(void)
{
    long long v = calc_parse(calc_entry) / 100;
    calc_fmt(v, calc_entry);
    calc_new = 0;
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_apply(void)
{
    long long b = calc_parse(calc_entry);
    long long r = b;

    if (calc_op == 1) r = calc_acc + b;
    else if (calc_op == 2) r = calc_acc - b;
    else if (calc_op == 3) r = calc_acc * b / CALC_SCALE;
    else if (calc_op == 4) {
        if (b == 0) {
            calc_disp[0] = 'E'; calc_disp[1] = 'R';
            calc_disp[2] = 'R'; calc_disp[3] = 0;
            calc_entry[0] = 0;
            calc_acc = 0;
            calc_op = 0;
            calc_new = 1;
            wm_touch(calc_win);
            return;
        }
        r = calc_acc * CALC_SCALE / b;
    }
    calc_acc = r;
    calc_fmt(r, calc_entry);
    calc_op = 0;
    calc_new = 1;
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_set_op(int op)
{
    if (!calc_new) {
        if (calc_op) calc_apply();
        else calc_acc = calc_parse(calc_entry);
    }
    calc_op = op;
    calc_new = 1;
    calc_sync_disp();
    wm_touch(calc_win);
}

static void calc_equals(void)
{
    if (calc_op) {
        calc_apply();
    } else {
        calc_acc = calc_parse(calc_entry);
        calc_new = 1;
        calc_sync_disp();
    }
    wm_touch(calc_win);
}

static void calc_paint(int win, int x, int y, int w, int h)
{
    int l = 0;
    (void)win;
    (void)h;
    wm_fill_rect(x, y, w, h, FB_LIGHT_GREY);
    wm_fill_rect(x + 6, y + 4, w - 12, 20, FB_WHITE);
    wm_fill_rect(x + 6, y + 4, w - 12, 1, FB_DARK_GREY);
    wm_fill_rect(x + 6, y + 4, 1, 20, FB_DARK_GREY);
    wm_fill_rect(x + 6, y + 23, w - 12, 1, FB_WHITE);
    wm_fill_rect(x + w - 7, y + 4, 1, 20, FB_WHITE);
    while (calc_disp[l]) l++;
    wm_draw_text(x + w - 10 - l * 6, y + 10, calc_disp, FB_BLACK);
}

static void calc_press(int i)
{
    switch (i) {
    case 0:  calc_clear();        break;
    case 1:  calc_neg();          break;
    case 2:  calc_pct();          break;
    case 3:  calc_set_op(4);      break;
    case 7:  calc_set_op(3);      break;
    case 11: calc_set_op(2);      break;
    case 15: calc_set_op(1);      break;
    case 17: calc_dot();          break;
    case 18: calc_equals();       break;
    case 19: calc_bs();           break;
    default: calc_digit(calc_labels[i][0]); break;
    }
}

void calc_launch(void)
{
    int r, c, i = 0;

    if (wm_window_alive(calc_win)) {
        wm_focus(calc_win);
        return;
    }
    calc_win = wm_create_window("CALC", 430, 60, 200, 236);
    wm_set_content_handler(calc_win, calc_paint);
    for (r = 0; r < 5; r++) {
        for (c = 0; c < 4; c++) {
            calc_btn[i] = wm_add_button(calc_win, 6 + c * 48, 46 + r * 34,
                                        44, 30, calc_labels[i]);
            i++;
        }
    }
    calc_clear();
}

int calc_button_hit(int id)
{
    int i;

    if (calc_win < 0) return 0;
    for (i = 0; i < 20; i++) {
        if (id == calc_btn[i]) {
            calc_press(i);
            return 1;
        }
    }
    return 0;
}