/* Host stand-in for src/fx.c: records every native call and serves scripted world state. */
#include "fx.h"
#include <string.h>
typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
FxHostCall fx_host_calls[256]; int fx_host_count;
uint64_t fx_host_result[4];            /* returned by every native unless a rule matches */
uint64_t fx_host_rule_handler[16]; uint64_t fx_host_rule_result[16][4]; int fx_host_rules;
FxEntity fx_host_player = {{0x1111, 0x2222}}; FxVec3 fx_host_player_pos = {10.0f, 20.0f, 30.0f};
FxEntity fx_host_peds[32]; int fx_host_ped_count; FxEntity fx_host_vehicles[32]; int fx_host_vehicle_count;
int fx_host_ok, fx_host_fail;
void fx_host_reset(void){ fx_host_count = 0; fx_host_rules = 0; fx_host_ok = fx_host_fail = 0; memset(fx_host_result, 0, sizeof fx_host_result); fx_host_ped_count = fx_host_vehicle_count = 0; }
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]){
	if (fx_host_count < 256) { FxHostCall* c = &fx_host_calls[fx_host_count++]; c->handler = handler; c->slots = slots; for (int i = 0; i < slots && i < 12; i++) c->args[i] = args ? args[i] : 0; }
	if (!out) return;
	for (int r = 0; r < fx_host_rules; r++) if (fx_host_rule_handler[r] == handler) { memcpy(out, fx_host_rule_result[r], 32); return; }
	memcpy(out, fx_host_result, 32);
}
uint64_t fx_float(float v){ uint32_t b; memcpy(&b, &v, 4); return b; }
uint64_t fx_xy(float x, float y){ float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }
FxVec3 fx_vec3(const uint64_t out[4]){ float f[4]; memcpy(f, out, 16); return (FxVec3){f[0], f[1], f[2]}; }
int fx_valid(FxEntity e){ return (e.slot[0] | e.slot[1]) != 0; }
int fx_player(FxEntity* out){ *out = fx_host_player; return fx_valid(fx_host_player); }
int fx_coords(FxEntity e, FxVec3* out){ if (!fx_valid(e)) return 0; *out = fx_host_player_pos; return 1; }
int fx_nearby_peds(float radius, FxEntity* out, int max){ (void)radius; int n = fx_host_ped_count < max ? fx_host_ped_count : max; for (int i = 0; i < n; i++) out[i] = fx_host_peds[i]; return n; }
int fx_nearby_vehicles(float radius, FxEntity* out, int max){ (void)radius; int n = fx_host_vehicle_count < max ? fx_host_vehicle_count : max; for (int i = 0; i < n; i++) out[i] = fx_host_vehicles[i]; return n; }
void fx_sound_ok(void){ ++fx_host_ok; }
void fx_sound_fail(void){ ++fx_host_fail; }
