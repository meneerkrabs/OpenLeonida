/* Host test for fun_effects.c (vehicle, world and screen-effect rows of the Fun Menu).
 *
 * Links against tests/fx_host_stub.c, compiled with -Dfx_native=fx_host_native_inner and
 * -Dfx_coords=fx_host_coords_inner so this file can answer per entity (population type, seats, speed,
 * position) in front of the recorder. Every native still lands in fx_host_calls[]. No game address is reached. */
#include "fx.h"
#include "fun_effects.h"
#include "fun_menu.h"
#include <stdio.h>
#include <string.h>

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail;
extern FxEntity fx_host_player, fx_host_vehicles[32];
extern FxVec3 fx_host_player_pos;
extern int fx_host_vehicle_count;
void fx_host_reset(void);
void fx_host_native_inner(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]);

/* tools/game/native_handlers.tsv, runtime handlers */
#define H_VEH_PED_IS_IN 0x6eeeb50u
#define H_SET_VELOCITY 0x6f61490u
#define H_SPEED 0x6f5c270u
#define H_SPEED_VECTOR 0x6f64340u
#define H_FORWARD 0x6f67370u
#define H_IS_VEHICLE 0x6f5edb0u
#define H_POPULATION 0x6f68f00u
#define H_SEAT 0x71a74c0u
#define H_TIME_SCALE 0x6fc4840u
#define H_EXPLOSION 0x6f55d00u
#define H_WAKE 0x708f5f0u
#define H_ENGINE 0x71a6780u
#define H_TYRES 0x52f2620u
#define H_ALARM 0x7198850u
#define H_LIGHTS 0x7196ba0u
#define H_SKIP_VEHICLE 0x719f040u
#define H_SKIP_PED 0x707c390u
#define H_SHAKE_STOP 0x6f1cd30u
#define H_SHAKE_ACTIVE 0x6f1c0a0u
#define H_SHAKE_START 0x6f1a130u
#define H_PED_DRUNK 0x7036950u
#define H_POSTFX_CLEAR 0x6f84040u
#define H_POSTFX_SET 0x6f87970u
#define H_POSTFX_LEVEL 0x6f88150u
#define H_LIGHT 0x6f80860u

/* ---- scripted world ---- */
typedef struct World {
	FxEntity e;
	int population;  /* GET_ENTITY_POPULATION_TYPE result */
	int gone;        /* IS_ENTITY_A_VEHICLE answers 0 */
	FxEntity driver; /* seat -1 */
	int driver_population;
	float speed;
	FxVec3 velocity, forward, pos;
} World;
static World world[40];
static int world_n;
static FxEntity player_vehicle, last_vehicle;
static int shake_active;

/* every distinct (handler, slot count) the module ever used, printed for the Python side */
static struct { uint64_t handler; int slots; } used[64];
static int used_n;
static void note(uint64_t handler, int slots)
{
	for (int i = 0; i < used_n; i++)
		if (used[i].handler == handler && used[i].slots == slots) return;
	if (used_n < 64) { used[used_n].handler = handler; used[used_n].slots = slots; used_n++; }
}

static World* find(uint64_t a, uint64_t b)
{
	for (int i = 0; i < world_n; i++)
		if (world[i].e.slot[0] == a && world[i].e.slot[1] == b) return &world[i];
	return 0;
}
static void put_vec(uint64_t out[4], FxVec3 v)
{
	float f[4] = {v.x, v.y, v.z, 0.0f};
	memcpy(out, f, 16);
	out[2] = out[3] = 0;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	fx_host_native_inner(handler, args, slots, out);
	note(handler, slots);
	if (!out) return;
	memset(out, 0, 32);
	World* w = (args && slots >= 2) ? find(args[0], args[1]) : 0;
	switch (handler) {
	case H_VEH_PED_IS_IN: out[0] = player_vehicle.slot[0]; out[1] = player_vehicle.slot[1]; break;
	case H_SKIP_VEHICLE: out[0] = last_vehicle.slot[0]; out[1] = last_vehicle.slot[1]; break;
	case H_IS_VEHICLE: out[0] = w && !w->gone; break;
	case H_POPULATION:
		if (w) out[0] = (uint64_t)w->population;
		else
			for (int i = 0; i < world_n; i++)
				if (world[i].driver.slot[0] == args[0] && world[i].driver.slot[1] == args[1])
					out[0] = (uint64_t)world[i].driver_population;
		break;
	case H_SEAT:
		if (w && (int32_t)args[2] == -1) { out[0] = w->driver.slot[0]; out[1] = w->driver.slot[1]; }
		break;
	case H_SPEED: if (w) { uint32_t b; memcpy(&b, &w->speed, 4); out[0] = b; } break;
	case H_SPEED_VECTOR: if (w) put_vec(out, w->velocity); break;
	case H_FORWARD: if (w) put_vec(out, w->forward); break;
	case H_SHAKE_ACTIVE: out[0] = (uint64_t)shake_active; break;
	default: break;
	}
}

