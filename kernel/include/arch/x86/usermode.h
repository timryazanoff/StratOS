#ifndef RIGA_USERMODE_H
#define RIGA_USERMODE_H

#include <types.h>

extern uint32_t usermode_entry_point;
extern uint32_t usermode_stack_pointer;

void enter_usermode(uint32_t entry_point, uint32_t stack_pointer);

#endif