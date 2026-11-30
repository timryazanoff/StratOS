#ifndef RIGA_MEDIAPLAYER_H
#define RIGA_MEDIAPLAYER_H

void mediaplayer_launch(const char *filename);
void mediaplayer_tick(void);
int  mediaplayer_handle_button(int id);

#endif