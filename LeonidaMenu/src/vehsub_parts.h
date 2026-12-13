#ifndef LEONIDA_VEHSUB_PARTS_H
#define LEONIDA_VEHSUB_PARTS_H
#include <stdint.h>

/* 1 queued, -1 recognized but rejected (busy/invalid), 0 not owned. No game calls on the pad thread. */
int vehsub_parts_post(int32_t page, uint8_t action, int32_t arg);
/* Script thread. Buttons are the raw pad word, not the menu-filtered word. */
void vehsub_parts_tick(uint32_t buttons);
#endif
