#ifndef LEONIDA_FUN_PED_EFFECTS_H
#define LEONIDA_FUN_PED_EFFECTS_H

#include <stdint.h>

/* Script thread only. For action 45, page FUN_MENU_NEARBY_PAGE (or v0.6 210),
 * args 5, 6 and 9: returns 1 if at least one ped received the effect call,
 * 0 on failure (failure sound) or unsupported row (no sound). */
int fun_ped_effects_action(int32_t page, uint8_t action, int32_t arg);

/* Script tick: Jump-around, Everyone flees and deferred fire checks. */
void fun_ped_effects_tick(void);

#endif
