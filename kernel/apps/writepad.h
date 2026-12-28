#ifndef WRITEPAD_H
#define WRITEPAD_H

#include <api/tapioca/tapioca.h>

#define WP_MODE_SAVE 5
#define WP_MODE_OPEN 6

typedef void (*wp_prompt_fn)(int mode, const char *initial);

void writepad_init(wp_prompt_fn prompt);
void writepad_launch(void);
strat_win_t writepad_win(void); 
void writepad_save(const char *filename);
void writepad_load(const char *filename);

void writepad_select_all(void);
int writepad_copy(char *buf, int cap);
void writepad_cut(char *buf, int cap);
void writepad_paste(const char *text);

#endif /* WRITEPAD_H */