int fx_coords(FxEntity e, FxVec3* out)
{
	World* w = find(e.slot[0], e.slot[1]);
	if (!fx_valid(e)) return 0;
	*out = w ? w->pos : fx_host_player_pos;
	return 1;
}

/* ---- helpers ---- */
static int failures;
#define CHECK(cond) \
	do { \
		if (!(cond)) { \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			++failures; \
		} \
	} while (0)

static uint64_t fbits(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
static float bitsf(uint64_t v) { uint32_t b = (uint32_t)v; float f; memcpy(&f, &b, 4); return f; }
static void xy(uint64_t v, float* x, float* y) { float f[2]; memcpy(f, &v, 8); *x = f[0]; *y = f[1]; }
static int near_(float a, float b) { float d = a - b; return d < 0.001f && d > -0.001f; }

static FxEntity ent(int n) { return (FxEntity){{0xA000u + (uint64_t)n, 0xB0000000u + (uint64_t)n}}; }
static FxEntity ped(int n) { return (FxEntity){{0xC000u + (uint64_t)n, 0xD0000000u + (uint64_t)n}}; }

static World* add_vehicle(int n)
{
	World* w = &world[world_n++];
	memset(w, 0, sizeof *w);
	w->e = ent(n);
	w->population = 5; /* ambient */
	w->pos = fx_host_player_pos;
	fx_host_vehicles[fx_host_vehicle_count++] = w->e;
	return w;
}

static void start(void)
{
	fx_host_reset();
	fun_effects_reset();
	fun_menu_reset();
	world_n = 0;
	shake_active = 0;
	player_vehicle = last_vehicle = (FxEntity){{0, 0}};
	fx_host_player = (FxEntity){{0x1111, 0x2222}};
	fx_host_player_pos = (FxVec3){10.0f, 20.0f, 30.0f};
}

static int count(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; i++) n += fx_host_calls[i].handler == handler;
	return n;
}
static const FxHostCall* nth(uint64_t handler, int n)
{
	for (int i = 0; i < fx_host_count; i++)
		if (fx_host_calls[i].handler == handler && n-- == 0) return &fx_host_calls[i];
	return 0;
}
static int for_entity(uint64_t handler, FxEntity e)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; i++)
		n += fx_host_calls[i].handler == handler && fx_host_calls[i].args[0] == e.slot[0] &&
		     fx_host_calls[i].args[1] == e.slot[1];
	return n;
}
/* ticks with the recorder emptied before each one; returns the largest native count of a single tick */
static int ticks(int n)
{
	int worst = 0;
	for (int i = 0; i < n; i++) {
		fx_host_count = 0;
		fun_effects_tick();
		if (fx_host_count > worst) worst = fx_host_count;
	}
	return worst;
}
/* same, but keeps every call of the run (up to the recorder's 256) */
static void run(int n)
{
	for (int i = 0; i < n; i++) fun_effects_tick();
}

/* v0.6 FUN_00164185, written out again here on purpose */
static uint32_t rng_state;
static uint32_t rng(uint32_t n)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state % n;
}

/* ---- tests ---- */
static void test_action_routing(void)
{
	start();
	for (int arg = 0; arg <= 16; arg++) {
		fun_effects_reset();
		int took = fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, arg);
		CHECK(took == (arg >= 11 && arg <= 14));
		CHECK(fun_effects_busy() == took);
	}
	fun_effects_reset();
	CHECK(!fun_effects_action(FUN_MENU_INSANITY_PAGE, 45, 11)); /* another page */
	CHECK(!fun_effects_action(FUN_MENU_NEARBY_PAGE, 52, 11));   /* another action */
	CHECK(!fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 10));   /* Explode nearby vehicles: not ours */
	CHECK(!fun_effects_action(FUN_MENU_INSANITY_PAGE, 45, 15)); /* Launch everything: not ours */
	CHECK(fx_host_count == 0); /* the action itself never calls the game */
	CHECK(!fun_effects_busy());
}

