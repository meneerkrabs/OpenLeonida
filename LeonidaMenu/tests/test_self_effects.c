/* Host test for src/self_effects.c: links the real module against tests/fx_host_stub.c and
 * checks, per row, the exact handler, slot count and slot values that reach the game.
 * Float slots are always built with fx_float()/fx_xy(), never written as hex by hand. */
#include <stdio.h>
#include <string.h>

#include "fx.h"
#include "self_effects.h"
#include "self_menu.h"
#include "fun_effects.h"
#include "fun_menu.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count;
extern uint64_t fx_host_result[4];
extern uint64_t fx_host_rule_handler[16];
extern uint64_t fx_host_rule_result[16][4];
extern int fx_host_rules;
extern FxEntity fx_host_player;
extern FxVec3 fx_host_player_pos;
extern int fx_host_ok, fx_host_fail;
void fx_host_reset(void);

static int failures, checks;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; printf("FAIL %s:%d %s\n", __func__, __LINE__, #cond); } } while (0)

/* The full controller path is driven by test_self_stance.py. Here the
 * resolver sees no component, so not even a single write is allowed. */
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	CHECK(fn == 0xaccc70 && n == 1 && args[0]);
	return 0;
}
void fx_write8(uintptr_t addr, uint8_t value) { (void)addr; (void)value; CHECK(0); }
void fx_write32(uintptr_t addr, uint32_t value) { (void)addr; (void)value; CHECK(0); }

/* every (handler, slots) pair any test produced; printed at the end for the evidence check */
static uint64_t seen_handler[128];
static int seen_slots[128], seen_count;
static void remember(void)
{
	for (int i = 0; i < fx_host_count; i++) {
		int j = 0;
		for (; j < seen_count; j++) if (seen_handler[j] == fx_host_calls[i].handler && seen_slots[j] == fx_host_calls[i].slots) break;
		if (j == seen_count && seen_count < 128) { seen_handler[j] = fx_host_calls[i].handler; seen_slots[j] = fx_host_calls[i].slots; seen_count++; }
	}
}

static const FxEntity kPed = {{0x1111, 0x2222}};
static const FxEntity kOther = {{0x3333, 0x4444}};

static void clear_state(void)
{
	g_selfGod = g_selfInfHealth = g_selfNoRagdoll = g_selfInfBreath = g_selfInfStamina = 0;
	g_selfLockSweat = g_selfSweat = g_selfWetClothes = g_selfAutoClean = 0;
	g_selfSuperJump = g_selfSlowMotion = g_selfFreeze = g_selfSeatbelt = 0;
	g_selfIgnore = g_selfInvisible = g_selfFlashInvis = g_selfStance = g_selfThinBody = 0;
	g_selfMutePain = g_selfNoise = g_selfExplode = g_selfForcefield = g_selfBurnMode = 0;
	g_selfHealth = 100; g_selfJumpHeight = 5; g_selfInvisibleAlpha = 50;
}
static void fresh(void)
{
	remember();
	fx_host_reset();
	fx_host_player = kPed;
	fx_host_player_pos = (FxVec3){10.0f, 20.0f, 30.0f};
	clear_state();
	self_effects_reset();
}
static void wipe(void) { remember(); fx_host_count = 0; }
static void rule(uint64_t handler, uint64_t r0, uint64_t r1)
{
	int i = 0;
	for (; i < fx_host_rules; i++) if (fx_host_rule_handler[i] == handler) break;
	if (i == fx_host_rules) fx_host_rules++;
	fx_host_rule_handler[i] = handler;
	memset(fx_host_rule_result[i], 0, 32);
	fx_host_rule_result[i][0] = r0;
	fx_host_rule_result[i][1] = r1;
}
static int count(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; i++) n += fx_host_calls[i].handler == handler;
	return n;
}
/* the k-th (0-based) call of a handler, or NULL */
static const FxHostCall* nth(uint64_t handler, int k)
{
	for (int i = 0; i < fx_host_count; i++) if (fx_host_calls[i].handler == handler && k-- == 0) return &fx_host_calls[i];
	return 0;
}
static int on_ped(const FxHostCall* c, FxEntity e) { return c && c->args[0] == e.slot[0] && c->args[1] == e.slot[1]; }
static void ticks(int n) { while (n-- > 0) self_effects_tick(); }

static void test_no_player_no_calls(void)
{
	fresh();
	fx_host_player = (FxEntity){{0, 0}};
	g_selfGod = g_selfInfStamina = g_selfFreeze = g_selfInvisible = 1;
	ticks(3);
	CHECK(fx_host_count == 0);
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 1) == 0);
	CHECK(fx_host_count == 0);
}

