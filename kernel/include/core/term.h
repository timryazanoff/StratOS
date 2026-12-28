#ifndef RIGA_APP_TERM_H
#define RIGA_APP_TERM_H

#include <api/tapioca/tapioca.h>

void term_handle_char(char c);
int  term_window(void);
int  term_create(int x, int y);
int  term_copy_sel(char *dst, int max);

#endif /* RIGA_APP_TERM_H */