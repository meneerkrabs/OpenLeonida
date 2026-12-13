/* Host test for the game-facing half of src/fx.c. The real fx.c is compiled into this file; the only thing that
 * changes is where the game symbols point: the pool globals, the local-ped global, the handle converter and the two
 * native handlers are re-pointed at fakes below. No offset or slot layout is redefined here. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../src/offsets.h"
#include "../src/runtime.h"
#include "../src/fx_scan.h"
/* runtime.h declares the menu's own memcpy/memset, so <string.h> stays out of this file */
#define memcpy __builtin_memcpy
#define memset __builtin_memset

/* ---- fakes ---- */
#define N 6
#define STRIDE 0x100
static _Alignas(16) uint8_t peds[N][STRIDE], vehs[N][STRIDE];
static uint32_t ped_flags[N], veh_flags[N];
static FxPool ped_pool_hdr = {(uintptr_t)peds, STRIDE, N, {0, 0}, (uintptr_t)ped_flags};
static FxPool veh_pool_hdr = {(uintptr_t)vehs, STRIDE, N, {0, 0}, (uintptr_t)veh_flags};
static FxPool* ped_pool_global = &ped_pool_hdr;   /* what *(FxPool**)GAME_PED_POOL reads */
static FxPool* veh_pool_global = &veh_pool_hdr;
static uint8_t* local_ped_global = peds[0];
static int dummy_model;

static int handle_calls, handle_last_n, handle_zero_for = -1;
static void fake_handle_from_entity(uintptr_t object, uint64_t* out, int n)
{
	++handle_calls;
	handle_last_n = n;
	int is_ped = object >= (uintptr_t)peds && object < (uintptr_t)peds + sizeof peds;
	int index = (int)((object - (is_ped ? (uintptr_t)peds : (uintptr_t)vehs)) / STRIDE);
	if (!is_ped && index == handle_zero_for) return; /* the game produced no handle */
	out[0] = (is_ped ? 0x1000u : 0x2000u) + (unsigned)index;
	out[1] = 0xabcd0000u + (unsigned)index;
}
static uint64_t player_slots[2] = {0x7777, 0x8888};
static int player_calls, coords_calls, generic_calls;
static NativeCtx seen;
static uint64_t seen_args[8];
static float player_pos[4] = {100.0f, 200.0f, 10.0f, 0.0f};
static void fake_player_ped_id(NativeCtx* c)
{
	++player_calls;
	assert(c->arg_count == 0 && c->args && c->result);
	memcpy(c->result, player_slots, 16);
}
static void fake_get_entity_coords(NativeCtx* c)
{
	++coords_calls;
	seen = *c;
	for (int i = 0; i < c->arg_count && i < 8; ++i) seen_args[i] = c->args[i];
	memcpy(c->result, player_pos, 16);
}
static void fake_generic(NativeCtx* c)
{
	++generic_calls;
	seen = *c;
	for (int i = 0; i < c->arg_count && i < 8; ++i) seen_args[i] = c->args[i];
	/* the result buffer must arrive zeroed */
	for (int i = 0; i < 4; ++i) assert(((uint64_t*)c->result)[i] == 0);
	((uint64_t*)c->result)[0] = 0x1122334455667788u;
	((uint64_t*)c->result)[3] = 0x99;
}
static uint64_t sounds[8];
static int sound_count;
void sound(uint64_t id) { if (sound_count < 8) sounds[sound_count++] = id; }

/* ---- re-point the game symbols, then compile the real module ---- */
#undef GAME_PED_POOL
#undef GAME_VEHICLE_POOL
#undef GAME_LOCAL_PED_POINTER
#undef GAME_HANDLE_FROM_ENTITY
#undef NATIVE_PLAYER_PED_ID
#undef NATIVE_GET_ENTITY_COORDS
#define GAME_PED_POOL ((uintptr_t)&ped_pool_global)
#define GAME_VEHICLE_POOL ((uintptr_t)&veh_pool_global)
#define GAME_LOCAL_PED_POINTER ((uintptr_t)&local_ped_global)
#define GAME_HANDLE_FROM_ENTITY ((uintptr_t)&fake_handle_from_entity)
#define NATIVE_PLAYER_PED_ID ((uintptr_t)&fake_player_ped_id)
#define NATIVE_GET_ENTITY_COORDS ((uintptr_t)&fake_get_entity_coords)
#include "../src/fx.c"