static void test_burn_mode(void)
{
	const uint64_t scale = 0x70554a0, start = 0x6f54400, stop = 0x6f54310;
	const uint64_t status = 0x6f54230, gate = 0x6f5e260, vehicle = 0x6eeeb50;
	fresh();
	g_selfBurnMode = 1;
	ticks(1);
	const FxHostCall* c = nth(scale, 0);
	CHECK(on_ped(c, kPed) && c->slots == 4 && c->args[2] == 8 && c->args[3] == fx_float(0));
	CHECK(count(start) == 0);
	rule(vehicle, 1, 0);
	ticks(29);
	CHECK(count(start) == 0 && count(status) == 0);
	rule(vehicle, 0, 0);
	rule(gate, 1, 0);
	ticks(30);
	CHECK(count(gate) == 1 && count(start) == 0);
	rule(gate, 0, 0);
	ticks(30);
	c = nth(start, 0);
	CHECK(count(start) == 1 && on_ped(c, kPed) && c->slots == 5 && c->args[2] == fx_float(1) && !c->args[3] && !c->args[4]);
	rule(status, 1, 0);
	fx_host_player = kOther;
	wipe();
	ticks(30);
	c = nth(stop, 0);
	CHECK(count(stop) == 1 && on_ped(c, kPed) && c->slots == 4 && !c->args[2] && !c->args[3]);
	CHECK(count(scale) == 0 && count(start) == 0);
	rule(status, 0, 0);
	wipe();
	ticks(1);
	c = nth(scale, 0);
	CHECK(on_ped(c, kPed) && c->args[2] == 8 && c->args[3] == fx_float(1));
	c = nth(scale, 1);
	CHECK(on_ped(c, kOther) && c->args[2] == 8 && c->args[3] == fx_float(0));
	g_selfGod = 1;
	ticks(1);
	g_selfBurnMode = 0;
	wipe();
	ticks(1);
	CHECK(count(scale) == 0 && count(stop) == 0); /* God still owns channel 8 */
	g_selfGod = 0;
	ticks(1);
	c = nth(scale, 4);
	CHECK(on_ped(c, kOther) && c->args[2] == 8 && c->args[3] == fx_float(1));
}

static void test_idle_makes_no_calls(void)
{
	fresh();
	ticks(40);
	CHECK(fx_host_count == 0);
}

static void test_god_mode_applies_and_undoes(void)
{
	static const uint8_t ids[9] = {1, 2, 4, 7, 8, 10, 11, 12, 17};
	fresh();
	rule(0x6f5df30, 0x80, 0); /* value saved on enable */
	rule(0x6f64fb0, 1, 0);
	g_selfGod = 1;
	ticks(1);
	CHECK(fx_host_calls[0].handler == 0x6f5df30 && fx_host_calls[0].slots == 2 && on_ped(&fx_host_calls[0], kPed));
	CHECK(fx_host_calls[1].handler == 0x6f64fb0 && fx_host_calls[1].slots == 2);
	const FxHostCall* c = nth(0x6f63a70, 0);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 1);
	c = nth(0x6ef5060, 0);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 1);
	CHECK(count(0x70554a0) == 9);
	for (int i = 0; i < 9; i++) {
		c = nth(0x70554a0, i);
		CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == ids[i] && c->args[3] == fx_float(0.0f));
	}
	wipe();
	ticks(1); /* steady state between the 15-frame refreshes: silent */
	CHECK(fx_host_count == 0);
	wipe();
	g_selfGod = 0;
	ticks(1);
	c = nth(0x6f63a70, 0);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 0);
	c = nth(0x6ef5060, 0);
	CHECK(c && c->args[2] == 0);
	CHECK(count(0x70554a0) == 9);
	for (int i = 0; i < 9; i++) {
		c = nth(0x70554a0, i);
		CHECK(c && c->args[2] == ids[i] && c->args[3] == fx_float(1.0f));
	}
	c = nth(0x6f5ea90, 0);
	CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == 0x80 && c->args[3] == 0);
	c = nth(0x6f65820, 0);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 1);
	wipe();
	ticks(20);
	CHECK(fx_host_count == 0);
}

static void test_god_mode_refreshes_every_15_ticks(void)
{
	fresh();
	rule(0x6f5df30, 0x80, 0);
	rule(0x6f64fb0, 1, 0);
	g_selfGod = 1;
	ticks(1);
	wipe();
	ticks(15);
	CHECK(count(0x6f63a70) == 1);
	const FxHostCall* c = nth(0x6f5ea90, 0);
	CHECK(c && c->slots == 4 && c->args[2] == 0xff && c->args[3] == 0);
	c = nth(0x6f65820, 0);
	CHECK(c && c->slots == 3 && c->args[2] == 0);
}

static void test_god_mode_follows_a_new_ped(void)
{
	fresh();
	g_selfGod = 1;
	ticks(1);
	wipe();
	fx_host_player = kOther;
	ticks(1);
	const FxHostCall* off = nth(0x6f63a70, 0);
	const FxHostCall* on = nth(0x6f63a70, 1);
	CHECK(on_ped(off, kPed) && off->args[2] == 0);
	CHECK(on_ped(on, kOther) && on->args[2] == 1);
	CHECK(on_ped(nth(0x6f5ea90, 0), kPed));
	CHECK(on_ped(nth(0x6f65820, 0), kPed));
}

static void test_no_ragdoll(void)
{
	fresh();
	g_selfNoRagdoll = 1;
	ticks(1);
	CHECK(fx_host_count == 1);
	const FxHostCall* c = nth(0x703ed40, 0);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 0);
	wipe();
	g_selfNoRagdoll = 0;
	ticks(1);
	c = nth(0x703ed40, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 1);
	wipe();
	ticks(3);
	CHECK(fx_host_count == 0);
}

