#ifndef RIGA_APP_NOTEPAD_H
#define RIGA_APP_NOTEPAD_H

#define NP_PROMPT_SAVEAS 2
#define NP_PROMPT_OPEN   3

typedef void (*np_prompt_fn)(int mode, const char *initial);
typedef void (*np_help_fn)(void);

void notepad_init(np_prompt_fn prompt, np_help_fn help);
void notepad_launch(void);
int  notepad_win(void);
void notepad_key(char kc);
void notepad_paste(const char *text);
void notepad_load(const char *name);
void notepad_save_as(const char *name);
int  notepad_escape(void);
int notepad_is_dirty(void);

#endif /* RIGA_APP_NOTEPAD_H */