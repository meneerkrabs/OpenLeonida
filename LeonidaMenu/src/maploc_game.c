/* Teleport > Map locations: game half. Reads the blip pool the way runtime.c's objective scan does (same header
 * layout, x/y at +0xd0, sprite hash at +0x100) and resolves sprite names through gta6_blip_sprites, whose first
 * field is the Jenkins hash of the name (the game stores that hash on the blip). */
#include "maploc.h"
#include "natives.h"
#include "offsets.h"
#include "tables.h"
#include <stddef.h>

typedef struct { uint8_t* base; uint32_t stride; uint32_t count; } MaplocPoolHeader;

int maploc_game_blips(MaplocBlip* out, int max)
{
	const volatile MaplocPoolHeader* pool = *(const volatile MaplocPoolHeader* const*)(uintptr_t)GAME_BLIP_POOL;
	if (!pool || !pool->base) return 0;
	uint32_t count = pool->count;
	int n = 0;
	for (uint32_t i = 0; i < count && n < max; ++i) {
		const uint8_t* entry = pool->base + (uintptr_t)pool->stride * i;
		uint32_t hash = *(const uint32_t*)(entry + 0x100);
		if (!hash) continue;
		out[n].hash = hash;
		out[n].x = *(const float*)(entry + 0xd0);
		out[n].y = *(const float*)(entry + 0xd4);
		++n;
	}
	return n;
}
bool maploc_game_player(float* x, float* y)
{
	NativeResult ped = nat_result(NATIVE_PLAYER_PED_ID, NULL, 0);
	if (!(ped.slot[0] | ped.slot[1])) return false;
	uint64_t coord_args[] = {ped.slot[0], ped.slot[1], 1};
	NativeVector3 pos = nat_vec3(NATIVE_GET_ENTITY_COORDS, coord_args, 3);
	*x = pos.x; *y = pos.y;
	return true;
}
const char* maploc_sprite_name(uint32_t hash, void* ctx)
{
	(void)ctx;
	int lo = 0, hi = 1608;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		if (gta6_blip_sprites[mid].id == hash) return gta6_blip_sprites[mid].name;
		if (gta6_blip_sprites[mid].id < hash) lo = mid + 1; else hi = mid - 1;
	}
	return 0;
}