static void test_full_heal(void)
{
	fresh();
	rule(0x70406b0, 0, 0);
	rule(0x703c8e0, 200, 0);
	rule(0x6f5d3f0, 120, 0);
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 1) == 1);
	const FxHostCall* c = nth(0x6f5e690, 0);
	CHECK(count(0x6f5e690) == 1 && c && c->slots == 7 && on_ped(c, kPed));
	CHECK(c && c->args[2] == 200 && c->args[3] == 0 && c->args[4] == 0 && c->args[5] == 0 && c->args[6] == 0);
	CHECK(nth(0x70406b0, 0) && nth(0x70406b0, 0)->slots == 2);
	CHECK(nth(0x703c8e0, 0) && nth(0x703c8e0, 0)->slots == 2);
	CHECK(nth(0x6f5d3f0, 0) && nth(0x6f5d3f0, 0)->slots == 2);
	wipe();
	rule(0x6f5d3f0, 200, 0); /* already full: nothing to write, still a success */
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 1) == 1);
	CHECK(count(0x6f5e690) == 0);
	wipe();
	rule(0x70406b0, 5, 0); /* state above 4: v0.6 plays the fail sound */
	rule(0x6f5d3f0, 10, 0);
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 1) == 0);
	CHECK(count(0x6f5e690) == 0);
	wipe();
	rule(0x70406b0, 0, 0);
	rule(0x703c8e0, 0, 0);
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 1) == 0);
	CHECK(count(0x6f5e690) == 0);
}

static void test_set_health_uses_the_percentage(void)
{
	fresh();
	rule(0x70406b0, 0, 0);
	rule(0x703c8e0, 200, 0);
	g_selfHealth = 50;
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 58, 264) == 1);
	const FxHostCall* c = nth(0x6f5e690, 0);
	CHECK(c && c->slots == 7 && on_ped(c, kPed) && c->args[2] == 100 && c->args[3] == 0 && c->args[6] == 0);
	wipe();
	g_selfHealth = 0; /* v0.6 clamps to 5..100 */
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 58, 264) == 1);
	c = nth(0x6f5e690, 0);
	CHECK(c && c->args[2] == 10);
	wipe();
	g_selfHealth = 100;
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 58, 264) == 1);
	c = nth(0x6f5e690, 0);
	CHECK(c && c->args[2] == 200);
	wipe();
	rule(0x703c8e0, 0, 0); /* no maximum known: fail without writing */
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 58, 264) == 0);
	CHECK(count(0x6f5e690) == 0);
}

static void test_suicide_drops_god_mode_first(void)
{
	fresh();
	rule(0x70406b0, 0, 0);
	g_selfGod = 1;
	ticks(1);
	wipe();
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 50, 5) == 1);
	ticks(1);
	const FxHostCall* c = nth(0x6f63a70, 0);
	CHECK(c && c->args[2] == 0);      /* god mode undone on the first tick */
	CHECK(count(0x6f5e690) == 0);     /* and no kill before that */
	ticks(1);
	c = nth(0x6f5e690, 0);
	CHECK(c && c->slots == 7 && on_ped(c, kPed) && c->args[2] == 0 && c->args[3] == 0 && c->args[6] == 0);
	CHECK(g_selfGod == 1);            /* the menu toggle itself is not rewritten */
	ticks(40);                        /* v0.6 writes on ticks 2..31 of the request */
	CHECK(count(0x6f5e690) == 30);
	wipe();
	ticks(100);                       /* alive again for 91 ticks: god mode comes back */
	c = nth(0x6f63a70, 0);
	CHECK(c && c->args[2] == 1);
}

static void test_infinite_stamina(void)
{
	fresh();
	g_selfInfStamina = 1;
	ticks(3);
	CHECK(fx_host_count == 3);
	const FxHostCall* c = nth(0x7041890, 2);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == fx_float(1.0f));
	wipe();
	g_selfInfStamina = 0;
	ticks(3);
	CHECK(fx_host_count == 0);
}

static void test_infinite_health(void)
{
	static const uint8_t ids[3] = {7, 10, 17};
	fresh();
	rule(0x70406b0, 0, 0);
	rule(0x703c8e0, 200, 0);
	rule(0x6f5d3f0, 150, 0);
	g_selfInfHealth = 1;
	ticks(1);
	CHECK(count(0x70554a0) == 3);
	for (int i = 0; i < 3; i++) {
		const FxHostCall* c = nth(0x70554a0, i);
		CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == ids[i] && c->args[3] == fx_float(0.25f));
	}
	const FxHostCall* h = nth(0x6f5e690, 0);
	CHECK(h && h->slots == 7 && h->args[2] == 200);
	CHECK(count(0x7037670) == 0);
	wipe();
	rule(0x70406b0, 5, 0); /* state 5: the 2-slot call at v0.6 0x9a65 */
	ticks(1);
	h = nth(0x7037670, 0);
	CHECK(h && h->slots == 2 && on_ped(h, kPed));
	wipe();
	rule(0x70406b0, 0, 0);
	g_selfInfHealth = 0;
	ticks(1);
	CHECK(count(0x70554a0) == 3);
	for (int i = 0; i < 3; i++) {
		const FxHostCall* c = nth(0x70554a0, i);
		CHECK(c && c->args[2] == ids[i] && c->args[3] == fx_float(1.0f));
	}
	CHECK(count(0x6f5e690) == 0);
}

static void test_infinite_breath(void)
{
	fresh();
	g_selfInfBreath = 1;
	ticks(1);
	const FxHostCall* c = nth(0x70534c0, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == fx_float(100000.0f));
	wipe();
	g_selfInfBreath = 0;
	ticks(1);
	c = nth(0x70534c0, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == fx_float(-1.0f));
}

