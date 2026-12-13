#ifndef OL_VEHX_EFFECTS_H
#define OL_VEHX_EFFECTS_H
#include <stdint.h>
int vehx_effects_action(int32_t page, uint8_t action, int32_t arg);
void vehx_effects_tick(void);
/* Input thread: enqueue only. Script tick: consume at most once. */
int vehx_effects_post(int32_t page, uint8_t action, int32_t arg);
#endif
