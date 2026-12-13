/* Host probe against fx_host_stub.c. No game address is executed. */
#include <assert.h>
#include <stdio.h>
#include "../src/fx.h"
#include "../src/fun_menu.h"
#include "../src/fun_ped_effects.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail, fx_host_ped_count;
extern FxEntity fx_host_peds[32], fx_host_player;
extern FxVec3 fx_host_player_pos;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern int fx_host_rules;
void fx_host_reset(void);
void record_native(uintptr_t, const uint64_t*, int, uint64_t[4]);
int stub_nearby_peds(float, FxEntity*, int);

#define VEH 0x6eeeb50u
#define MODEL 0x705c570u
#define KILL 0x6f5e690u
#define EXPLODE 0x6f54b00u
#define IGNITE 0x6f54400u
#define ON_FIRE 0x6f54230u
#define FLEE 0x6fc04f0u
#define DOWN 0x70373f0u
#define JUMP 0x711a130u
#define GROUND 0x71739e0u
#define SPEED 0x6f64340u
#define PRE_LAUNCH 0x708f5f0u
#define VELOCITY 0x6f61490u

static float radius, ground_z;
static int cap, ground_code;
int fx_nearby_peds(float r, FxEntity* out, int max)
{
	radius = r; cap = max;
	return stub_nearby_peds(r, out, max);
}
void fx_native(uintptr_t h, const uint64_t* a, int n, uint64_t out[4])
{
	record_native(h, a, n, out);
	if (h == GROUND) {
		assert(n == 4 && a[2] == 1 && out);
		out[0] = (uint64_t)ground_code;
		if (ground_code) *(float*)(uintptr_t)a[3] = ground_z;
	}
}
static void setup(int n)
{
	fx_host_reset(); fx_host_ped_count = n;
	for (int i = 0; i < n; ++i) fx_host_peds[i] = (FxEntity){{0x1000u + (unsigned)i, 0x2000u + (unsigned)i}};
}
static void rule(uint64_t handler, uint64_t result0, uint64_t result1)
{
	int i = fx_host_rules++;
	fx_host_rule_handler[i] = handler;
	fx_host_rule_result[i][0] = result0;
	fx_host_rule_result[i][1] = result1;
}
static FxHostCall* nth(uint64_t handler, int i)
{
	for (int j = 0; j < fx_host_count; ++j)
		if (fx_host_calls[j].handler == handler && i-- == 0) return &fx_host_calls[j];
	return 0;
}
static int count(uint64_t h) { int n = 0; while (nth(h, n)) ++n; return n; }
static int entity(const FxHostCall* c, FxEntity e)
{
	return c->args[0] == e.slot[0] && c->args[1] == e.slot[1];
}
static void ticks(int n) { for (int i = 0; i < n; ++i) fun_ped_effects_tick(); }
static int nearby(int arg) { return fun_ped_effects_action(FUN_MENU_NEARBY_PAGE, 45, arg); }

static void test_kill(void)
{
	setup(32); g_funNearbyRadius = 30;
	assert(nearby(5) == 1 && fx_host_ok == 1 && fx_host_fail == 0);
	assert(radius == 30.0f && cap == 32 && count(KILL) == 32);
	for (int i = 0; i < 32; ++i) {
		FxHostCall* c = nth(KILL, i);
		assert(entity(c, fx_host_peds[i]) && c->slots == 7);
		for (int j = 2; j < 7; ++j) assert(c->args[j] == 0);
		assert(nth(VEH, i)->slots == 3 && nth(VEH, i)->args[2] == 0);
	}
	assert(!nearby(6) && !count(EXPLODE)); /* second command in the same tick is refused */
	g_funEveryoneFlees = 1; ticks(1); assert(!count(FLEE));
	g_funEveryoneFlees = 0;
	setup(1); g_funNearbyRadius = 200; rule(VEH, 0, 1);
	assert(!nearby(5) && radius == 150.0f && !count(KILL) && fx_host_fail == 1); ticks(1);
	setup(1); rule(MODEL, 0x6f0783f5, 0);
	assert(!nearby(5) && !count(KILL)); ticks(1);
	setup(0);
	assert(!nearby(5) && !fx_host_count && fx_host_fail == 1); ticks(1);
}

