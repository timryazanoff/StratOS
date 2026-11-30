#ifndef WRITEPAD_H
#define WRITEPAD_H

#define WP_MODE_SAVE 5
#define WP_MODE_OPEN 6

typedef void (*wp_prompt_fn)(int mode, const char *initial);

void writepad_init(wp_prompt_fn prompt);
void writepad_launch(void);
int writepad_win(void); /* Safe getter for the window ID */
void writepad_save(const char *filename);
void writepad_load(const char *filename);

/* KEYBOARD SHORTCUTS & CLIPBOARD */
void writepad_select_all(void);
int writepad_copy(char *buf, int cap);
void writepad_cut(char *buf, int cap);
void writepad_paste(const char *text);

#endif /* WRITEPAD_H */