static void put_f(uint8_t* o, int off, float v) { memcpy(o + off, &v, 4); }
static void set_ped(int i, uint32_t flag, float x, float y, float z)
{
	memset(peds[i], 0, STRIDE);
	ped_flags[i] = flag;
	void* m = &dummy_model;
	memcpy(peds[i] + 0x20, &m, sizeof m);
	put_f(peds[i], 0x70, x); put_f(peds[i], 0x74, y); put_f(peds[i], 0x78, z);
}
static void set_veh(int i, uint32_t flag, float x, float y, float z)
{
	memset(vehs[i], 0, STRIDE);
	veh_flags[i] = flag;
	vehs[i][0x30] = 2;
	put_f(vehs[i], 0x70, x); put_f(vehs[i], 0x74, y); put_f(vehs[i], 0x78, z);
}

int main(void)
{
	/* ---- slot helpers ---- */
	float f = 219.32f; uint32_t fb; memcpy(&fb, &f, 4);
	assert(fx_float(f) == (uint64_t)fb);             /* zero-extended binary32 */
	assert(fx_float(-0.0f) == 0x80000000u);
	float xy[2] = {-1.5f, 4096.25f}; uint64_t packed; memcpy(&packed, xy, 8);
	assert(fx_xy(xy[0], xy[1]) == packed);
	uint64_t res[4] = {0}; float four[4] = {1.25f, -2.5f, 3.75f, 9.0f}; memcpy(res, four, 16);
	FxVec3 v = fx_vec3(res);
	assert(v.x == 1.25f && v.y == -2.5f && v.z == 3.75f);
	v = fx_vec3(0);
	assert(v.x == 0 && v.y == 0 && v.z == 0);
	assert(!fx_valid((FxEntity){{0, 0}}) && fx_valid((FxEntity){{1, 0}}) && fx_valid((FxEntity){{0, 1}}));

	/* ---- fx_native ---- */
	uint64_t args[3] = {11, 22, 33}, out[4] = {7, 7, 7, 7};
	fx_native((uintptr_t)&fake_generic, args, 3, out);
	assert(generic_calls == 1 && seen.arg_count == 3 && seen.data_count == 0);
	assert(seen_args[0] == 11 && seen_args[1] == 22 && seen_args[2] == 33);
	assert(out[0] == 0x1122334455667788u && out[1] == 0 && out[2] == 0 && out[3] == 0x99);
	fx_native((uintptr_t)&fake_generic, args, 3, 0);             /* out may be 0 */
	assert(generic_calls == 2);
	fx_native((uintptr_t)&fake_generic, 0, 0, out);              /* no args: the handler still gets a pointer */
	assert(generic_calls == 3 && seen.args != 0 && seen.arg_count == 0);
	out[0] = out[1] = out[2] = out[3] = 5;
	fx_native(0, args, 3, out);                                  /* no handler: no call, zeroed result */
	assert(generic_calls == 3 && !out[0] && !out[1] && !out[2] && !out[3]);
	fx_native((uintptr_t)&fake_generic, args, -1, out);          /* a negative slot count is refused */
	assert(generic_calls == 3 && !out[0]);
	fx_native((uintptr_t)&fake_generic, 0, 2, out);              /* slots promised but no args: refused */
	assert(generic_calls == 3 && !out[0]);
	fx_native(0, 0, 0, 0);

	/* ---- fx_player / fx_coords ---- */
	FxEntity me = {{0, 0}};
	assert(fx_player(&me) == 1 && me.slot[0] == 0x7777 && me.slot[1] == 0x8888 && player_calls == 1);
	assert(fx_player(0) == 0 && player_calls == 1);
	FxVec3 pos = {0, 0, 0};
	assert(fx_coords(me, &pos) == 1 && pos.x == 100.0f && pos.y == 200.0f && pos.z == 10.0f);
	/* hook_vehicle.inc veh_coords: slots (e0, e1, 1) */
	assert(coords_calls == 1 && seen.arg_count == 3 && seen_args[0] == 0x7777 && seen_args[1] == 0x8888 && seen_args[2] == 1);
	assert(fx_coords((FxEntity){{0, 0}}, &pos) == 0 && coords_calls == 1);
	assert(fx_coords(me, 0) == 0 && coords_calls == 1);

	/* ---- fx_nearby_peds: origin = the local ped object, like esp_tick ---- */
	set_ped(0, 0x1ffff, 100, 200, 10);   /* the player */
	set_ped(1, 0x1ffff, 100, 230, 10);   /* 30 m */
	set_ped(2, 0x1ffff, 100, 205, 10);   /* 5 m */
	set_ped(3, 0, 100, 201, 10);         /* free slot */
	set_ped(4, 0x1ffff, 100, 200, 22);   /* 12 m */
	set_ped(5, 0x1ffff, 500, 200, 10);   /* 400 m */
	FxEntity e[8];
	memset(e, 0xee, sizeof e);
	handle_calls = 0;
	int n = fx_nearby_peds(50.0f, e, 8);
	assert(n == 3 && handle_calls == 3 && handle_last_n == 2);
	assert(e[0].slot[0] == 0x1002 && e[0].slot[1] == 0xabcd0002u);
	assert(e[1].slot[0] == 0x1004 && e[2].slot[0] == 0x1001);
	assert(e[3].slot[0] == 0xeeeeeeeeeeeeeeeeu);                 /* nothing written past the count */
	assert(fx_nearby_peds(50.0f, e, 2) == 2 && e[0].slot[0] == 0x1002 && e[1].slot[0] == 0x1004);
	assert(fx_nearby_peds(1000.0f, e, 8) == 4 && e[3].slot[0] == 0x1005);
	assert(fx_nearby_peds(50.0f, 0, 8) == 0 && fx_nearby_peds(50.0f, e, 0) == 0 && fx_nearby_peds(50.0f, e, -1) == 0);
	assert(fx_nearby_peds(0.0f, e, 8) == 0);
	handle_calls = 0;
	local_ped_global = 0;                                        /* no local ped: no origin, no scan */
	assert(fx_nearby_peds(50.0f, e, 8) == 0 && handle_calls == 0);
	local_ped_global = peds[0];
	ped_pool_global = 0;                                         /* pool global not set yet */
	assert(fx_nearby_peds(50.0f, e, 8) == 0 && handle_calls == 0);
	ped_pool_global = &ped_pool_hdr;

	/* ---- fx_nearby_vehicles: origin = GET_ENTITY_COORDS(PLAYER_PED_ID), like teleport.c case 9 ---- */
	set_veh(0, 0x1ffff, 100, 220, 10);   /* 20 m */
	set_veh(1, 0x1ffff, 103, 204, 10);   /* 5 m */
	set_veh(2, 0x1ffff, 100, 290, 10);   /* 90 m */
	set_veh(3, 0x1ffff, 100, 210, 10);   /* 10 m */
	set_veh(4, 0, 100, 201, 10);         /* free slot */
	set_veh(5, 0x1ffff, 100, 201, 10); vehs[5][0x30] = 1; /* type byte not 2 */
	player_calls = coords_calls = handle_calls = 0;
	memset(e, 0xee, sizeof e);
	n = fx_nearby_vehicles(50.0f, e, 8);
	assert(n == 3 && player_calls == 1 && coords_calls == 1 && handle_calls == 3 && handle_last_n == 2);
	assert(e[0].slot[0] == 0x2001 && e[0].slot[1] == 0xabcd0001u && e[1].slot[0] == 0x2003 && e[2].slot[0] == 0x2000);
	assert(e[3].slot[0] == 0xeeeeeeeeeeeeeeeeu);
	assert(fx_nearby_vehicles(50.0f, e, 1) == 1 && e[0].slot[0] == 0x2001);
	/* an object the game gives no handle for is dropped, the rest keeps its order */
	handle_zero_for = 3;
	n = fx_nearby_vehicles(500.0f, e, 8);
	assert(n == 3 && e[0].slot[0] == 0x2001 && e[1].slot[0] == 0x2000 && e[2].slot[0] == 0x2002);
	handle_zero_for = -1;
	assert(fx_nearby_vehicles(50.0f, 0, 8) == 0 && fx_nearby_vehicles(50.0f, e, 0) == 0);
	/* no player: no coordinates asked, no scan */
	player_slots[0] = player_slots[1] = 0;
	player_calls = coords_calls = handle_calls = 0;
	assert(fx_nearby_vehicles(50.0f, e, 8) == 0 && player_calls == 1 && coords_calls == 0 && handle_calls == 0);
	player_slots[0] = 0x7777; player_slots[1] = 0x8888;
	veh_pool_global = 0;
	handle_calls = 0;
	assert(fx_nearby_vehicles(50.0f, e, 8) == 0 && handle_calls == 0);
	veh_pool_global = &veh_pool_hdr;

	/* ---- sounds: the menu's own sound(3) / sound(6) ---- */
	fx_sound_ok();
	fx_sound_fail();
	assert(sound_count == 2 && sounds[0] == 3 && sounds[1] == 6);
	puts("fx wrap ok");
	return 0;
}