static void test_idle_makes_no_call(void)
{
	start();
	add_vehicle(1);
	CHECK(ticks(200) == 0);
	CHECK(fx_host_ok == 0 && fx_host_fail == 0);
}

int fx_host_nearby_vehicles_inner(float radius, FxEntity* out, int max);
static float requested_radius;

int fx_nearby_vehicles(float radius, FxEntity* out, int max)
{
	requested_radius = radius;
	return fx_host_nearby_vehicles_inner(radius, out, max);
}

static void test_nearby_radius(void)
{
	const int arg[] = {11, 12, 13, 14};
	const int slider[] = {35, 275, 300, 300};
	const float expected[] = {35.0f, 100.0f, 100.0f, 300.0f};
	for (unsigned i = 0; i < sizeof arg / sizeof arg[0]; ++i) {
		start();
		requested_radius = -1.0f;
		g_funNearbyRadius = slider[i];
		CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, arg[i]));
		fun_effects_tick();
		CHECK(requested_radius == expected[i]);
	}
}

static void test_launch(void)
{
	start();
	World* a = add_vehicle(1);
	World* own = add_vehicle(2);
	World* mission = add_vehicle(3);
	World* b = add_vehicle(4);
	World* escort = add_vehicle(5);
	World* c = add_vehicle(6);
	player_vehicle = own->e;
	mission->population = 7;  /* raw 6 in v0.6 terms: not ambient */
	escort->driver = ped(5);
	escort->driver_population = 7; /* a non-ambient ped at the wheel */
	c->driver = ped(6);
	c->driver_population = 5;

	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 11));
	fun_effects_tick();
	/* two entities per tick: a, then b (own, mission skipped) */
	CHECK(count(H_SET_VELOCITY) == 2);
	CHECK(count(H_WAKE) == 2);
	CHECK(fun_effects_busy());
	run(3);
	CHECK(!fun_effects_busy());
	CHECK(count(H_SET_VELOCITY) == 3);
	CHECK(for_entity(H_SET_VELOCITY, a->e) == 1 && for_entity(H_SET_VELOCITY, b->e) == 1 &&
	      for_entity(H_SET_VELOCITY, c->e) == 1);
	CHECK(for_entity(H_SET_VELOCITY, own->e) == 0 && for_entity(H_WAKE, own->e) == 0);
	CHECK(for_entity(H_SET_VELOCITY, mission->e) == 0);
	CHECK(for_entity(H_SET_VELOCITY, escort->e) == 0);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);

	/* exact slots: WAKE {e0, e1} right before SET_ENTITY_VELOCITY {e0, e1, x|y, z}, values from v0.6's rng */
	rng_state = 0x9e3779b9u;
	FxEntity order[3] = {a->e, b->e, c->e};
	for (int i = 0; i < 3; i++) {
		const FxHostCall* v = nth(H_SET_VELOCITY, i);
		const FxHostCall* w = nth(H_WAKE, i);
		float x, y, ex, ey, ez;
		ex = (float)rng(9) - 4.0f;
		ey = (float)rng(9) - 4.0f;
		ez = (float)rng(10) + 16.0f;
		CHECK(v && w && w + 1 == v);
		if (!v || !w) continue;
		CHECK(w->slots == 2 && w->args[0] == order[i].slot[0] && w->args[1] == order[i].slot[1]);
		CHECK(v->slots == 4 && v->args[0] == order[i].slot[0] && v->args[1] == order[i].slot[1]);
		xy(v->args[2], &x, &y);
		CHECK(x == ex && y == ey && bitsf(v->args[3]) == ez);
		CHECK(v->args[3] >> 32 == 0);
		CHECK(x >= -4.0f && x <= 4.0f && y >= -4.0f && y <= 4.0f && ez >= 16.0f && ez <= 25.0f);
	}
	/* nothing after the command ended */
	CHECK(ticks(50) == 0);
}

