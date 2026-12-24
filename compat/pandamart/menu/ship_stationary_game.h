#ifndef SHIP_STATIONARY_GAME_H
#define SHIP_STATIONARY_GAME_H
#include "ship_stationary.h"

/* Game provider: read-only probe plus one owned plate at the home position.
 * Spawn uses the existing object creator queue; readback checks liveness and
 * the exact plate model; cleanup refuses to delete anything of another model. */
void ship_stationary_game_ops(ss_ops *out);

#endif
