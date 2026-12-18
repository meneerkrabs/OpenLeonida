#include <assert.h>
#include <math.h>
#include "offsets.h"
static unsigned direct_sounds;
static void play(uintptr_t mgr, uint32_t hash, uint32_t bank, int a, int b, float c)
{
	(void)mgr; (void)hash; (void)bank; (void)a; (void)b; (void)c;
	++direct_sounds;
}
#undef GAME_PLAY_SOUND
#define GAME_PLAY_SOUND ((uintptr_t)play)
#include "runtime.h"
#include <string.h>
#include "tables.h"
uint32_t g_sndQueue[4], g_sndDue[4];
int32_t g_frame;
static unsigned queued(void)
{
	unsigned n = 0;
	while (n < 4 && g_sndQueue[n]) ++n;
	return n;
}

#define OL_MARK_SLOW 1
#define OL_MARK_SLOW_N 10000
#ifdef OL_SCENE_LOAD /* opt-in build (make SCENELOAD=1): SCENE_LOAD is called once */
#define EXPECT_LOADS 1u
#else /* default build: SCENE_LOAD is skipped, 25 is followed directly by 32 */
#define EXPECT_LOADS 0u
#endif
static ControlBlock control;
ControlBlock* g_args = &control;
TeleportState g_tp;
static unsigned prev_mark, marks[64], loads, polls, stops, moves, starts, calls, nodes;
static uint64_t token, ready, collision, ground_status, node_status;
static float ground_z, node[4], degrees;
static NativeResult player, car;
static _Alignas(16) unsigned char storage[256];
static uintptr_t object;
static uint64_t ray;
static unsigned ray_results;
static float hit_x;

static void trace(uint32_t delay)
{
	unsigned code = *(volatile uint32_t*)((char*)g_args + 0x120);
	assert(delay == 1 && code < 64);
	if (code == 28 && token) assert(prev_mark == 36);
	prev_mark = code;
	marks[code]++;
}
static uintptr_t resolve(uint64_t* e) { assert(e[0] == car.slot[0] || e[0] == player.slot[0]); return object; }
#undef GAME_ENTITY_FROM_HANDLE
#define GAME_ENTITY_FROM_HANDLE ((uintptr_t)resolve)