static void test_engines_tyres_alarms(void)
{
	/* Kill engines: {veh, veh, 0}, 3 slots, at most 8 vehicles, 100 m cap */
	start();
	for (int i = 0; i < 12; i++) add_vehicle(i);
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 12));
	run(12);
	CHECK(!fun_effects_busy());
	CHECK(count(H_ENGINE) == 8);
	for (int i = 0; i < 8; i++) {
		const FxHostCall* c = nth(H_ENGINE, i);
		CHECK(c && c->slots == 3 && c->args[0] == ent(i).slot[0] && c->args[1] == ent(i).slot[1] && c->args[2] == 0);
	}
	CHECK(count(H_SET_VELOCITY) == 0 && count(H_WAKE) == 0 && count(H_TYRES) == 0 && count(H_ALARM) == 0);
	CHECK(fx_host_ok == 1);

	/* Burst tyres: 9 slots {veh, veh, 0x85be39be, 1.0f, 1, 0, 0, 0, 0} */
	start();
	add_vehicle(1);
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 13));
	run(3);
	CHECK(count(H_TYRES) == 1);
	const FxHostCall* t = nth(H_TYRES, 0);
	CHECK(t && t->slots == 9 && t->args[0] == ent(1).slot[0] && t->args[1] == ent(1).slot[1]);
	CHECK(t && t->args[2] == 0x85be39beu && t->args[3] == fbits(1.0f) && t->args[4] == 1);
	CHECK(t && t->args[5] == 0 && t->args[6] == 0 && t->args[7] == 0 && t->args[8] == 0);

	/* Car alarms: {veh, veh}, 2 slots, up to 32 */
	start();
	for (int i = 0; i < 32; i++) add_vehicle(i);
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 14));
	int worst = ticks(40);
	CHECK(!fun_effects_busy());
	CHECK(fx_host_ok == 1);
	CHECK(worst <= 4 * 19 + 3 + 2); /* 4 filter runs of at most 19 natives, 3 context natives, 2 effects */
	start();
	for (int i = 0; i < 3; i++) add_vehicle(i);
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 14));
	run(4);
	CHECK(count(H_ALARM) == 3);
	const FxHostCall* al = nth(H_ALARM, 2);
	CHECK(al && al->slots == 2 && al->args[0] == ent(2).slot[0] && al->args[1] == ent(2).slot[1]);

	/* nothing nearby: fail sound, no effect native */
	start();
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 12));
	run(2);
	CHECK(fx_host_fail == 1 && fx_host_ok == 0 && count(H_ENGINE) == 0);
	CHECK(!fun_effects_busy());

	/* a second command while one runs is taken up afterwards, not dropped and not mixed in */
	start();
	for (int i = 0; i < 4; i++) add_vehicle(i);
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 12));
	fun_effects_tick();
	CHECK(fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 14));
	/* A third input cannot replace the waiting alarm. */
	CHECK(!fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 13));
	run(8);
	CHECK(count(H_ENGINE) == 4 && count(H_ALARM) == 4 && count(H_TYRES) == 0);
	CHECK(nth(H_ENGINE, 3) < nth(H_ALARM, 0));
}

static void test_disco(void)
{
	start();
	World* a = add_vehicle(1);
	World* b = add_vehicle(2);
	g_funDiscoLights = 1;
	int seen[3] = {0, 0, 0};
	for (int tick = 1; tick <= 64; tick++) {
		fx_host_count = 0;
		fun_effects_tick();
		for (int i = 0; i < fx_host_count; i++) {
			const FxHostCall* c = &fx_host_calls[i];
			if (c->handler != H_LIGHTS) continue;
			CHECK(c->slots == 3);
			CHECK(c->args[2] == 1 || c->args[2] == 2);
			CHECK(c->args[2] == (((uint32_t)tick >> 3) & 1) + 1);
			if (c->args[2] < 3) seen[c->args[2]]++;
		}
		CHECK(count(H_LIGHTS) <= 2); /* one slot in eight per tick */
	}
	CHECK(seen[1] > 0 && seen[2] > 0);
	/* both vehicles were adopted (one per 10 ticks) */
	fx_host_count = 0;
	run(8);
	CHECK(for_entity(H_LIGHTS, a->e) == 1 && for_entity(H_LIGHTS, b->e) == 1);
	/* off: one {veh, veh, 0} each, then silence */
	g_funDiscoLights = 0;
	fx_host_count = 0;
	fun_effects_tick();
	CHECK(count(H_LIGHTS) == 2);
	CHECK(nth(H_LIGHTS, 0)->args[2] == 0 && nth(H_LIGHTS, 1)->args[2] == 0);
	CHECK(for_entity(H_LIGHTS, a->e) == 1 && for_entity(H_LIGHTS, b->e) == 1);
	CHECK(ticks(100) == 0);

	/* Adopted at tick 10, but never written before being switched off. */
	start();
	add_vehicle(1);
	g_funDiscoLights = 1;
	ticks(10);
	g_funDiscoLights = 0;
	CHECK(ticks(4) == 0);

	/* a tracked vehicle that left the world is dropped without a lights call */
	start();
	a = add_vehicle(1);
	g_funDiscoLights = 1;
	ticks(20);
	a->gone = 1;
	fx_host_vehicle_count = 0;
	fx_host_count = 0;
	run(40);
	CHECK(count(H_LIGHTS) == 0);
}

