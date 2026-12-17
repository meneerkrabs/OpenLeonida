#include <assert.h>
#include <math.h>
#include "runtime.h"
#include <string.h>

#define OL_MARK_SLOW 1
#define OL_MARK_SLOW_N 10000
static ControlBlock control;
ControlBlock* g_args = &control;
TeleportState g_tp;
static unsigned marks[64], loads, polls, stops, moves, starts, sounds, calls, nodes;
static uint64_t token, ready, collision, ground_status;
static float ground_z, node[4], degrees;
static NativeResult player, car;
static _Alignas(16) unsigned char storage[256];
static uintptr_t object;

static void trace(uint32_t delay)
{
	unsigned code = *(volatile uint32_t*)((char*)g_args + 0x120);
	assert(delay == 1 && code < 64);
	marks[code]++;
}
void sound(uint64_t id) { (void)id; ++sounds; }
static uintptr_t resolve(uint64_t* e) { assert(e[0] == car.slot[0]); return object; }
#undef GAME_ENTITY_FROM_HANDLE
#define GAME_ENTITY_FROM_HANDLE ((uintptr_t)resolve)

static NativeResult result(uintptr_t h, const uint64_t* args, int n)
{
	++calls;
	if (h == NATIVE_PLAYER_PED_ID) return player;
	assert(h == NATIVE_GET_VEHICLE_PED_IS_IN && n == 3 && args[0] == player.slot[0]);
	return car;
}
static NativeVector3 coords(uintptr_t h, const uint64_t* args, int n)
{
	++calls;
	assert(h == NATIVE_GET_ENTITY_COORDS && n == 3 && args[1] == player.slot[1]);
	return (NativeVector3){1,2,3,0};
}
static uint64_t call(uintptr_t h, const uint64_t* a, int n)
{
	++calls;
	switch (h) {
	case NATIVE_0x99BABF1DDA091077: assert(n == 4); break;
	case GAME_GROUND_PROBE:
		*(float*)a[3] = ground_z;
		return ground_status;
	case GAME_VEHICLE_NODE:
		++nodes;
		memcpy((void*)a[2], node, sizeof node);
		*(float*)a[3] = degrees;
		return 1;
	case GAME_SCENE_START: ++starts; return token;
	case GAME_SCENE_LOAD: ++loads; assert(n == 1 && *a == (uint32_t)token); break;
	case GAME_SCENE_READY: ++polls; assert(n == 1 && *a == token); return ready;
	case GAME_SCENE_STOP: ++stops; break;
	case GAME_ENTITY_SET_POSITION: assert(n == 8); ++moves; break;
	case GAME_COLLISION_READY: return collision;
	case GAME_REQUEST_STREAMING: break;
	case NATIVE_0xFE1F80AD8D9CCCDA: assert(n == 5); break;
	default: assert(0);
	}
	return 0;
}
#define nat_result result
#define nat_vec3 coords
#define nat_call call
#define nat0(h) call(h, NULL, 0)
#define nat1(h, x) call(h, (uint64_t[]){x}, 1)
#include "tp_runtime.inc"
#include "teleport_state.inc"

static void begin(void)
{
	control.usleep = trace;
	memset(marks, 0, sizeof marks);
	loads = polls = stops = moves = starts = sounds = calls = nodes = 0;
	player = (NativeResult){{11, 22}};
	car = (NativeResult){{0}};
	token = 5;
	ground_z = 4;
	ground_status = ready = 1;
	collision = 0;
	object = (uintptr_t)storage;
	tp_start_floor(1, 2, 3);
}
static void scene(void)
{
	uint64_t bad[] = {0, UINT32_MAX, UINT64_MAX, 0x100000005ULL, 0x100000000ULL};
	for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
		begin();
		token = bad[i];
		tp_update();
		tp_update();
		assert(!loads && !polls && !g_tp.scene_handle && !g_tp.active);
		assert(marks[28] == 1 && marks[36] == !!token && !marks[24] && !marks[25]);
		assert(moves == 1 && stops == 1);
	}
	uint64_t good[] = {1, 5, UINT32_MAX-1};
	for (unsigned i = 0; i < sizeof good / sizeof *good; ++i) {
		begin();
		token = good[i];
		tp_update();
		assert(loads == 1 && (uint32_t)g_tp.scene_handle == token && g_tp.phase == 1);
		assert(marks[24] && marks[25] && marks[32] && !marks[28] && !marks[36]);
		tp_update();
		assert(polls == 1 && stops == 1 && !g_tp.active);
	}
}
static void wait_ready(void)
{
	begin();
	tp_update();
	ready = UINT32_MAX;
	tp_update();
	assert(g_tp.active && !stops && g_tp.phase_frames == 1);
	ready = UINT64_MAX;
	tp_update();
	assert(g_tp.active && !stops && g_tp.phase_frames == 2);
	ready = 0x100000000ULL;
	tp_update();
	assert(!g_tp.active && stops == 1 && polls == 3);
}
int main(int argc, char** argv)
{
	assert(argc == 2);
	if (!strcmp(argv[1], "scene")) scene();
	else if (!strcmp(argv[1], "ready")) wait_ready();
	else return 2;
	return 0;
}
