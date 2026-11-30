#ifndef RIGA_APP_CONTROL_H
#define RIGA_APP_CONTROL_H

#include <types.h>

/* Settings state (DESKTOP.CFG) is owned by the Control Panel */
uint8_t ctl_desk_col(void);
int     ctl_watermark(void);
int     ctl_saver_on(void);
int     ctl_saver_timeout(void);
int     ctl_sfx_on(void);
void    ctl_settings_load(void);

/* main registers its idle-counter reset so unchecking SAVER behaves as before */
void control_init(void (*idle_reset)(void));
void control_launch(void);
int  control_button_hit(int id);

#endif /* RIGA_APP_CONTROL_H */