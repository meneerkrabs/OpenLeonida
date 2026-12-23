/* Link-time stand-ins for the game side of nearby_more_funny_tick (Disguise my car) in builds that only
 * exercise the pure helpers with fx_host_stub.c (test_nearby_more.py NearbyMore). The scripted Funny class
 * of that file brings its own stub with an object pool; this file only resolves the symbols and never
 * answers a game call with anything but "absent". */
#include <stdint.h>
#include "fx.h"
#include "spooner_spawn.h"

/* the three kVehsubFunny words live in vehsub_menu.c */
int32_t g_vehsubDisguise, g_vehsubHeight = 50, g_vehsubDisguiseOn;
int32_t g_frame;

uintptr_t fx_entity_from_handle(const uint64_t* handle) { (void)handle; return 0; }
uint64_t fx_read64(uintptr_t a) { (void)a; return 0; }
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n) { (void)fn; (void)args; (void)n; return 0; }

int spooner_spawn_request_loose_at(uint64_t model, const float pos[3]) { (void)model; (void)pos; return 0; }
int spooner_spawn_state(void) { return SPOONER_SPAWN_IDLE; }
int spooner_spawn_last_status(void) { return 0; }
uint32_t spooner_spawn_object_id(void) { return 0; }
void spooner_spawn_handle(uint64_t out[2]) { if (out) out[0] = out[1] = 0; }