static void test_clean_player_and_clear_blood(void)
{
	fresh();
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 43, 2) == 1);
	CHECK(fx_host_count == 5);
	CHECK(fx_host_calls[0].handler == 0x7043c40 && fx_host_calls[0].slots == 2 && on_ped(&fx_host_calls[0], kPed));
	CHECK(fx_host_calls[1].handler == 0x7055e90 && fx_host_calls[1].slots == 4 && fx_host_calls[1].args[2] == 0x11 && fx_host_calls[1].args[3] == 0);
	CHECK(fx_host_calls[2].handler == 0x703c290 && fx_host_calls[2].slots == 2);
	CHECK(fx_host_calls[3].handler == 0x703c380 && fx_host_calls[3].slots == 2);
	CHECK(fx_host_calls[4].handler == 0x70380a0 && fx_host_calls[4].slots == 2);
	wipe();
	g_selfLockSweat = 1; /* locked sweat keeps its value: v0.6 skips the last call */
	rule(0x7035b10, fx_float(0.0f), 0);
	CHECK(self_effects_action(OL_SELF_HEALTH_PAGE, 43, 2) == 1);
	CHECK(fx_host_count == 4 && count(0x70380a0) == 0);
	wipe();
	CHECK(self_effects_action(OL_SELF_LOOK_PAGE, 58, 259) == 1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].handler == 0x7043c40 && fx_host_calls[0].slots == 2 && on_ped(&fx_host_calls[0], kPed));
}

static void test_refill_armour(void)
{
	fresh();
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 5) == 0); /* no slot reports a capacity */
	CHECK(count(0x704b4a0) == 6 && count(0x7043ac0) == 0);
	for (int i = 0; i < 6; i++) {
		const FxHostCall* c = nth(0x704b4a0, i);
		CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == (uint64_t)i);
	}
	wipe();
	rule(0x704b4a0, fx_float(75.0f), 0);
	CHECK(self_effects_action(OL_SELF_PAGE, 43, 5) == 1);
	CHECK(count(0x7043ac0) == 6);
	const FxHostCall* c = nth(0x7043ac0, 4);
	CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == fx_float(75.0f) && c->args[3] == 4);
}

static void test_sweat_lock(void)
{
	fresh();
	rule(0x7035b10, fx_float(0.9f), 0);
	g_selfSweat = 40;
	ticks(2);
	CHECK(fx_host_count == 0); /* slider alone does nothing while the lock is off */
	g_selfLockSweat = 1;
	ticks(1);
	const FxHostCall* c = nth(0x7036ad0, 0);
	CHECK(nth(0x7035b10, 0) && nth(0x7035b10, 0)->slots == 2);
	CHECK(c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == fx_float(40 * 0.01f));
	wipe();
	rule(0x7035b10, fx_float(40 * 0.01f), 0); /* the game now reports the target */
	ticks(3);
	CHECK(count(0x7036ad0) == 0);
	rule(0x7035b10, fx_float(0.6f), 0); /* the game drifted: write again */
	ticks(1);
	CHECK(count(0x7036ad0) == 1);
	wipe();
	g_selfLockSweat = 0;
	ticks(1);
	c = nth(0x7036ad0, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == fx_float(-1.0f));
}

static void test_wet_clothes_and_auto_clean(void)
{
	fresh();
	g_selfWetClothes = 2;
	ticks(1);
	CHECK(fx_host_count == 2);
	CHECK(fx_host_calls[0].handler == 0x70464e0 && fx_host_calls[0].slots == 3 && fx_host_calls[0].args[2] == fx_float(2 * 0.4975f));
	CHECK(fx_host_calls[1].handler == 0x7046390 && fx_host_calls[1].slots == 3 && fx_host_calls[1].args[2] == fx_float(1.0f));
	wipe();
	g_selfWetClothes = 0;
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].handler == 0x703c380 && fx_host_calls[0].slots == 2 && on_ped(&fx_host_calls[0], kPed));
	fresh();
	g_selfAutoClean = 1;
	ticks(30); /* once per 30 ticks */
	CHECK(fx_host_count == 3);
	CHECK(fx_host_calls[0].handler == 0x7043c40 && fx_host_calls[0].slots == 2);
	CHECK(fx_host_calls[1].handler == 0x7055e90 && fx_host_calls[1].slots == 4 && fx_host_calls[1].args[2] == 0x11);
	CHECK(fx_host_calls[2].handler == 0x703c290 && fx_host_calls[2].slots == 2);
}

static void test_slow_motion(void)
{
	fresh();
	g_selfSlowMotion = 2;
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].handler == 0x6fc4840 && fx_host_calls[0].slots == 1);
	CHECK(fx_host_calls[0].args[0] == fx_float(0.5f));
	wipe();
	g_selfSlowMotion = 3;
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].args[0] == fx_float(0.25f));
	wipe();
	g_selfSlowMotion = 0;
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].args[0] == fx_float(1.0f));
	wipe();
	ticks(60);
	CHECK(fx_host_count == 0);
	g_selfSlowMotion = 4; /* outside the v0.6 range 0..3: treated as off */
	ticks(1);
	CHECK(fx_host_count == 0);
	g_selfSlowMotion = 2;
	self_effects_set_menu_slow(1);
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].args[0] == fx_float(0.25f));
	wipe();
	self_effects_set_menu_slow(0);
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].args[0] == fx_float(0.5f));
}