static void test_magnet(void)
{
	start();
	World* v = add_vehicle(1);
	World* far = add_vehicle(2);
	World* own = add_vehicle(3);
	v->pos = (FxVec3){30.0f, 20.0f, 30.0f};   /* 20 m east of the player */
	far->pos = (FxVec3){50.0f, 20.0f, 30.0f}; /* 40 m: outside the 30 m pull */
	player_vehicle = own->e;
	own->velocity = (FxVec3){1.0f, 2.0f, 3.0f};
	g_funMagnetMode = 1;
	run(2);
	CHECK(count(H_SET_VELOCITY) == 1 && count(H_WAKE) == 1);
	const FxHostCall* c = nth(H_SET_VELOCITY, 0);
	CHECK(c && c->slots == 4 && c->args[0] == v->e.slot[0] && c->args[1] == v->e.slot[1]);
	if (c) {
		float x, y;
		xy(c->args[2], &x, &y);
		float dist = 20.0f + 0.01f, strength = (dist - 5.0f) * 1.2f;
		CHECK(near_(x, 1.0f - strength * (20.0f / dist)));
		CHECK(near_(y, 2.0f));
		CHECK(near_(bitsf(c->args[3]), 3.0f + 1.0f)); /* +1 lift beyond 8 m */
	}
	const FxHostCall* sv = nth(H_SPEED_VECTOR, 0);
	CHECK(sv && sv->slots == 3 && sv->args[0] == own->e.slot[0] && sv->args[2] == 0);
	CHECK(for_entity(H_SET_VELOCITY, far->e) == 0 && for_entity(H_SET_VELOCITY, own->e) == 0);

	/* strength is clamped to 0 inside 5 m and to 25 at range */
	start();
	v = add_vehicle(1);
	v->pos = (FxVec3){13.0f, 20.0f, 30.0f};
	g_funMagnetMode = 1;
	run(2);
	c = nth(H_SET_VELOCITY, 0);
	CHECK(c != 0);
	if (c) {
		float x, y;
		xy(c->args[2], &x, &y);
		CHECK(near_(x, 0.0f) && near_(y, 0.0f) && near_(bitsf(c->args[3]), 0.0f));
	}
	start();
	v = add_vehicle(1);
	v->pos = (FxVec3){10.0f, 49.0f, 30.0f};
	g_funMagnetMode = 1;
	run(2);
	c = nth(H_SET_VELOCITY, 0);
	CHECK(c != 0);
	if (c) {
		float x, y;
		xy(c->args[2], &x, &y);
		CHECK(near_(x, 0.0f) && near_(y, -25.0f * (29.0f / 29.01f)));
	}

	/* bounded rate and bounded work with a full scan, and a clean stop */
	start();
	for (int i = 0; i < 32; i++) add_vehicle(i)->pos = (FxVec3){20.0f, 20.0f, 30.0f};
	g_funMagnetMode = 1;
	int writes = 0, active = 0;
	for (int tick = 0; tick < 60; tick++) {
		fx_host_count = 0;
		fun_effects_tick();
		int n = count(H_SET_VELOCITY);
		CHECK(n <= 6);
		CHECK(fx_host_count <= 4 * 19 + 3 + 1 + 6 * 2); /* filter, context, own velocity, 6 wake+velocity */
		writes += n;
		active += n > 0;
	}
	CHECK(writes > 0);
	CHECK(active <= 30); /* every second tick at most */
	g_funMagnetMode = 0;
	CHECK(ticks(100) == 0);

	/* The same handle can gain a protected driver after an earlier pass. */
	start();
	v = add_vehicle(1);
	v->pos.x += 15.0f;
	g_funMagnetMode = 1;
	run(2);
	CHECK(count(H_SET_VELOCITY) == 1);
	v->driver = fx_host_player;
	CHECK(ticks(2) > 0);
	CHECK(for_entity(H_SET_VELOCITY, v->e) == 0);
}

