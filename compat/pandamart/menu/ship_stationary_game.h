#ifndef SHIP_STATIONARY_GAME_H
#define SHIP_STATIONARY_GAME_H
#include "ship_stationary.h"

/* Read-only game provider: only probe is populated. Spawn/read/remove stay
 * NULL until a live hull test is allowed, so board requests remain refused. */
void ship_stationary_game_ops(ss_ops *out);

#endif
