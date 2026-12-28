#ifndef TASKMANAGER_H
#define TASKMANAGER_H

#include <api/tapioca/tapioca.h>

void taskmanager_launch(void);
void taskmanager_tick(void);
int taskmanager_handle_button(int id);

#endif /* TASKMANAGER_H */