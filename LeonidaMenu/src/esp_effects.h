#ifndef OL_ESP_EFFECTS_H
#define OL_ESP_EFFECTS_H

#include <stdint.h>

int esp_effects_action(int32_t page, uint8_t action, int32_t arg);
void esp_effects_tick(void);
unsigned esp_npc_limit(void);
float esp_snap_y(void);

#endif