static NativeResult fake_result(uintptr_t h, const uint64_t* args, int n)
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
	case NATIVE_0x99BABF1DDA091077:
		assert(n == 4 && a[0] == (nat_float(g_tp.target_x) | nat_float(g_tp.target_y) << 32));
		assert(a[1] == nat_float(g_tp.stream_z) && !a[2] && !a[3]);
		break;
	case NATIVE_GET_ENTITY_COORDS:
	case NATIVE_SET_PED_CONFIG_FLAG: break;
	case NATIVE_0x5CE1AA79C886F927: return ray;
	case NATIVE_0xAEF704E212175383:
		++ray_results;
		*(int*)a[1] = 1;
		*(float*)a[2] = hit_x;
		return 2;
	case GAME_GROUND_PROBE:
		*(float*)a[3] = ground_z;
		return ground_status;
	case GAME_VEHICLE_NODE:
		++nodes;
		memcpy((void*)a[2], node, sizeof node);
		*(float*)a[3] = degrees;
		return node_status;
	case GAME_SCENE_START: ++starts; return token;
	case GAME_SCENE_LOAD: ++loads; assert(n == 1 && *a == (uint32_t)token); break;
	case GAME_SCENE_READY: ++polls; assert(n == 1 && *a == token); return ready;
	case GAME_SCENE_STOP: ++stops; break;
	case GAME_ENTITY_SET_POSITION:
		assert(n == 8 && a[0] == (car.slot[0] ? car.slot[0] : player.slot[0]));
		if (marks[26]) {
			assert(a[3] == (nat_float(ground_z + 1) | nat_float(g_tp.heading) << 32));
			assert(!a[4]);
		} else assert(a[3] == nat_float(g_tp.stream_z) && a[4] == nat_float(g_tp.heading));
		++moves;
		break;
	case GAME_COLLISION_READY: return collision;
	case GAME_REQUEST_STREAMING: break;
	case NATIVE_0xFE1F80AD8D9CCCDA: assert(n == 5); break;
	default: assert(0);
	}
	return 0;
}
#define nat_result fake_result
#define nat_vec3 coords
#define nat_call call
#define nat0(h) call(h, NULL, 0)
#define nat1(h, x) call(h, (uint64_t[]){x}, 1)
static uintptr_t pool_address, local_ped, seat_address;
static unsigned seat_calls;
static uintptr_t seats_for(uint32_t id) { (void)id; ++seat_calls; return seat_address; }
static void handle_for(intptr_t v, uint64_t* out, int kind)
{
	(void)v; (void)kind;
	out[0] = car.slot[0];
	out[1] = car.slot[1];
	++seat_calls;
}
#undef GAME_VEHICLE_POOL
#undef GAME_VEHICLE_SEATS
#undef GAME_HANDLE_FROM_ENTITY
#undef GAME_LOCAL_PED_POINTER
#define GAME_VEHICLE_POOL ((uintptr_t)&pool_address)
#define GAME_VEHICLE_SEATS ((uintptr_t)seats_for)
#define GAME_HANDLE_FROM_ENTITY ((uintptr_t)handle_for)
#define GAME_LOCAL_PED_POINTER ((uintptr_t)&local_ped)
#define nat4(h, a, b, c, d) call(h, (uint64_t[]){a,b,c,d}, 4)
WarpState g_warp;
int32_t g_noShuffle;
static uintptr_t blips, waypoint;
static uint32_t objective;
#undef GAME_BLIP_POOL
#undef GAME_WAYPOINT_BLIP
#undef GAME_OBJECTIVE_HANDLE
#define GAME_BLIP_POOL ((uintptr_t)&blips)
#define GAME_WAYPOINT_BLIP ((uintptr_t)&waypoint)
#define GAME_OBJECTIVE_HANDLE ((uintptr_t)&objective)
ModelState g_mdl;
int32_t g_ofReq;
#define nat3(h, a, b, c) call(h, (uint64_t[]){a,b,c}, 3)
#include "tp_runtime.inc"
#include "outfit.inc"
#include "tp_warp.inc"
#include "tp_move.h"
#include "maploc.h"
#include "nearveh.h"
#include "savedloc.h"
int32_t g_tpReq, g_tpSeat, g_tpPlace, g_tpNearestType, g_tpNearestMin, g_tpFwdDist, g_tpUpAlt;
float g_tpSaved[3];
bool g_tpHasSaved;
PreviewState g_pvLocal;
#define preview_get() (&g_pvLocal)
#define sound_hash(h) sound(6)
#define debug_search_busy() 1
#define viceonline_osk_busy() 1
#define bodyguard_extra_keyboard_busy() 1
#define spooner_browser_keyboard_busy() 1
#define savedloc_save_begin(x,y,z) ((void)0)
#define savedloc_get(i,p) 0
#define maploc_get(i,p) 0
#define nearveh_row(i) NULL
#define free_seat(v,s,d) (-99)
#define teleport_rest_nearest_matches(t,m) ((uint64_t)(t) == (m))
#define hero_vehicle(p,v) 0
#define vehicle_at(p) 0
static unsigned lookups;
static const char* label(uint64_t* ctx, uint32_t id)
{
	(void)ctx; (void)id;
	++lookups;
	return "preview";
}
#undef GAME_LABEL_LOOKUP
#define GAME_LABEL_LOOKUP ((uintptr_t)label)
#include "preview.inc"
#include "tp_request.inc"
#include "teleport_state.inc"

