#ifndef OL_SPOONER_TRAILER_H
#define OL_SPOONER_TRAILER_H
#include <stdint.h>
int spooner_trailer_action(int page, uint8_t action, int arg); /* pad: queues only */
void spooner_trailer_tick(void); /* script thread */
#endif