static void test_freeze_position(void)
{
	fresh();
	g_selfFreeze = 1;
	ticks(1);
	const FxHostCall* c = nth(0x6f641e0, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 1);
	wipe();
	g_selfFreeze = 0;
	ticks(1);
	c = nth(0x6f641e0, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 0);
}

static void test_seatbelt_restores_the_flag_it_found(void)
{
	fresh();
	rule(0x703d8f0, 1, 0); /* config flag 3 was already set */
	g_selfSeatbelt = 1;
	ticks(1);
	CHECK(fx_host_count == 3);
	CHECK(fx_host_calls[0].handler == 0x703d8f0 && fx_host_calls[0].slots == 3 && fx_host_calls[0].args[2] == 3);
	CHECK(fx_host_calls[1].handler == 0x6ef5060 && fx_host_calls[1].slots == 3 && fx_host_calls[1].args[2] == 1);
	CHECK(fx_host_calls[2].handler == 0x703ee80 && fx_host_calls[2].slots == 4 && on_ped(&fx_host_calls[2], kPed));
	CHECK(fx_host_calls[2].args[2] == 3 && fx_host_calls[2].args[3] == 1);
	wipe();
	g_selfSeatbelt = 0;
	ticks(1);
	CHECK(fx_host_count == 2);
	CHECK(fx_host_calls[0].handler == 0x6ef5060 && fx_host_calls[0].args[2] == 0);
	CHECK(fx_host_calls[1].handler == 0x703ee80 && fx_host_calls[1].args[2] == 3 && fx_host_calls[1].args[3] == 1);
	fresh();
	rule(0x703d8f0, 0, 0);
	g_selfSeatbelt = 1;
	ticks(1);
	wipe();
	g_selfSeatbelt = 0;
	ticks(1);
	CHECK(fx_host_calls[1].handler == 0x703ee80 && fx_host_calls[1].args[3] == 0);
}

static void test_thin_body_mute_pain_action_mode(void)
{
	fresh();
	g_selfThinBody = 1;
	ticks(1);
	const FxHostCall* c = nth(0x703a100, 0);
	CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == fx_float(0.05f) && c->args[3] == 1);
	wipe();
	g_selfThinBody = 0;
	ticks(1);
	c = nth(0x703a100, 0);
	CHECK(fx_host_count == 1 && c && c->args[2] == 0 && c->args[3] == 0);

	fresh();
	g_selfMutePain = 1;
	ticks(1);
	c = nth(0x6ed03a0, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 3 && on_ped(c, kPed) && c->args[2] == 1);
	wipe();
	g_selfMutePain = 0;
	ticks(1);
	c = nth(0x6ed03a0, 0);
	CHECK(fx_host_count == 1 && c && c->args[2] == 0);

	fresh();
	g_selfStance = 2; /* Action mode */
	ticks(1);
	c = nth(0x704cdc0, 0);
	CHECK(nth(0x6eeeb50, 0) && nth(0x6eeeb50, 0)->slots == 3 && nth(0x6eeeb50, 0)->args[2] == 0);
	CHECK(nth(0x70480b0, 0) && nth(0x70480b0, 0)->slots == 2);
	CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == 1 && c->args[3] == 0xffffffffu);
	wipe();
	g_selfStance = 0;
	ticks(1);
	c = nth(0x704cdc0, 0);
	CHECK(c && c->slots == 4 && c->args[2] == 0 && c->args[3] == 0xffffffffu);
	fresh();
	g_selfStance = 1; /* Crouch must not call the action-mode native */
	ticks(2);
	CHECK(count(0x704cdc0) == 0);
	fresh();
	rule(0x6eeeb50, 0x77, 0x88); /* in a vehicle: no action mode */
	g_selfStance = 2;
	ticks(2);
	CHECK(count(0x704cdc0) == 0);
	fresh();
	rule(0x70480b0, 1, 0); /* pre-existing action mode belongs to the game */
	g_selfStance = 2;
	ticks(1);
	g_selfStance = 0;
	ticks(1);
	CHECK(count(0x704cdc0) == 0);
}

static void test_everyone_ignores_you(void)
{
	fresh();
	g_selfIgnore = 1;
	ticks(1);
	CHECK(fx_host_count == 5);
	CHECK(fx_host_calls[0].handler == 0x6f57b80 && fx_host_calls[0].slots == 1 && fx_host_calls[0].args[0] == 0);
	CHECK(fx_host_calls[1].handler == 0x6f59930 && fx_host_calls[1].slots == 0);
	CHECK(fx_host_calls[2].handler == 0x6f58d00 && fx_host_calls[2].slots == 0);
	CHECK(fx_host_calls[3].handler == 0x70337b0 && fx_host_calls[3].slots == 1 && fx_host_calls[3].args[0] == 1);
	CHECK(fx_host_calls[4].handler == 0x6fbbd40 && fx_host_calls[4].slots == 3 && on_ped(&fx_host_calls[4], kPed) && fx_host_calls[4].args[2] == 1);
	wipe();
	ticks(1); /* the three per-frame calls repeat, the one-shot does not */
	CHECK(fx_host_count == 3 && count(0x6f57b80) == 0 && count(0x6fbbd40) == 0);
	wipe();
	g_selfIgnore = 0;
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].handler == 0x6fbbd40 && fx_host_calls[0].slots == 3 && fx_host_calls[0].args[2] == 0);
}