static void test_crazy_traffic(void)
{
	start();
	World* v = add_vehicle(1);
	World* slow = add_vehicle(2);
	World* empty = add_vehicle(3);
	World* fast = add_vehicle(4);
	v->driver = ped(1); v->driver_population = 5;
	v->speed = 10.0f; v->velocity = (FxVec3){0.0f, 10.0f, 0.5f}; v->forward = (FxVec3){0.0f, 1.0f, 0.0f};
	slow->driver = ped(2); slow->driver_population = 5; slow->speed = 2.0f;
	empty->speed = 10.0f;
	fast->driver = ped(4); fast->driver_population = 5; fast->speed = 60.0f;
	g_funCrazyTraffic = 1;
	run(2);
	CHECK(count(H_SET_VELOCITY) == 1);
	CHECK(count(H_WAKE) == 0); /* FUN_0016ca09 does not wake */
	const FxHostCall* c = nth(H_SET_VELOCITY, 0);
	CHECK(c && c->slots == 4 && c->args[0] == v->e.slot[0]);
	if (c) {
		float x, y;
		xy(c->args[2], &x, &y);
		CHECK(near_(x, 0.0f) && near_(y, 13.0f) && near_(bitsf(c->args[3]), 0.5f));
	}
	const FxHostCall* sp = nth(H_SPEED, 0);
	CHECK(sp && sp->slots == 2);
	const FxHostCall* fw = nth(H_FORWARD, 0);
	CHECK(fw && fw->slots == 2 && fw->args[0] == v->e.slot[0]);
	g_funCrazyTraffic = 0;
	CHECK(ticks(100) == 0);
}

static void test_drunk(void)
{
	start();
	g_funDrunkMode = 1;
	fun_effects_tick();
	CHECK(count(H_SHAKE_STOP) == 0);
	CHECK(count(H_SHAKE_ACTIVE) == 1 && nth(H_SHAKE_ACTIVE, 0)->slots == 0);
	const FxHostCall* c = nth(H_SHAKE_START, 0);
	CHECK(c && c->slots == 2 && c->args[0] == 0x38208c89u && c->args[1] == fbits(1.0f));
	c = nth(H_POSTFX_SET, 0);
	CHECK(c && c->slots == 1 && c->args[0] == 0x926b7772u);
	c = nth(H_POSTFX_LEVEL, 0);
	CHECK(c && c->slots == 1 && c->args[0] == fbits(1.0f));
	c = nth(H_PED_DRUNK, 0);
	CHECK(c && c->slots == 4 && c->args[0] == 0x1111 && c->args[1] == 0x2222 && c->args[2] == 1 &&
	      c->args[3] == fbits(1.0f));
	CHECK(count(H_EXPLOSION) == 0);

	/* while on: the shake is only re-checked every 30 ticks and restarted when the game dropped it */
	shake_active = 1;
	fx_host_count = 0;
	run(29);
	CHECK(count(H_SHAKE_ACTIVE) == 0 && count(H_SHAKE_START) == 0 && count(H_PED_DRUNK) == 0);
	shake_active = 0;
	run(2);
	CHECK(count(H_SHAKE_ACTIVE) == 1 && count(H_SHAKE_START) == 1);

	/* The timed stumble is tested separately in test_fun_extra.py. */
	fx_host_count = 0;
	run(200);
	CHECK(count(H_EXPLOSION) == 0);

	/* off: stop the shake {1}, clear the post effect, {ped, ped, 0, 0}; then silence */
	g_funDrunkMode = 0;
	fx_host_count = 0;
	fun_effects_tick();
	c = nth(H_SHAKE_STOP, 0);
	CHECK(c && c->slots == 1 && c->args[0] == 1);
	CHECK(count(H_POSTFX_CLEAR) == 1 && nth(H_POSTFX_CLEAR, 0)->slots == 0);
	c = nth(H_PED_DRUNK, 0);
	CHECK(c && c->slots == 4 && c->args[0] == 0x1111 && c->args[2] == 0 && c->args[3] == 0);
	CHECK(count(H_SHAKE_START) == 0 && count(H_POSTFX_SET) == 0);
	CHECK(ticks(400) == 0);

	/* in a vehicle there is no stumble */
	start();
	player_vehicle = ent(9);
	g_funDrunkMode = 1;
	shake_active = 1;
	run(250);
	CHECK(count(H_EXPLOSION) == 0);
}

