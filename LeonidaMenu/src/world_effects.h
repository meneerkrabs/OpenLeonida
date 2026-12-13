#ifndef OL_WORLD_EFFECTS_H
#define OL_WORLD_EFFECTS_H
#include <stdint.h>

/* Pad side: claim only Stats > Add cash; game work runs on the script tick. */
int world_money_queue(int32_t page, uint8_t action, int32_t arg);
int world_effects_action(int32_t page, uint8_t action, int32_t arg);
void world_effects_tick(void);
#endif