static void test_invisible_alpha(void)
{
	fresh();
	g_selfInvisible = 1;
	g_selfInvisibleAlpha = 50;
	ticks(1);
	const FxHostCall* c = nth(0x6f5ca20, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == 127 && c->args[3] == 0);
	wipe();
	g_selfInvisibleAlpha = 100;
	ticks(1);
	c = nth(0x6f5ca20, 0);
	CHECK(fx_host_count == 1 && c && c->args[2] == 255);
	wipe();
	g_selfInvisibleAlpha = 0;
	ticks(1);
	c = nth(0x6f5ca20, 0);
	CHECK(fx_host_count == 1 && c && c->args[2] == 0);
	wipe();
	g_selfInvisible = 0;
	ticks(1);
	c = nth(0x6f5f860, 0);
	CHECK(fx_host_count == 1 && c && c->slots == 2 && on_ped(c, kPed));
	CHECK(count(0x6f60110) == 0 && count(0x6f70e60) == 0); /* the visibility natives stay untouched */
}

static void test_flash_invisibility(void)
{
	fresh();
	g_selfFlashInvis = 1;
	ticks(20);
	CHECK(count(0x6f5ca20) == 2 && count(0x6f5f860) == 2);
	const FxHostCall* c = nth(0x6f5ca20, 0);
	CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == 0 && c->args[3] == 0);
	wipe();
	g_selfFlashInvis = 0;
	ticks(1);
	CHECK(fx_host_count == 1 && fx_host_calls[0].handler == 0x6f5f860 && fx_host_calls[0].slots == 2);
}

static void test_noise(void)
{
	fresh();
	rule(0x6fb7560, fx_float(0.8f), 0);
	g_selfNoise = 3; /* 50 % */
	ticks(1);
	CHECK(count(0x6fb7560) == 2 && count(0x6fb76e0) == 2);
	const FxHostCall* g = nth(0x6fb7560, 1);
	const FxHostCall* s = nth(0x6fb76e0, 1);
	CHECK(g && g->slots == 1 && g->args[0] == 0xd058819fu);
	CHECK(nth(0x6fb7560, 0)->args[0] == 0x072b3ff4u);
	CHECK(s && s->slots == 2 && s->args[0] == 0xd058819fu && s->args[1] == fx_float(0.5f));
	wipe();
	g_selfNoise = 0;
	ticks(1);
	s = nth(0x6fb76e0, 0);
	CHECK(fx_host_count == 2 && s && s->slots == 2 && s->args[0] == 0x072b3ff4u && s->args[1] == fx_float(0.8f));
}

static void test_super_jump(void)
{
	fresh();
	g_selfSuperJump = 1;
	g_selfJumpHeight = 5; /* table entry 12 m */
	rule(0x70373f0, 1, 0);
	rule(0x6f64340, fx_xy(1.5f, -2.5f), fx_float(0.5f));
	ticks(1);
	const FxHostCall* c = nth(0x6f61490, 0);
	CHECK(nth(0x70373f0, 0) && nth(0x70373f0, 0)->slots == 2);
	CHECK(nth(0x6f64340, 0) && nth(0x6f64340, 0)->slots == 3 && nth(0x6f64340, 0)->args[2] == 0);
	CHECK(c && c->slots == 4 && on_ped(c, kPed) && c->args[2] == fx_xy(1.5f, -2.5f));
	if (c) {
		float z;
		uint32_t bits = (uint32_t)c->args[3];
		memcpy(&z, &bits, 4);
		CHECK(z > 14.39f && z < 14.40f); /* sqrt(12 * 19.62 + 0.962361) - 0.981 */
		CHECK((c->args[3] >> 32) == 0);
	}
	ticks(5);
	CHECK(count(0x6f61490) == 3); /* three boost ticks, as in v0.6 at 30 fps */
	fresh();
	g_selfSuperJump = 1;
	rule(0x6eeeb50, 0x77, 0x88); /* in a vehicle: nothing */
	rule(0x70373f0, 1, 0);
	ticks(3);
	CHECK(count(0x6f61490) == 0 && count(0x70373f0) == 0);
}

static void test_explode_myself(void)
{
	fresh();
	g_selfExplode = 0;
	CHECK(self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 1285) == 0); /* "Off" */
	CHECK(fx_host_count == 0);
	g_selfExplode = 3; /* Molotov = game type 2 */
	CHECK(self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 1285) == 1);
	CHECK(fx_host_count == 1);
	const FxHostCall* c = &fx_host_calls[0];
	CHECK(c->handler == 0x6f54b00 && c->slots == 9 && on_ped(c, kPed));
	CHECK(c->args[2] == fx_xy(10.0f, 20.0f) && c->args[3] == fx_float(30.0f));
	CHECK(c->args[4] == 2 && c->args[5] == fx_float(1.0f) && c->args[6] == 1 && c->args[7] == 0 && c->args[8] == fx_float(0.3f));
	wipe();
	g_selfExplode = 28; /* last v0.6 entry */
	CHECK(self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 1285) == 1);
	CHECK(fx_host_calls[0].args[4] == 20);
	wipe();
	g_selfExplode = 29;
	CHECK(self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 1285) == 0);
	CHECK(fx_host_count == 0);
}

