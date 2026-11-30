#ifndef RIGA_TERM_H
#define RIGA_TERM_H

#include <types.h>

/* Create the TERMINAL window; returns its window id */
int  term_create(int x, int y);

int  term_run(const char *name);

/* Feed one input character (main-loop context only) */
void term_handle_char(char c);

/* The terminal's window id, or -1 */
int  term_window(void);

int  term_copy_sel(char *dst, int max);   /* copies the mouse selection */

#endif /* RIGA_TERM_H */