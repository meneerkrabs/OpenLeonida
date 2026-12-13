#ifndef OL_CAMERA_EFFECTS_H
#define OL_CAMERA_EFFECTS_H
#include <stdint.h>

/* Script thread only. Pad and MCP post via camera_menu_action(). */
int camera_effects_action(int32_t page, uint8_t action, int32_t arg);
void camera_effects_tick(void);
#endif