static void check_explosion(FxHostCall* c, uint64_t type, float z, float shake)
{
	assert(c && c->slots == 9 && entity(c, fx_host_peds[0]));
	assert(c->args[2] == fx_xy(10, 20) && c->args[3] == fx_float(z));
	assert(c->args[4] == type && c->args[5] == fx_float(1) && c->args[6] == 1 && c->args[7] == 0);
	assert(c->args[8] == fx_float(shake));
}
static void test_explode_fire(void)
{
	setup(32);
	assert(nearby(6) && count(EXPLODE) == 16);
	check_explosion(nth(EXPLODE, 0), 0, 30, 0.4f); ticks(1);
	setup(1); rule(ON_FIRE, 1, 0);
	assert(nearby(9));
	FxHostCall* c = nth(IGNITE, 0);
	assert(c && c->slots == 5 && entity(c, fx_host_peds[0]));
	assert(c->args[2] == fx_float(1) && !c->args[3] && !c->args[4]);
	ticks(9); assert(!count(ON_FIRE));
	ticks(1); assert(count(ON_FIRE) == 1 && !count(EXPLODE));
	assert(nth(ON_FIRE, 0)->slots == 2 && entity(nth(ON_FIRE, 0), fx_host_peds[0]));
	setup(1); rule(MODEL, 0x1234, 0); assert(nearby(9)); ticks(10);
	check_explosion(nth(EXPLODE, 0), 2, 30.0f - 0.9f, 0.1f);
	ticks(20); assert(count(ON_FIRE) == 1 && count(EXPLODE) == 1);
	setup(1); assert(nearby(9)); ticks(10);
	assert(count(ON_FIRE) == 1 && !count(EXPLODE)); /* stale handle: model resolution returns 0 */
	setup(32); rule(MODEL, 0x1234, 0); assert(nearby(9) && count(IGNITE) == 16);
	ticks(10); assert(count(ON_FIRE) == 1);
	ticks(15); assert(count(ON_FIRE) == 16);
}

static void test_jump(void)
{
	setup(3); ground_code = 2; ground_z = 29.5f;
	rule(SPEED, fx_xy(2, 3), fx_float(-0.25f));
	g_funNearbyRadius = 200; g_funJumpAround = 1;
	ticks(7); assert(!fx_host_count);
	ticks(1); assert(radius == 40.0f && cap <= 30 && count(JUMP) == 2 && !count(GROUND));
	FxHostCall* first = nth(JUMP, 0); FxHostCall* second = nth(JUMP, 1);
	assert(first->slots == 2 && second->slots == 2 && first->args[0] != second->args[0]);
	ticks(8);
	assert(count(JUMP) <= 3); /* no repeated task for either first recipient */
	FxHostCall* g = nth(GROUND, 0);
	assert(g && g->slots == 4 && g->args[0] == fx_xy(10, 20) && g->args[1] == fx_float(31) && g->args[2] == 1);
	FxHostCall* s = nth(SPEED, 0); FxHostCall* p = nth(PRE_LAUNCH, 0); FxHostCall* v = nth(VELOCITY, 0);
	assert(s && s->slots == 3 && !s->args[2] && entity(s, fx_host_peds[0]));
	assert(p && p->slots == 2 && entity(p, fx_host_peds[0]));
	assert(v && v->slots == 4 && entity(v, fx_host_peds[0]));
	assert(v->args[2] == fx_xy(2, 3) && v->args[3] == fx_float(5.75f));
	g_funJumpAround = 0; setup(3); ticks(16); assert(!fx_host_count);
	g_funJumpAround = 1; ground_code = 2; ground_z = 20;
	rule(DOWN, 1, 0); ticks(16);
	assert(!count(JUMP) && count(GROUND) == 1 && !count(SPEED));
	g_funJumpAround = 0; ticks(1);
	setup(3); g_funJumpAround = 1; ground_z = 29.5f;
	rule(VEH, 1, 0); rule(SPEED, 0, fx_float(-2.0f)); ticks(16);
	assert(!count(JUMP) && count(SPEED) == 1 && !count(VELOCITY));
	g_funJumpAround = 0; ticks(1);
}

static void test_flee_and_requests(void)
{
	setup(2); g_funEveryoneFlees = 1; ticks(3);
	assert(count(FLEE) == 3 && fx_host_count == 3);
	for (int i = 0; i < 3; ++i) {
		FxHostCall* c = nth(FLEE, i);
		assert(c->slots == 2 && entity(c, fx_host_player));
	}
	setup(2); g_funEveryoneFlees = 0;
	g_funStripLoop = g_funZombieMode = g_funMassacre = 1;
	assert(!nearby(7) && !nearby(8) && !nearby(10));
	assert(!fun_ped_effects_action(FUN_MENU_CHAOS_PAGE, 45, 1));
	assert(!fun_ped_effects_action(FUN_MENU_CHAOS_PAGE, 45, 2));
	assert(!fun_ped_effects_action(FUN_MENU_INSANITY_PAGE, 45, 15));
	assert(!fun_ped_effects_action(FUN_MENU_WORLD_PAGE, 45, 5));
	assert(!fun_ped_effects_action(FUN_MENU_NEARBY_PAGE, 52, 8));
	assert(!fun_ped_effects_action(FUN_MENU_NEARBY_PAGE, 52, 11));
	ticks(160);
	assert(!fx_host_count && !fx_host_ok && !fx_host_fail);
}

int main(void)
{
	test_kill(); test_explode_fire(); test_jump(); test_flee_and_requests();
	puts("fun_ped_effects ok");
	return 0;
}
