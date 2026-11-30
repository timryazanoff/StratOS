#ifndef WELCOME_H
#define WELCOME_H

void welcome_launch(void);       /* Called at boot, respects "don't show" pref */
void welcome_force_launch(void); /* Called manually from Start Menu, always opens */
int welcome_handle_button(int id);

#endif /* WELCOME_H */