static void test_fireworks(void)
{
	start();
	g_funFireworks = 1;
	CHECK(ticks(200) == 0); /* unresolved 7/8-slot discrepancy */
}

static void test_slow_motion(void)
{
	static const float scale[4] = {1.0f, 0.75f, 0.5f, 0.25f};
	for (int choice = 1; choice <= 3; choice++) {
		start();
		g_funSlowMotion = choice;
		fun_effects_tick();
		CHECK(fx_host_count == 1);
		const FxHostCall* c = nth(H_TIME_SCALE, 0);
		CHECK(c && c->slots == 1 && c->args[0] == fbits(scale[choice]));
		fx_host_count = 0;
		run(60);
		CHECK(count(H_TIME_SCALE) == 2); /* re-asserted every 30 ticks, not every tick */
		g_funSlowMotion = 0;
		fx_host_count = 0;
		fun_effects_tick();
		c = nth(H_TIME_SCALE, 0);
		CHECK(fx_host_count == 1 && c && c->args[0] == fbits(1.0f));
		CHECK(ticks(100) == 0);
	}
	/* out of range is Off */
	start();
	g_funSlowMotion = 9;
	fun_effects_tick();
	CHECK(count(H_TIME_SCALE) == 0);
	g_funSlowMotion = -1;
	fun_effects_tick();
	CHECK(count(H_TIME_SCALE) == 0);
}

static void test_menu_slow_override(void)
{
	start();
	g_funSlowMotion = 1;
	fun_effects_tick();
	fun_effects_set_menu_slow(1);
	fun_effects_tick();
	g_funSlowMotion = 2;
	fun_effects_tick();
	fun_effects_set_menu_slow(0);
	fun_effects_tick();
	fx_host_player = (FxEntity){{0, 0}};
	g_funSlowMotion = 0;
	fun_effects_tick();
	static const float want[] = {0.75f, 0.25f, 0.5f, 1.0f};
	CHECK(count(H_TIME_SCALE) == 4);
	for (int i = 0; i < 4; ++i) {
		const FxHostCall* c = nth(H_TIME_SCALE, i);
		CHECK(c && c->args[0] == fbits(want[i]));
	}
}

static void test_manual_postfx_wins(void)
{
	start();
	g_funDrunkMode = 1;
	fun_effects_tick();
	CHECK(count(H_POSTFX_SET) == 1);
	fun_effects_postfx_override();
	g_funDrunkMode = 0;
	fun_effects_tick();
	CHECK(count(H_POSTFX_CLEAR) == 0);
	CHECK(count(H_SHAKE_STOP) == 1 && count(H_PED_DRUNK) == 2);
}

static void test_light_aura(void)
{
	static const uint64_t rgb[5][3] = {{0, 0, 0}, {255, 255, 255}, {255, 40, 40}, {40, 80, 255}, {40, 255, 80}};
	for (int aura = 1; aura <= 4; aura++) {
		start();
		g_funLightAura = aura;
		g_funAuraRange = 12;
		fun_effects_tick();
		CHECK(fx_host_count == 1);
		const FxHostCall* c = nth(H_LIGHT, 0);
		CHECK(c && c->slots == 7);
		if (!c) continue;
		float x, y;
		xy(c->args[0], &x, &y);
		CHECK(x == 10.0f && y == 20.0f && bitsf(c->args[1]) == 30.5f);
		CHECK(c->args[2] == rgb[aura][0] && c->args[3] == rgb[aura][1] && c->args[4] == rgb[aura][2]);
		CHECK(c->args[5] == fbits(12.0f) && c->args[6] == fbits(4.0f));
	}
	/* Rainbow: triangle waves, tick 1 -> m = 1, 61, 121 */
	start();
	g_funLightAura = 5;
	fun_effects_tick();
	const FxHostCall* c = nth(H_LIGHT, 0);
	CHECK(c && c->args[2] == (1 * 255) / 90 && c->args[3] == (61 * 255) / 90 && c->args[4] == (59 * 255) / 90);
	/* Strobe: white, dark while bit 3 of the tick is clear */
	start();
	g_funLightAura = 6;
	for (int tick = 1; tick <= 32; tick++) {
		fx_host_count = 0;
		fun_effects_tick();
		CHECK(count(H_LIGHT) == ((tick & 8) != 0));
		if (count(H_LIGHT)) CHECK(nth(H_LIGHT, 0)->args[2] == 255 && nth(H_LIGHT, 0)->args[4] == 255);
	}
	/* Police: red / blue on bit 3 */
	start();
	g_funLightAura = 7;
	for (int tick = 1; tick <= 32; tick++) {
		fx_host_count = 0;
		fun_effects_tick();
		c = nth(H_LIGHT, 0);
		CHECK(c != 0);
		if (c) CHECK(c->args[2] == ((tick & 8) ? 40u : 255u) && c->args[4] == ((tick & 8) ? 255u : 40u));
	}
	g_funLightAura = 0;
	CHECK(ticks(100) == 0);
}

