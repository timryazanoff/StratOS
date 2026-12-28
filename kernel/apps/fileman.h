#ifndef RIGA_APP_FILEMAN_H
#define RIGA_APP_FILEMAN_H

#include <api/tapioca/tapioca.h>

#define FM_PROMPT_RENAME 1
typedef void (*fm_prompt_fn)(int mode, const char *initial);
typedef void (*fm_quit_fn)(void);

void fileman_init(fm_prompt_fn prompt, fm_quit_fn quit);
void fileman_launch(void);
strat_win_t fileman_win(void);
int  fileman_button_hit(int id);
int  fileman_right_click(int x, int y);
void fileman_ctx_action(int item);
void fileman_rename_to(const char *newname);

#endif /* RIGA_APP_FILEMAN_H */