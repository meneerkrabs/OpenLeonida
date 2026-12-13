#ifndef OL_WEAPON_BALLISTICS_H
#define OL_WEAPON_BALLISTICS_H
#include <stdint.h>

/* Script thread only. blocked prevents acquiring a new strike. */
void weapon_ballistics_tick(uint32_t frame, int blocked);

#endif
