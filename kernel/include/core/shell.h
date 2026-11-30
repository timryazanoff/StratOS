#ifndef RIGA_SHELL_H
#define RIGA_SHELL_H

extern int shell_active;

/* Enter the shell: prints banner and prompt, then waits on interrupts */
void shell_run(void);

/* Called by the keyboard driver with a completed command line */
void shell_process_input(char *input);

/* Draws the prompt */
void shell_print_prompt(void);

#endif /* RIGA_SHELL_H */