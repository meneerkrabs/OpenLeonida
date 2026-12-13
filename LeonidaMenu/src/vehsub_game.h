#ifndef LEONIDA_VEHSUB_GAME_H
#define LEONIDA_VEHSUB_GAME_H
/* Game seam of the Vehicle subpage effects: the few things fx.h does not offer that the v0.6 code reads to reach
 * a vehicle's item list and model. vehsub_game.c is the PS5 side (offsets.h constants the open menu already calls
 * in hook_vehicle.inc / scan.c); the host test supplies stubs. Every field offset is the one v0.6 uses; the call
 * site is given at the function in vehsub_game.c. */
#include <stdint.h>
#include "fx.h"

/* Entity handle -> vehicle object (GAME_ENTITY_FROM_HANDLE), 0 when the game has no object for the handle. */
uintptr_t vehsub_game_vehicle_object(FxEntity veh);
/* GAME_VEHICLE_DATA_LOOKUP(object + 0x9c): the vehicle's item data, 0 when there is none. */
uintptr_t vehsub_game_vehicle_data(uintptr_t object);
/* FUN_0016403a: the token (+0x1c) of the vehicle's first item whose category (+0x10 -> +0xc) equals category,
 * 0 when the vehicle has no such item or no data. */
int32_t vehsub_game_category_token(uintptr_t data, uint32_t category);
/* The 64-bit model at info + 0x60, info = *(object + 0x20); 0 when unknown. */
uint64_t vehsub_game_vehicle_model(uintptr_t object);
/* FUN_0015ee07 == 3: the model's row in the vehicle table (kVeh) has flag 4 (aircraft). */
int vehsub_game_vehicle_is_aircraft(uintptr_t object);
/* The class byte at object + 0xfa, -1 when there is no object. */
int vehsub_game_vehicle_class(uintptr_t object);
#endif
