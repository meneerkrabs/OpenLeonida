#ifndef LEONIDA_PAD_H
#define LEONIDA_PAD_H

#include "types.h"

double num_of(uintptr_t object, const void* movie, uintptr_t name);
void go(int32_t page, int32_t selection);
int pad_enter(const MenuItem* item, int source, int row);
void run_action(const MenuItem* item);
void change(const MenuItem* item, int32_t direction);
int pad_hook(int handle, uint32_t* pad);

/* Last raw button word seen by the pad hook (pad.c). Read by tick-side modules such as self_noclip.c. */
extern uint32_t g_padButtons;

#endif
