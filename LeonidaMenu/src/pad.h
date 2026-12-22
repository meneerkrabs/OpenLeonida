#ifndef LEONIDA_PAD_H
#define LEONIDA_PAD_H

#include "types.h"

double num_of(uintptr_t object, const void* movie, uintptr_t name);
void go(int32_t page, int32_t selection);
int pad_enter(const MenuItem* item, int source, int row);
void run_action(const MenuItem* item);
void change(const MenuItem* item, int32_t direction);

static inline void pad_reset_preview(int32_t values[7])
{
	static const int32_t defaults[] = {0, 1, 50, 25, 0, 1, 0};
	for (unsigned i = 0; i < 7; ++i) values[i] = defaults[i];
}
int pad_hook(int handle, uint32_t* pad);
bool pad_confirming_delete(void);

/* Last raw button word seen by the pad hook (pad.c). Read by tick-side modules such as self_noclip.c. */
extern uint32_t g_padButtons;

#endif
