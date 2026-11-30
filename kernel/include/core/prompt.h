#ifndef RIGA_CORE_PROMPT_H
#define RIGA_CORE_PROMPT_H

/* The four lives of the prompt box */
#define MODE_RUN    0
#define MODE_RENAME 1
#define MODE_SAVEAS 2
#define MODE_OPEN   3

typedef void (*prompt_done_fn)(const char *text);

void prompt_set_handler(int mode, prompt_done_fn fn);
void prompt_open(int mode, const char *title, const char *initial);
int  prompt_is_open(void);
int  prompt_key(char kc);        /* 1 = consumed (modal typing) */
int  prompt_click(int x, int y); /* 1 = consumed */
void prompt_close(void);

#endif /* RIGA_CORE_PROMPT_H */