static void begin(void)
{
	control.usleep = trace;
	memset(g_sndQueue, 0, sizeof g_sndQueue);
	memset(marks, 0, sizeof marks);
	loads = polls = stops = moves = starts = direct_sounds = calls = nodes = 0;
	player = (NativeResult){{11, 22}};
	car = (NativeResult){{0}};
	token = 5;
	ground_z = 4;
	node_status = ground_status = ready = 1;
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
		assert(loads == EXPECT_LOADS && (uint32_t)g_tp.scene_handle == token && g_tp.phase == 1);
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
static void targets(void)
{
	begin();
	TeleportState old = g_tp;
	float bad[] = {NAN, INFINITY, -INFINITY, 50001, -50001, 1e30f};
	for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
		assert(!tp_start_floor(bad[i], 0, 0));
		assert(!tp_start_floor(0, bad[i], 0));
		assert(!tp_start_floor(0, 0, bad[i]));
		assert(!tp_start_street(bad[i], 1));
		PlaceRow place = {.x=1, .y=2, .z=bad[i]};
		assert(!tp_start_place(&place));
		assert(!memcmp(&old, &g_tp, sizeof old) && calls == 1 && queued() == 1);
	}
	tp_start_floor(0, 0, 50000);
	assert(!memcmp(&old, &g_tp, sizeof old) && calls == 1);
}
static void ground_output(void)
{
	float bad[] = {NAN, INFINITY, -INFINITY, 50000, -50001};
	for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
		begin();
		ground_z = bad[i];
		tp_update();
		assert(marks[29] && !starts && g_tp.phase_frames == 1 && marks[58]);
	}
}
static void node_output(void)
{
	for (int i = 0; i < 4; ++i) {
		begin();
		car.slot[0] = 17;
		node[0] = 11; node[1] = 12; node[2] = 13;
		degrees = 90;
		if (i == 0) node[0] = NAN;
		if (i == 1) node[1] = INFINITY;
		if (i == 2) node[2] = 49998;
		if (i == 3) degrees = NAN;
		tp_update();
		assert(nodes == 1 && marks[29] && !starts && g_tp.phase_frames == 1 && marks[58]);
		assert(g_tp.target_x == 1 && g_tp.target_y == 2 && g_tp.probe_z == 4 && g_tp.heading == 1e9f);
	}
	begin();
	car.slot[0] = 17;
	degrees = 90;
	tp_update();
	assert(g_tp.target_x == 11 && g_tp.target_y == 12 && g_tp.probe_z == 16 && !starts);
}
static void tables(void)
{
	unsigned special = 0;
	for (unsigned i = 0; i < 1563 + 566; ++i) {
		const PlaceRow* p = i < 1563 ? &kPlaces[i] : &kSecrets[i-1563];
		begin();
		assert(tp_start_place(p));
		assert(calls > 1 && queued() == 2 && g_tp.target_x == p->x && g_tp.target_y == p->y);
		if (p->z == -100000) {
			++special;
			assert(g_tp.fallback_z == 3 && g_tp.stream_z == 40 && g_tp.probe_z == 1000);
		} else assert(g_tp.fallback_z == p->z && g_tp.probe_z == p->z + 2);
	}
	assert(special == 16);
}
static void entities(void)
{
	for (int lane = 0; lane < 2; ++lane) {
		for (int wide = 0; wide < 2; ++wide) {
			uint64_t bad = wide ? UINT64_MAX : UINT32_MAX;
			begin();
			player.slot[lane] = bad;
			tp_update();
			assert(!g_tp.active && calls == 2);
			begin();
			car.slot[lane] = bad;
			tp_update();
			assert(!g_tp.active && !moves && !nodes && !starts);
			begin();
			player.slot[lane] = bad;
			tp_finish(0, 0, 0, player.slot, 1);
			assert(!g_tp.active && calls == 1);
		}
	}
	begin();
	player.slot[0] = 0;
	tp_update();
	assert(g_tp.active && loads == EXPECT_LOADS);
}
static const uintptr_t bad_ptrs[] = {0, 8, 0x10001, 0x7ffffffffff8ULL, 0x800000000000ULL, UINTPTR_MAX};
static void finish_ptr(void)
{
	for (unsigned i = 0; i < sizeof bad_ptrs / sizeof *bad_ptrs; ++i) {
		begin();
		tp_finish(0, 0, 0, (uint64_t*)bad_ptrs[i], 1);
		assert(!g_tp.active && calls == 1);
	}
	begin();
	tp_finish(0, NAN, 0, player.slot, 1);
	assert(!g_tp.active && calls == 1);
}
static void vehicle_ptr(void)
{
	for (unsigned i = 0; i < sizeof bad_ptrs / sizeof *bad_ptrs; ++i) {
		begin();
		car.slot[0] = 17;
		object = bad_ptrs[i];
		tp_update();
		assert(!g_tp.active && !nodes && !moves && !starts);
	}
	begin();
	car.slot[0] = 17;
	storage[0x30] = 2;
	storage[0xfa] = 9;
	tp_update();
	tp_update();
	assert(loads == EXPECT_LOADS && !nodes && moves == 1 && stops == 1);
}
static void statuses(void)
{
	begin();
	ground_status = UINT32_MAX;
	collision = UINT64_MAX;
	tp_update();
	assert(marks[29] && !starts && !g_tp.collision_ready_frames);
	begin();
	car.slot[0] = 17;
	node_status = UINT64_MAX;
	tp_update();
	assert(marks[29] && !starts && g_tp.target_x == 1);
}
static void fake_handler(NativeCtx* ctx)
{
	++calls;
	*(uint64_t*)ctx->result = 42;
}
#undef nat_call
#undef nat1
static void native_args(void)
{
	uint64_t a[15] = {0};
	uintptr_t h = (uintptr_t)fake_handler;
	assert(!nat_call(h, NULL, 1) && !calls);
	assert(!nat_call(h, a, -1) && !calls);
	assert(!nat_call(0, a, 1) && !nat1(0, 3) && !calls);
	assert(nat_call(h, NULL, 0) == 42 && nat_call(h, a, 15) == 42 && calls == 2);
}
static void warp_guards(void)
{
	begin();
	warp_seat(1, 2, player.slot, object, -99);
	assert(!seat_calls && !g_warp.active);
	warp_seat(1, 2, player.slot, object, 15);
	assert(!seat_calls && !g_warp.active);
	warp_seat(1, 2, player.slot, object, 0);
	assert(seat_calls == 1 && !g_warp.active && calls == 1);
	g_warp = (WarpState){.active=1, .vehicle=object, .vehicle_id={1,2}, .seat=-2};
	warp_tick();
	assert(!g_warp.active && seat_calls == 1);
	g_warp.active = 1;
	g_warp.seat = 0;
	g_warp.vehicle = 0x10001;
	warp_tick();
	assert(!g_warp.active && seat_calls == 1);
	player.slot[0] = UINT64_MAX;
	g_noShuffle = 1;
	unsigned before = calls;
	warp_tick();
	assert(calls == before + 1);
}
static void pool_guard(void)
{
	uint32_t flags[2] = {0x1ffff};
	TeleportPool pool = {.entries=(uintptr_t)storage, .stride=0, .count=1, .flags=(uintptr_t)flags};
	PreviewRow row = {.entity=pool.entries};
	pool_address = (uintptr_t)&pool;
	storage[0x30] = 2;
	assert(!pv_alive((intptr_t)&row));
	pool.stride = 256;
	assert(pv_alive((intptr_t)&row));
	row.model = 1;
	assert(!pv_alive((intptr_t)&row));
}
static void request_guards(void)
{
	begin();
	player.slot[0] = UINT32_MAX;
	g_tpReq = 6;
	teleport_request();
	assert(!g_tpHasSaved && calls == 2 && queued() == 2);
	begin();
	g_tpReq = 7;
	g_tpHasSaved = true;
	g_tpSaved[2] = NAN;
	teleport_request();
	assert(calls == 1 && queued() == 2);
}
static void ray_guard(void)
{
	begin();
	local_ped = (uintptr_t)storage;
	*(float*)(storage + 0x50) = 1.0f;
	g_tpFwdDist = 25;
	g_tpReq = 8;
	ray = UINT32_MAX;
	teleport_request();
	assert(!ray_results && g_tp.target_x == 1 && queued() == 2);
	g_tpReq = 8;
	ray = 5;
	hit_x = 60000;
	teleport_request();
	assert(ray_results == 1 && g_tp.target_x == 1 && queued() == 3);
}
static void partial_warp(void)
{
	begin();
	car.slot[0] = 17;
	seat_address = 0x10001;
	WarpState old = g_warp;
	warp_seat(1, 2, player.slot, object, 0);
	assert(!memcmp(&g_warp, &old, sizeof old) && !g_noShuffle && calls == 1 && queued() == 2);
}
static void corrupt_state(void)
{
	begin();
	g_tp.stream_z = NAN;
	tp_update();
	assert(!g_tp.active && !moves && !starts);
	begin();
	g_tp.phase = 1;
	g_tp.scene_handle = -1;
	tp_update();
	assert(!g_tp.active && !polls && !moves);
	begin();
	tp_update();
	car.slot[0] = UINT64_MAX;
	tp_update();
	assert(!g_tp.active && !polls && !moves && !stops);
}
static void full_queue(void)
{
	begin();
	assert(g_sndQueue[0] == kMenuSound[3] && g_sndDue[0] == 2);
	for (int i = 1; i < 4; ++i) g_sndQueue[i] = i;
	assert(tp_start_floor(3, 4, 5));
	tp_menu_floor(NAN, 1, 2);
	assert(!direct_sounds && queued() == 4 && g_sndQueue[3] == 3);
}
static void marker_pointer(void)
{
	begin();
	g_args = (ControlBlock*)8;
	tp_mark(26);
	tp2_mark(35);
	g_args = &control;
	assert(!marks[26] && !marks[35]);
}
static void blip_guard(void)
{
	ObjectiveBlip item = {.identifier=1, .x=1, .y=2};
	BlipPool pool = {.base=(uint8_t*)&item, .count=1};
	blips = (uintptr_t)&pool;
	uint32_t out[2] = {0};
	assert(!objective_pos(out));
	pool.stride = sizeof item;
	assert(objective_pos(out) && out[0] == nat_float(1) && out[1] == nat_float(2));
	pool.base = (uint8_t*)8;
	assert(!objective_pos(out));
}
static void model_guard(void)
{
	*(uintptr_t*)(storage + 0x20) = 8;
	assert(!vehsub_game_vehicle_model((uintptr_t)storage));
	assert(vehsub_game_vehicle_class(8) == -1);
}
static void preview_guard(void)
{
	g_pvLocal.count = 17;
	g_pvLocal.rows[0].identifier = 42;
	preview_refresh();
	assert(!lookups);
	g_pvLocal.count = 1;
	preview_refresh();
	assert(lookups == 1 && !strcmp(g_pvLocal.names[0], "preview"));
}
static void outfit_guard(void)
{
	begin();
	g_ofReq = 1;
	*(uintptr_t*)(storage + 0x20) = 8;
	outfit_tick();
	assert(!g_mdl.outfit_active && queued() == 2);
}
int main(int argc, char** argv)
{
	assert(argc == 2);
	if (!strcmp(argv[1], "scene")) scene();
	else if (!strcmp(argv[1], "ready")) wait_ready();
	else if (!strcmp(argv[1], "targets")) targets();
	else if (!strcmp(argv[1], "ground_output")) ground_output();
	else if (!strcmp(argv[1], "node_output")) node_output();
	else if (!strcmp(argv[1], "tables")) tables();
	else if (!strcmp(argv[1], "entities")) entities();
	else if (!strcmp(argv[1], "finish_ptr")) finish_ptr();
	else if (!strcmp(argv[1], "vehicle_ptr")) vehicle_ptr();
	else if (!strcmp(argv[1], "statuses")) statuses();
	else if (!strcmp(argv[1], "native_args")) native_args();
	else if (!strcmp(argv[1], "warp_guards")) warp_guards();
	else if (!strcmp(argv[1], "pool_guard")) pool_guard();
	else if (!strcmp(argv[1], "request_guards")) request_guards();
	else if (!strcmp(argv[1], "ray_guard")) ray_guard();
	else if (!strcmp(argv[1], "partial_warp")) partial_warp();
	else if (!strcmp(argv[1], "corrupt_state")) corrupt_state();
	else if (!strcmp(argv[1], "full_queue")) full_queue();
	else if (!strcmp(argv[1], "marker_pointer")) marker_pointer();
	else if (!strcmp(argv[1], "blip_guard")) blip_guard();
	else if (!strcmp(argv[1], "model_guard")) model_guard();
	else if (!strcmp(argv[1], "preview_guard")) preview_guard();
	else if (!strcmp(argv[1], "outfit_guard")) outfit_guard();
	else return 2;
	return 0;
}