static void test_ragdoll_now(void)
{
	fresh();
	CHECK(self_effects_request(OL_SELF_ABILITIES_PAGE, 58, 257) == 1);
	CHECK(fx_host_count == 0);
	ticks(1);
	CHECK(fx_host_ok == 1 && count(0x6f55d00) == 2);
	const uint64_t expected[2][8] = {
		{fx_xy(10.6f, 20.0f), fx_float(29.0f), 10, 0, 0, 0, 1, 0},
		{fx_xy(10.6f, 20.0f), fx_float(29.3f), 12, 0, fx_float(0.02f), 0, 1, 0},
	};
	for (int i = 0; i < 2; ++i) {
		const FxHostCall* call = nth(0x6f55d00, i);
		CHECK(call && call->slots == 8 && !memcmp(call->args, expected[i], sizeof expected[i]));
	}
	ticks(1);
	CHECK(count(0x6f55d00) == 2);
	fresh();
	rule(0x6eeeb50, 1, 0);
	CHECK(!self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 257));
	CHECK(!count(0x6f55d00));
	fresh();
	g_selfGod = 1;
	CHECK(!self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 257));
	g_selfGod = 0; g_selfNoRagdoll = 1;
	CHECK(!self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 257));
	g_selfNoRagdoll = 0; g_selfForcefield = 1;
	CHECK(!self_effects_action(OL_SELF_ABILITIES_PAGE, 58, 257));
	CHECK(!fx_host_count);
}

static uint32_t damage_bucket_count;
static uint64_t damage_buckets;
static unsigned damage_reads;
uint64_t fx_read64(uintptr_t addr)
{
	++damage_reads;
	switch (addr) {
	case 0xd17dc10: return damage_buckets;
	case 0x10000: return 0x20001; /* invalid bucket head */
	case 0x10008: return 0x30000;
	case 0x30010: return 0x40000;
	case 0x40010: return 0;
	default: CHECK(0); return 0;
	}
}
uint32_t fx_read32(uintptr_t addr)
{
	++damage_reads;
	switch (addr) {
	case 0xd17dc18: return damage_bucket_count;
	case 0x30000: return 0;
	case 0x40000: return 0xdeadface;
	default: CHECK(0); return 0;
	}
}
static void test_damage_pack_uses_registry_index(void)
{
	fresh();
	damage_buckets = 0x10000; damage_bucket_count = 2; damage_reads = 0;
	g_selfDamagePack = 1;
	CHECK(self_effects_request(OL_SELF_LOOK_PAGE, 58, 258));
	CHECK(damage_reads == 0 && fx_host_count == 0);
	ticks(1);
	const FxHostCall* call = nth(0x704a760, 0);
	CHECK(on_ped(call, kPed) && call->slots == 5 && call->args[2] == 0xdeadface &&
	      call->args[3] == 0 && call->args[4] == fx_float(1.0f));
	CHECK(fx_host_ok == 1 && damage_reads == 6);
	wipe();
	g_selfDamagePack = 0; /* zero hash */
	CHECK(!self_effects_action(OL_SELF_LOOK_PAGE, 58, 258));
	g_selfDamagePack = 2; /* walks off end */
	CHECK(!self_effects_action(OL_SELF_LOOK_PAGE, 58, 258));
	damage_bucket_count = 0x10000;
	CHECK(!self_effects_action(OL_SELF_LOOK_PAGE, 58, 258));
	g_selfDamagePack = 1067; damage_reads = 0;
	CHECK(!self_effects_action(OL_SELF_LOOK_PAGE, 58, 258));
	CHECK(!damage_reads && !fx_host_count);
	g_selfDamagePack = 0;
}

static void test_delete_clones_without_producer(void)
{
	fresh();
	CHECK(self_effects_action(OL_SELF_POSSESS_PAGE, 50, 4) == 0);
	CHECK(fx_host_count == 0);
}

static void test_unresolved_rows_never_call_the_game(void)
{
	static const int rows[][3] = {
		{OL_SELF_POSSESS_PAGE, 50, 1}, {OL_SELF_POSSESS_PAGE, 50, 2}, {OL_SELF_POSSESS_PAGE, 50, 3},
		{OL_SELF_FLIGHT_PAGE, 58, 260}, {OL_SELF_FLIGHT_PAGE, 58, 265},
		{OL_SELF_PAGE, 58, 258}, {OL_SELF_PAGE, 43, 3}, {OL_SELF_PAGE, 41, 1}, {OL_SELF_PAGE, 58, 0x302},
	};
	fresh();
	g_selfFirstPerson = g_selfInfFocus = g_selfFocusAny = g_selfSuperRun = g_selfNoClip = 1;
	g_selfThroughWalls = g_selfSuperman = g_selfFastSwim = g_selfGhostRider = 1;
	g_selfHulk = g_selfUndetectable = g_selfForcefield = g_selfHoldSquare = 1;
	g_selfWalkOn = g_selfMagicCarpet = g_selfJetpack = g_selfPsychokinesis = g_selfSinkWater = 1;
	ticks(35);
	CHECK(fx_host_count == 0);
	for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++)
		CHECK(self_effects_action(rows[i][0], (uint8_t)rows[i][1], rows[i][2]) == 0);
	CHECK(fx_host_count == 0);
	g_selfFirstPerson = g_selfInfFocus = g_selfFocusAny = g_selfSuperRun = g_selfNoClip = 0;
	g_selfThroughWalls = g_selfSuperman = g_selfFastSwim = g_selfGhostRider = 0;
	g_selfHulk = g_selfUndetectable = g_selfForcefield = g_selfHoldSquare = 0;
	g_selfWalkOn = g_selfMagicCarpet = g_selfJetpack = g_selfPsychokinesis = g_selfSinkWater = 0;
}