static void test_no_player_no_call(void)
{
	start();
	add_vehicle(1);
	fx_host_player = (FxEntity){{0, 0}};
	g_funMagnetMode = g_funFireworks = g_funDrunkMode = g_funDiscoLights = g_funCrazyTraffic = 1;
	g_funSlowMotion = 2;
	g_funLightAura = 1;
	fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 11);
	CHECK(ticks(50) == 1); /* global time scale is independent of the player */
	CHECK(fx_host_count == 0);
}

static void test_rows_left_as_requests(void)
{
	/* Pinball mode, No gravity (nearby), Money rain and Fly UFO have no proven game call: toggling them, with
	 * vehicles around, must not reach the game. */
	start();
	for (int i = 0; i < 8; i++) add_vehicle(i);
	g_funPinballMode = g_funNoGravity = g_funMoneyRain = g_funFlyUfo = 1;
	CHECK(ticks(200) == 0);
	/* and rows of the other Fun modules are not picked up here either */
	g_funLaunchLoop = g_funMeteorShower = g_funBlackHole = g_funEveryoneFlees = g_funChaosMode = 1;
	CHECK(ticks(200) == 0);
}

static void test_everything_at_once_stays_bounded(void)
{
	start();
	for (int i = 0; i < 32; i++) {
		World* w = add_vehicle(i);
		w->pos = (FxVec3){10.0f + (float)(i + 6), 20.0f, 30.0f};
		w->driver = ped(i);
		w->driver_population = 5;
		w->speed = 10.0f;
		w->forward = (FxVec3){1.0f, 0.0f, 0.0f};
	}
	g_funMagnetMode = g_funCrazyTraffic = g_funDiscoLights = g_funDrunkMode = g_funFireworks = 1;
	g_funSlowMotion = 1;
	g_funLightAura = 7;
	fun_effects_action(FUN_MENU_NEARBY_PAGE, 45, 11);
	int worst = 0;
	for (int tick = 0; tick < 300; tick++) {
		fx_host_count = 0;
		fun_effects_tick();
		if (fx_host_count > worst) worst = fx_host_count;
		CHECK(count(H_SET_VELOCITY) <= 6 + 2);
	}
	CHECK(worst <= 150); /* far below the recorder's 256, so the counts above are complete */
	g_funMagnetMode = g_funCrazyTraffic = g_funDiscoLights = g_funDrunkMode = g_funFireworks = 0;
	g_funSlowMotion = g_funLightAura = 0;
	fun_effects_tick(); /* the undo tick */
	CHECK(ticks(300) == 0);
	printf("worst natives in one tick: %d\n", worst);
}

int main(void)
{
	test_action_routing();
	test_idle_makes_no_call();
	test_nearby_radius();
	test_launch();
	test_engines_tyres_alarms();
	test_disco();
	test_magnet();
	test_crazy_traffic();
	test_drunk();
	test_fireworks();
	test_slow_motion();
	test_menu_slow_override();
	test_manual_postfx_wins();
	test_light_aura();
	test_no_player_no_call();
	test_rows_left_as_requests();
	test_everything_at_once_stays_bounded();
	for (int i = 0; i < used_n; i++) printf("slots 0x%llx %d\n", (unsigned long long)used[i].handler, used[i].slots);
	if (failures) {
		printf("fun effects: %d failure(s)\n", failures);
		return 1;
	}
	printf("fun effects: ok\n");
	return 0;
}