static void test_tick_runs_the_request_the_menu_published(void)
{
	fresh();
	rule(0x70406b0, 0, 0);
	rule(0x703c8e0, 200, 0);
	rule(0x6f5d3f0, 50, 0);
	ticks(1);
	wipe();
	CHECK(!self_effects_request(0, 43, 1));
	CHECK(!self_effects_request(OL_SELF_HEALTH_PAGE, 43, 1));
	CHECK(!self_effects_action(OL_SELF_HEALTH_PAGE, 43, 1));
	CHECK(self_effects_request(OL_SELF_PAGE, 43, 1));
	CHECK(!self_effects_request(OL_SELF_HEALTH_PAGE, 43, 2)); /* busy, no overwrite */
	CHECK(fx_host_count == 0); /* the pad side only publishes */
	ticks(1);
	CHECK(count(0x6f5e690) == 1 && fx_host_ok == 1 && fx_host_fail == 0);
	ticks(3); /* runs once */
	CHECK(count(0x6f5e690) == 1 && fx_host_ok == 1);
	CHECK(self_effects_request(OL_SELF_POSSESS_PAGE, 50, 3)); /* valid row, unresolved game-side */
	wipe();
	ticks(1);
	CHECK(fx_host_count == 0 && fx_host_fail == 1 && fx_host_ok == 1);
}

/* Integration "one time-scale writer": the script tick runs fun_effects_tick_without_time()
 * and self_effects_tick(); only Self may reach the time-scale native. The Fun entry with the
 * time write (fun_effects_tick) still exists for the standalone Fun tests, so the control
 * shows that this check would see it. */
static void test_one_time_scale_writer_per_tick(void)
{
	const uint64_t time = 0x6fc4840; /* H_TIME_SCALE here, FW_TIME_SCALE in fun_effects.c */
	fresh();
	fun_effects_reset();
	g_funSlowMotion = 3; /* the Fun row itself now shows g_selfSlowMotion; its own global is not the preset */
	g_selfSlowMotion = 2;
	fun_effects_tick(); /* control: the entry the runtime no longer calls writes its own preset */
	CHECK(count(time) == 1 && nth(time, 0)->args[0] == fx_float(0.25f));
	fx_host_count = 0;
	for (int i = 0; i < 61; i++) { /* the runtime order: Fun first, then Self inside teleport_tick() */
		fun_effects_tick_without_time();
		self_effects_tick();
	}
	int n = count(time);
	CHECK(n == 3); /* the Self cadence alone: the first tick, then the refreshes at frames 30 and 60 */
	CHECK(fx_host_count == n); /* no other native with every Fun row off */
	for (int i = 0; i < n; i++) CHECK(nth(time, i)->slots == 1 && nth(time, i)->args[0] == fx_float(0.5f));
	fx_host_count = 0;
	fun_effects_tick_without_time();
	CHECK(fx_host_count == 0); /* on its own the Fun entry never writes the time */
	self_effects_set_menu_slow(1); /* ESP "Time while menu is open" while the menu is visible: 25 % wins */
	fun_effects_tick_without_time();
	self_effects_tick();
	CHECK(count(time) == 1 && nth(time, 0)->args[0] == fx_float(0.25f));
	fx_host_count = 0;
	self_effects_set_menu_slow(0); /* menu closed: the shared Self/Fun preset returns */
	fun_effects_tick_without_time();
	self_effects_tick();
	CHECK(count(time) == 1 && nth(time, 0)->args[0] == fx_float(0.5f));
	fx_host_count = 0;
}

int main(void)
{
	test_no_player_no_calls();
	test_burn_mode();
	test_idle_makes_no_calls();
	test_god_mode_applies_and_undoes();
	test_god_mode_refreshes_every_15_ticks();
	test_god_mode_follows_a_new_ped();
	test_no_ragdoll();
	test_full_heal();
	test_set_health_uses_the_percentage();
	test_suicide_drops_god_mode_first();
	test_infinite_stamina();
	test_infinite_health();
	test_infinite_breath();
	test_clean_player_and_clear_blood();
	test_refill_armour();
	test_sweat_lock();
	test_wet_clothes_and_auto_clean();
	test_slow_motion();
	test_freeze_position();
	test_seatbelt_restores_the_flag_it_found();
	test_thin_body_mute_pain_action_mode();
	test_everyone_ignores_you();
	test_invisible_alpha();
	test_flash_invisibility();
	test_noise();
	test_super_jump();
	test_explode_myself();
	test_ragdoll_now();
	test_damage_pack_uses_registry_index();
	test_delete_clones_without_producer();
	test_unresolved_rows_never_call_the_game();
	test_tick_runs_the_request_the_menu_published();
	test_one_time_scale_writer_per_tick();
	remember();
	for (int i = 0; i < seen_count; i++) printf("CALL 0x%llx %d\n", (unsigned long long)seen_handler[i], seen_slots[i]);
	printf("checks=%d failures=%d\n", checks, failures);
	return failures != 0;
}
