/* Drives bodyguard_effects.c against the fx host stub. The five hooks into teleport.c are stubbed here:
 * a fake model state machine that hands out one ped per request after a few ticks. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "bodyguard_effects.h"
#include "bodyguard_menu.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules, fx_host_ok, fx_host_fail, fx_host_ped_count;
extern uint64_t fx_host_result[4], fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player, fx_host_peds[32];
extern FxVec3 fx_host_player_pos;
void fx_host_reset(void);

enum {
	IS_PED = 0x6f5b4f0, DELETE_ENTITY = 0x6f6ca10, INVINCIBLE = 0x6f63a70, FORWARD = 0x6f67370, CONFIG_FLAG = 0x703ee80,
	PED_DELETE = 0x7033b20, SET_COORDS = 0x6f753e0, REL_GROUP = 0x705db90, COMBAT_ATTR = 0x6f2fda0,
	GROUP_OF = 0x703dc40, GROUP_JOIN = 0x7045990, GROUP_LEAVE = 0x7042f10, HEALTH7 = 0x6f5e690, TASK_COMBAT = 0x711bf30,
	PED_STATE = 0x70406b0, REVIVE_PREP = 0x7037670, HEALTH_MAX = 0x703c8e0, REVIVE_TASK = 0x71293e0,
	WEAPON_READY = 0x71791b0, WEAPON_GIVE = 0x717ebc0,
};

/* ---- stubbed hooks ---- */
static int hook_busy, hook_delay = 2, hook_countdown, hook_requests, hook_last_model, hook_fail, hook_refuse;
static int hook_group_ready = 1, hook_task_room = 1;
static uint64_t hook_next = 0x100;
static FxEntity hook_override;
static int hook_use_override;

int ol_model_spawn_request(int model_index)
{
	if (hook_refuse) return -1;
	if (hook_busy) return 0;
	hook_busy = 1;
	hook_countdown = hook_delay;
	hook_last_model = model_index;
	++hook_requests;
	return 1;
}

int ol_model_spawn_take(FxEntity* out)
{
	if (!hook_busy) return -1;
	if (hook_countdown-- > 0) return 0;
	hook_busy = 0;
	if (hook_fail) return -1;
	if (hook_use_override) {
		*out = hook_override;
		return 1;
	}
	out->slot[0] = hook_next;
	out->slot[1] = hook_next + 0xa000;
	++hook_next;
	return 1;
}

static FxEntity hook_removed[64];
static int hook_remove_count;
int ol_bodyguard_ped_remove(FxEntity ped)
{
	if (hook_remove_count < 64) hook_removed[hook_remove_count] = ped;
	++hook_remove_count;
	return 1;
}

int ol_bodyguard_group_ready(void) { return hook_group_ready; }
int ol_bodyguard_task_room(void) { return hook_task_room; }

/* ---- helpers ---- */
static void rule(uint64_t handler, uint64_t r0, uint64_t r1)
{
	for (int i = 0; i < fx_host_rules; ++i)
		if (fx_host_rule_handler[i] == handler) {
			fx_host_rule_result[i][0] = r0;
			fx_host_rule_result[i][1] = r1;
			return;
		}
	assert(fx_host_rules < 16);
	fx_host_rule_handler[fx_host_rules] = handler;
	memset(fx_host_rule_result[fx_host_rules], 0, 32);
	fx_host_rule_result[fx_host_rules][0] = r0;
	fx_host_rule_result[fx_host_rules][1] = r1;
	++fx_host_rules;
}

static uint64_t f32(float v) { uint32_t b; memcpy(&b, &v, 4); return b; }
static uint64_t f32x2(float x, float y) { float f[2] = {x, y}; uint64_t v; memcpy(&v, f, 8); return v; }

static void fresh(void)
{
	fx_host_reset();
	fx_host_player = (FxEntity){{0x1111, 0x2222}};
	memset(&g_bodyguard, 0, sizeof g_bodyguard);
	g_bodyguard.count = 1;
	g_bodyguard.attacker_count = 3;
	g_bodyguardModel = 768;
	hook_busy = hook_countdown = hook_requests = hook_fail = hook_refuse = hook_use_override = 0;
	hook_delay = 2;
	hook_group_ready = hook_task_room = 1;
	hook_remove_count = 0;
	hook_next = 0x100;
	bodyguard_effects_reset();
	rule(IS_PED, 1, 0);                       /* every tracked ped is alive */
	rule(FORWARD, f32x2(0.0f, 1.0f), f32(0)); /* player looks along +y */
	rule(GROUP_OF, 0x77, 0x88);               /* the player's group handle */
}

static void ticks(int n)
{
	for (int i = 0; i < n; ++i) bodyguard_effects_tick();
}

static int count(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i) n += fx_host_calls[i].handler == handler;
	return n;
}

static const FxHostCall* nth(uint64_t handler, int index)
{
	for (int i = 0; i < fx_host_count; ++i)
		if (fx_host_calls[i].handler == handler && index-- == 0) return &fx_host_calls[i];
	return 0;
}

static int count_for(uint64_t handler, uint64_t slot0)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i) n += fx_host_calls[i].handler == handler && fx_host_calls[i].args[0] == slot0;
	return n;
}

static void dump(const char* name)
{
	for (int i = 0; i < fx_host_count; ++i) printf("call|%s|0x%llx|%d\n", name, (unsigned long long)fx_host_calls[i].handler, fx_host_calls[i].slots);
}

static void finish_job(void)
{
	for (int i = 0; i < 400 && bodyguard_effects_busy(); ++i) bodyguard_effects_tick();
	assert(!bodyguard_effects_busy());
}

/* ---- tests ---- */

static void test_supported_and_pages(void)
{
	fresh();
	assert(bodyguard_effects_supported(50, 6) && bodyguard_effects_supported(50, 7) && bodyguard_effects_supported(50, 9));
	assert(bodyguard_effects_supported(50, 8) && bodyguard_effects_supported(50, 11));
	assert(bodyguard_effects_supported(58, 2049) && bodyguard_effects_supported(58, 2050) && bodyguard_effects_supported(58, 2057));
	assert(bodyguard_effects_supported(58, 2079));
	for (int arg = 2059; arg <= 2060; ++arg) {
		assert(bodyguard_effects_supported(58, arg));
		assert(!bodyguard_effects_post(71, 58, arg));
		assert(bodyguard_effects_post(70, 58, arg));
	}
	fresh();
	/* everything else stays a request */
	static const int kNot50[] = {12, 5, 0}, kNot58[] = {2051, 2058, 2061, 2062, 2063, 2065, 2066, 2067, 1282, 1283, 1284, 1286, 1287};
	for (unsigned i = 0; i < sizeof kNot50 / sizeof *kNot50; ++i) assert(!bodyguard_effects_supported(50, kNot50[i]));
	for (unsigned i = 0; i < sizeof kNot58 / sizeof *kNot58; ++i) assert(!bodyguard_effects_supported(58, kNot58[i]));
	for (int arg = 0; arg < 8; ++arg) assert(!bodyguard_effects_supported(53, arg) && !bodyguard_effects_supported(74, arg));
	assert(!bodyguard_effects_action(66, 50, 12) && !bodyguard_effects_action(66, 74, 1) && !bodyguard_effects_action(66, 53, 5));
	/* outside pages 66..72 nothing happens, even for a supported pair (50 and 58 are shared with other areas) */
	assert(!bodyguard_effects_action(65, 50, 7) && !bodyguard_effects_action(73, 50, 6) && !bodyguard_effects_action(84, 58, 2049));
	assert(fx_host_count == 0 && hook_requests == 0 && !bodyguard_effects_busy());
}

static void test_spawn_count_guards_one_at_a_time(void)
{
	fresh();
	g_bodyguard.count = 3;
	g_bodyguard.invincible = 1;
	bodyguard_effects_reset();
	assert(bodyguard_effects_action(66, 50, 6) == 1);
	assert(bodyguard_effects_busy() && hook_requests == 0);
	bodyguard_effects_tick();
	assert(hook_requests == 1 && hook_last_model == 768);
	bodyguard_effects_tick(); /* still loading: no second request while one ped is in flight */
	assert(hook_requests == 1 && bodyguard_effects_guards() == 0);
	finish_job();
	assert(hook_requests == 3 && bodyguard_effects_guards() == 3 && bodyguard_effects_spawned() == 0);
	dump("spawn");

	/* per guard: moved next to the player, v0.6 setup in order */
	assert(count(SET_COORDS) == 3 && count(REL_GROUP) == 3 && count(COMBAT_ATTR) == 3 * 13 && count(CONFIG_FLAG) == 6);
	const FxHostCall* c = nth(SET_COORDS, 0);
	assert(c->slots == 8 && c->args[0] == 0x100 && c->args[1] == 0xa100);
	/* forward (0,1): right = (1,0); offset[0] = 1.5 right -> x 11.5, y 20, z 30, heading sentinel 1e9 */
	assert(c->args[2] == f32x2(11.5f, 20.0f) && c->args[3] == f32(30.0f) && c->args[4] == f32(1.0e9f));
	assert(c->args[5] == 0 && c->args[6] == 0 && c->args[7] == 0);
	c = nth(SET_COORDS, 2); /* offset[2] = 1.5 behind */
	assert(c->args[0] == 0x102 && c->args[2] == f32x2(10.0f, 18.5f));
	c = nth(INVINCIBLE, 0);
	assert(c->slots == 3 && c->args[0] == 0x100 && c->args[1] == 0xa100 && c->args[2] == 1);
	c = nth(REL_GROUP, 0);
	assert(c->slots == 3 && c->args[2] == 0xa448ef1c);
	static const int kOrder[13] = {138, 143, 154, 6, 7, 16, 17, 23, 36, 43, 102, 141, 8};
	for (int i = 0; i < 13; ++i) {
		c = nth(COMBAT_ATTR, i);
		assert(c->slots == 4 && c->args[0] == 0x100 && c->args[2] == (uint64_t)kOrder[i] && c->args[3] == (i < 12));
	}
	c = nth(0x6f2e990, 0); assert(c->slots == 3 && c->args[2] == 2);
	c = nth(0x6f2e230, 0); assert(c->slots == 3 && c->args[2] == 1);
	c = nth(0x6f2f1e0, 0); assert(c->slots == 3 && c->args[2] == 2);
	c = nth(0x703b740, 0); assert(c->slots == 3 && c->args[2] == 0x3c);
	c = nth(0x6f2cdd0, 0); assert(c->slots == 4 && c->args[2] == 8 && c->args[3] == 0);
	c = nth(0x7064320, 0); assert(c->slots == 3 && c->args[2] == 1);
	c = nth(CONFIG_FLAG, 0); assert(c->slots == 4 && c->args[2] == 222 && c->args[3] == 1);
	c = nth(CONFIG_FLAG, 1); assert(c->args[2] == 69 && c->args[3] == 1);
	/* follow is off: no group call at spawn, and no combat task for a guard */
	assert(count(GROUP_OF) == 0 && count(GROUP_JOIN) == 0 && count(GROUP_LEAVE) == 0 && count(TASK_COMBAT) == 0);
}

static void test_spawn_limits(void)
{
	fresh();
	g_bodyguard.count = 10;
	assert(bodyguard_effects_action(66, 50, 6));
	assert(!bodyguard_effects_action(66, 50, 6)); /* a job is running */
	assert(fx_host_fail == 1);
	finish_job();
	assert(bodyguard_effects_guards() == 10);
	fx_host_reset(); rule(IS_PED, 1, 0);
	assert(bodyguard_effects_action(66, 50, 6)); /* 10 more asked, 6 fit */
	finish_job();
	assert(bodyguard_effects_guards() == BODYGUARD_ROSTER_MAX && hook_requests == 16);
	assert(!bodyguard_effects_action(66, 50, 6) && !bodyguard_effects_busy()); /* roster full */
	/* attackers have their own list */
	assert(bodyguard_effects_action(70, 58, 2049));
	finish_job();
	assert(bodyguard_effects_spawned() == 3 && bodyguard_effects_guards() == 16);

	fresh(); /* slider out of range is clamped to the v0.6 row range 1..10 */
	g_bodyguard.count = 99;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(bodyguard_effects_guards() == 10);
	fresh();
	g_bodyguardModel = 1664; /* not a kModels index */
	assert(!bodyguard_effects_action(66, 50, 6) && hook_requests == 0);
}

static void test_spawn_failures(void)
{
	fresh(); /* model never loads: nothing tracked, job ends */
	g_bodyguard.count = 3;
	hook_fail = 1;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(hook_requests == 1 && bodyguard_effects_guards() == 0 && fx_host_count == 0);

	fresh(); /* the hook refuses (it would change the player's model): one failure sound, no retry */
	hook_refuse = 1;
	assert(bodyguard_effects_action(66, 50, 6));
	ticks(3);
	assert(!bodyguard_effects_busy() && fx_host_fail == 1 && bodyguard_effects_guards() == 0);

	fresh(); /* the state machine stays busy with someone else's model change: give up after a bounded wait */
	hook_busy = 1; hook_countdown = 1 << 30;
	assert(bodyguard_effects_action(66, 50, 6));
	ticks(700);
	assert(!bodyguard_effects_busy() && hook_requests == 0 && fx_host_fail == 1);

	fresh(); /* never adopt the player's own ped */
	hook_use_override = 1; hook_override = fx_host_player;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(bodyguard_effects_guards() == 0 && fx_host_count == 0);

	fresh(); /* nor an empty handle */
	hook_use_override = 1; hook_override = (FxEntity){{0, 0}};
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(bodyguard_effects_guards() == 0);

	fresh(); /* nonzero but does not resolve to a ped */
	rule(IS_PED, 0, 0);
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(bodyguard_effects_guards() == 0 && count(REL_GROUP) == 0);

	fresh(); /* no player ped: the guard is tracked but not placed or set up */
	FxEntity keep = fx_host_player;
	fx_host_player = (FxEntity){{0, 0}};
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	fx_host_player = keep;
	assert(bodyguard_effects_guards() == 1 && count(SET_COORDS) == 0 && count(REL_GROUP) == 0);

	fresh(); /* forward vector unusable: keep the position model_tick chose, still do the setup */
	rule(FORWARD, 0, 0);
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(count(SET_COORDS) == 0 && count(REL_GROUP) == 1);
	fresh();
	rule(FORWARD, f32x2(900.0f, 900.0f), 0); /* garbage must not throw the guard across the map */
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(count(SET_COORDS) == 0 && bodyguard_effects_guards() == 1);
}

static void spawn_guards(int n)
{
	g_bodyguard.count = n;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(bodyguard_effects_guards() == n);
	fx_host_count = 0;
}

static void test_delete_only_roster_handles(void)
{
	fresh();
	spawn_guards(3);
	fx_host_peds[0] = (FxEntity){{0x900, 0x901}}; /* a bystander near the player */
	fx_host_ped_count = 1;
	assert(bodyguard_effects_action(66, 50, 7) == 1 && fx_host_ok == 1);
	dump("delete");
	/* stage 1: the menu's ped_delete native, 1 slot = pointer to a handle copy, one call per guard */
	assert(count(PED_DELETE) == 3 && count(DELETE_ENTITY) == 0);
	for (int i = 0; i < 3; ++i) {
		const FxHostCall* c = nth(PED_DELETE, i);
		assert(c->slots == 1 && c->args[0] != 0);
	}
	/* a second press while deleting does not repeat the calls */
	assert(bodyguard_effects_action(66, 50, 7) == 1 && count(PED_DELETE) == 3);
	/* still alive after the wait: DELETE_ENTITY on exactly the roster handles */
	ticks(10);
	assert(count(DELETE_ENTITY) == 0);
	ticks(1);
	assert(count(DELETE_ENTITY) == 3);
	dump("delete-fallback");
	uint64_t seen = 0;
	for (int i = 0; i < 3; ++i) {
		const FxHostCall* c = nth(DELETE_ENTITY, i);
		assert(c->slots == 2 && c->args[0] >= 0x100 && c->args[0] <= 0x102 && c->args[1] == c->args[0] + 0xa000);
		seen |= 1u << (c->args[0] - 0x100);
	}
	assert(seen == 7);
	assert(count_for(DELETE_ENTITY, 0x900) == 0 && count_for(DELETE_ENTITY, fx_host_player.slot[0]) == 0);
	assert(hook_remove_count == 0);
	/* still alive: the v0.6 removal hook, again only for roster handles */
	ticks(10);
	assert(hook_remove_count == 0);
	ticks(1);
	assert(hook_remove_count == 3 && count(DELETE_ENTITY) == 3);
	for (int i = 0; i < 3; ++i) assert(hook_removed[i].slot[0] >= 0x100 && hook_removed[i].slot[0] <= 0x102 && hook_removed[i].slot[1] == hook_removed[i].slot[0] + 0xa000);
	/* the peds are gone now: the roster empties, no further delete calls */
	rule(IS_PED, 0, 0);
	ticks(40);
	assert(bodyguard_effects_guards() == 0 && count(DELETE_ENTITY) == 3 && count(PED_DELETE) == 3 && hook_remove_count == 3);
	/* nothing left: the row is a harmless no-op */
	fx_host_count = 0;
	assert(bodyguard_effects_action(66, 50, 7) == 1 && fx_host_count == 0);

	fresh(); /* first stage works: the second native is never called */
	spawn_guards(2);
	assert(bodyguard_effects_action(66, 50, 7));
	rule(IS_PED, 0, 0);
	ticks(40);
	assert(bodyguard_effects_guards() == 0 && count(PED_DELETE) == 2 && count(DELETE_ENTITY) == 0 && hook_remove_count == 0);

	fresh(); /* every stage fails: the handles stay, so the row can be pressed again */
	spawn_guards(2);
	assert(bodyguard_effects_action(66, 50, 7));
	ticks(120);
	assert(bodyguard_effects_guards() == 2 && count(PED_DELETE) == 2 && count(DELETE_ENTITY) == 2 && hook_remove_count == 2);
	assert(bodyguard_effects_action(66, 50, 7));
	assert(count(PED_DELETE) == 4);
}

static void test_delete_cancels_running_job(void)
{
	fresh();
	g_bodyguard.count = 5;
	hook_delay = 5;
	assert(bodyguard_effects_action(66, 50, 6));
	ticks(8); /* one guard made, the second is in flight */
	assert(bodyguard_effects_guards() == 1 && hook_requests == 2 && hook_busy);
	assert(bodyguard_effects_action(66, 50, 7));
	ticks(10);
	/* the in-flight ped arrived, was tracked and sent to delete without any setup; no third request */
	assert(hook_requests == 2 && !bodyguard_effects_busy());
	assert(count(PED_DELETE) == 2 && count(REL_GROUP) == 1);
	rule(IS_PED, 0, 0);
	ticks(80);
	assert(bodyguard_effects_guards() == 0);
}

static void test_kill(void)
{
	fresh();
	g_bodyguard.invincible = 1;
	bodyguard_effects_reset();
	spawn_guards(2);
	assert(bodyguard_effects_action(66, 50, 9) == 1 && fx_host_ok == 1);
	dump("kill");
	/* v0.6 order per guard: invincible off, then the 7-slot health native with health 0 */
	assert(count(IS_PED) == 2 && count(INVINCIBLE) == 2 && count(HEALTH7) == 2);
	for (int i = 0; i < 2; ++i) {
		const FxHostCall* a = nth(INVINCIBLE, i), *b = nth(HEALTH7, i);
		assert(a < b);
		assert(a->handler == INVINCIBLE && a->slots == 3 && a->args[0] == 0x100u + (unsigned)i && a->args[2] == 0);
		assert(b->handler == HEALTH7 && b->slots == 7 && b->args[0] == 0x100u + (unsigned)i && b->args[1] == 0xa100u + (unsigned)i);
		for (int k = 2; k < 7; ++k) assert(b->args[k] == 0);
	}
	/* the dead guards stay tracked (they still exist) until the game removes them */
	assert(bodyguard_effects_guards() == 2);
	/* attackers are not killed by this row */
	fresh();
	assert(bodyguard_effects_action(70, 58, 2049));
	finish_job();
	fx_host_count = 0;
	assert(bodyguard_effects_action(66, 50, 9) == 1 && fx_host_count == 0);
}

static void test_invincible_toggle(void)
{
	fresh();
	spawn_guards(2);
	assert(bodyguard_effects_action(70, 58, 2049)); /* three attackers must never be touched */
	finish_job();
	fx_host_count = 0;
	ticks(3);
	assert(count(INVINCIBLE) == 0);
	g_bodyguard.invincible = 1;
	bodyguard_effects_tick();
	assert(count(INVINCIBLE) == 2 && nth(INVINCIBLE, 0)->args[2] == 1 && nth(INVINCIBLE, 1)->args[2] == 1);
	assert(nth(INVINCIBLE, 0)->args[0] == 0x100 && nth(INVINCIBLE, 1)->args[0] == 0x101);
	ticks(5); /* edge only: no call while the value is unchanged */
	assert(count(INVINCIBLE) == 2);
	g_bodyguard.invincible = 0; /* switching off undoes it */
	bodyguard_effects_tick();
	assert(count(INVINCIBLE) == 4 && nth(INVINCIBLE, 2)->args[2] == 0 && nth(INVINCIBLE, 3)->args[2] == 0);
	g_bodyguard.invincible = 7; /* any non-zero value is "on" */
	bodyguard_effects_tick();
	assert(count(INVINCIBLE) == 6 && nth(INVINCIBLE, 4)->args[2] == 1);
	dump("invincible");
}

static void test_follow_toggle(void)
{
	fresh();
	spawn_guards(2);
	g_bodyguard.follow = 1;
	bodyguard_effects_tick();
	dump("follow");
	/* per guard: group of the player (2 slots, result lo/hi), then join with exactly those two slots */
	assert(count(GROUP_OF) == 2 && count(GROUP_JOIN) == 2 && count(GROUP_LEAVE) == 0);
	const FxHostCall* c = nth(GROUP_OF, 0);
	assert(c->slots == 2 && c->args[0] == fx_host_player.slot[0] && c->args[1] == fx_host_player.slot[1]);
	c = nth(GROUP_JOIN, 1);
	assert(c->slots == 4 && c->args[0] == 0x101 && c->args[1] == 0xa101 && c->args[2] == 0x77 && c->args[3] == 0x88);
	ticks(4);
	assert(count(GROUP_JOIN) == 2);
	g_bodyguard.follow = 0; /* undo: leave the group */
	bodyguard_effects_tick();
	assert(count(GROUP_LEAVE) == 2);
	dump("follow-off");
	c = nth(GROUP_LEAVE, 0);
	assert(c->slots == 2 && c->args[0] == 0x100 && c->args[1] == 0xa100);

	/* v0.6 gate: without a current script group the "on" edge falls through to the leave native */
	hook_group_ready = 0;
	fx_host_count = 0;
	g_bodyguard.follow = 1;
	bodyguard_effects_tick();
	assert(count(GROUP_OF) == 0 && count(GROUP_JOIN) == 0 && count(GROUP_LEAVE) == 2);

	/* a guard spawned while follow is on joins at spawn time */
	fresh();
	g_bodyguard.follow = 1;
	bodyguard_effects_reset();
	g_bodyguard.count = 1;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(count(GROUP_OF) == 1 && count(GROUP_JOIN) == 1 && count(GROUP_LEAVE) == 0);
	/* and with the gate closed the spawn makes no group call at all */
	fresh();
	g_bodyguard.follow = 1;
	bodyguard_effects_reset();
	hook_group_ready = 0;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	assert(count(GROUP_OF) == 0 && count(GROUP_JOIN) == 0 && count(GROUP_LEAVE) == 0);
}

static void test_attackers(void)
{
	static const int kModel[4] = {835, 652, 768, 768}; /* Cartel, Armored SWAT, Security, anything else */
	for (int choice = 0; choice < 4; ++choice) {
		fresh();
		g_bodyguard.attacker_model = choice;
		g_bodyguard.attacker_count = 1;
		assert(bodyguard_effects_action(70, 58, 2049));
		finish_job();
		assert(hook_last_model == kModel[choice] && bodyguard_effects_spawned() == 1);
	}
	fresh();
	g_bodyguard.attacker_count = 2;
	g_bodyguard.invincible = 1;
	bodyguard_effects_reset();
	assert(bodyguard_effects_action(70, 58, 2049));
	finish_job();
	dump("attackers");
	assert(bodyguard_effects_spawned() == 2 && bodyguard_effects_guards() == 0);
	/* attackers stay where model_tick put them, are never invincible and never join the player's group */
	assert(count(SET_COORDS) == 0 && count(INVINCIBLE) == 0 && count(GROUP_JOIN) == 0 && count(CONFIG_FLAG) == 0);
	const FxHostCall* c = nth(REL_GROUP, 0);
	assert(c->slots == 3 && c->args[2] == 0x4bad542c);
	static const int kOrder[11] = {6, 7, 16, 17, 23, 36, 43, 102, 138, 143, 154};
	assert(count(COMBAT_ATTR) == 22);
	for (int i = 0; i < 11; ++i) {
		c = nth(COMBAT_ATTR, i);
		assert(c->slots == 4 && c->args[2] == (uint64_t)kOrder[i] && c->args[3] == (i < 8));
	}
	c = nth(0x6f2e990, 0); assert(c->args[2] == 2);
	c = nth(0x703b740, 0); assert(c->args[2] == 0x28);
	c = nth(0x7064320, 0); assert(c->args[2] == 1);
	/* combat task: attacker, player, 0, 0, -1, 0 */
	assert(count(TASK_COMBAT) == 2);
	c = nth(TASK_COMBAT, 1);
	assert(c->slots == 8 && c->args[0] == 0x101 && c->args[1] == 0xa101);
	assert(c->args[2] == fx_host_player.slot[0] && c->args[3] == fx_host_player.slot[1]);
	assert(c->args[4] == 0 && c->args[5] == 0 && c->args[6] == ~UINT64_C(0) && c->args[7] == 0);

	/* v0.6 skips the task when the task pool is nearly full */
	fresh();
	hook_task_room = 0;
	g_bodyguard.attacker_count = 1;
	assert(bodyguard_effects_action(70, 58, 2049));
	finish_job();
	assert(count(TASK_COMBAT) == 0 && count(REL_GROUP) == 1);

	/* attack dogs: the same spawn with the dog model */
	fresh();
	g_bodyguard.attacker_count = 2;
	assert(bodyguard_effects_action(70, 58, 2079));
	finish_job();
	assert(hook_last_model == 419 && bodyguard_effects_spawned() == 2 && count(TASK_COMBAT) == 2);

	/* slider clamp 1..20, list bound 16 */
	fresh();
	g_bodyguard.attacker_count = 50;
	assert(bodyguard_effects_action(70, 58, 2049));
	finish_job();
	assert(bodyguard_effects_spawned() == BODYGUARD_SPAWNED_MAX && hook_requests == 16);
}

static void test_delete_attackers_and_spawned(void)
{
	static const int kRow[2][2] = {{70, 2050}, {71, 2057}};
	for (int row = 0; row < 2; ++row) {
		fresh();
		spawn_guards(2);
		g_bodyguard.attacker_count = 3;
		assert(bodyguard_effects_action(70, 58, 2049));
		finish_job();
		fx_host_count = 0;
		assert(bodyguard_effects_action(kRow[row][0], 58, kRow[row][1]) == 1);
		assert(count(PED_DELETE) == 3);
		ticks(70);
		assert(count(DELETE_ENTITY) == 3 && hook_remove_count == 3);
		for (int i = 0; i < 3; ++i) assert(nth(DELETE_ENTITY, i)->args[0] >= 0x102 && nth(DELETE_ENTITY, i)->args[0] <= 0x104);
		for (int i = 0; i < 3; ++i) assert(hook_removed[i].slot[0] >= 0x102 && hook_removed[i].slot[0] <= 0x104);
		/* the bodyguards (0x100, 0x101) are not part of either row */
		assert(count_for(DELETE_ENTITY, 0x100) == 0 && count_for(DELETE_ENTITY, 0x101) == 0);
		assert(bodyguard_effects_guards() == 2);
	}
}

static void test_roster_drops_dead_handles(void)
{
	fresh();
	spawn_guards(3);
	ticks(64); /* everyone alive: nothing is dropped, one liveness probe per tick */
	assert(bodyguard_effects_guards() == 3);
	const FxHostCall* c = nth(IS_PED, 0);
	assert(c && c->slots == 2);
	/* the entity behind a handle disappears (despawn, mission cleanup): the entry goes within one sweep */
	rule(IS_PED, 0, 0);
	ticks(32);
	assert(bodyguard_effects_guards() == 0);
	/* freed slots are reusable */
	rule(IS_PED, 1, 0);
	spawn_guards(4);
	/* toggles and kill only reach the survivors */
	g_bodyguard.invincible = 1;
	bodyguard_effects_tick();
	assert(count(INVINCIBLE) == 4);
}

static void test_revive(void)
{
	fresh();
	/* nobody nearby: refused, failure sound, no native */
	assert(bodyguard_effects_action(66, 50, 11) == 0 && fx_host_fail == 1 && fx_host_count == 0);
	fresh();
	fx_host_peds[0] = (FxEntity){{0x500, 0x501}};
	fx_host_ped_count = 1;
	rule(PED_STATE, 4, 0); /* alive: v0.6 refuses below state 5 */
	assert(bodyguard_effects_action(66, 50, 11) == 0 && fx_host_fail == 1);
	assert(fx_host_count == 1 && fx_host_calls[0].handler == PED_STATE && fx_host_calls[0].slots == 2);
	fx_host_count = 0;
	rule(PED_STATE, 5, 0);
	rule(HEALTH_MAX, 0, 0); /* unknown maximum -> the v0.6 default 200 */
	assert(bodyguard_effects_action(66, 50, 11) == 1 && fx_host_ok == 1);
	dump("revive");
	assert(fx_host_count == 5);
	static const uint64_t kOrder[5] = {PED_STATE, REVIVE_PREP, HEALTH_MAX, HEALTH7, REVIVE_TASK};
	static const int kSlots[5] = {2, 2, 2, 7, 7};
	for (int i = 0; i < 5; ++i) {
		assert(fx_host_calls[i].handler == kOrder[i] && fx_host_calls[i].slots == kSlots[i]);
		assert(fx_host_calls[i].args[0] == 0x500 && fx_host_calls[i].args[1] == 0x501);
	}
	assert(fx_host_calls[3].args[2] == 200 && fx_host_calls[3].args[3] == 0 && fx_host_calls[3].args[6] == 0);
	assert(fx_host_calls[4].args[2] == 0 && fx_host_calls[4].args[3] == 0 && fx_host_calls[4].args[4] == 1 &&
	       fx_host_calls[4].args[5] == 1 && fx_host_calls[4].args[6] == 0);
	fx_host_count = 0;
	rule(HEALTH_MAX, 328, 0);
	assert(bodyguard_effects_action(66, 50, 11) == 1 && nth(HEALTH7, 0)->args[2] == 328);
	/* task pool full: v0.6 does nothing */
	fx_host_count = 0;
	hook_task_room = 0;
	assert(bodyguard_effects_action(66, 50, 11) == 0 && count(HEALTH7) == 0 && count(REVIVE_PREP) == 0);
}

static void test_request_queue(void)
{
	fresh();
	assert(!bodyguard_effects_post(70, 50, 6)); /* a valid pair, but not on this page */
	assert(!bodyguard_effects_post(66, 50, 12)); /* unsupported */
	bodyguard_menu_action(74, 1);
	assert(bodyguard_effects_post(66, 50, 6));
	assert(!bodyguard_effects_busy() && hook_requests == 0);
	bodyguard_effects_tick();
	assert(bodyguard_effects_busy() && hook_requests == 1);
	finish_job();
	assert(bodyguard_effects_guards() == 1);
	assert(g_bodyguard.pending_action == 74 && g_bodyguard.pending_arg == 1);
	assert(bodyguard_effects_post(66, 50, 9));
	assert(bodyguard_effects_post(66, 50, 7)); /* the latest posted action wins */
	bodyguard_effects_tick();
	assert(count(PED_DELETE) == 1 && count(HEALTH7) == 0);
}

static void test_guard_control_edges(void)
{
	fresh();
	spawn_guards(1);
	g_bodyguard.follow = 1;
	bodyguard_effects_tick();
	assert(count(GROUP_JOIN) == 1);
	fx_host_player = (FxEntity){{0, 0}};
	g_bodyguard.follow = 0;
	bodyguard_effects_tick();
	assert(count(GROUP_LEAVE) == 1); /* detach does not need a local player lookup */

	fresh();
	spawn_guards(1);
	fx_host_player = (FxEntity){{0x100, 0xa100}}; /* another menu made this ped the player */
	assert(bodyguard_effects_action(66, 50, 9));
	assert(bodyguard_effects_action(66, 50, 7));
	assert(count(HEALTH7) == 0 && count(PED_DELETE) == 0);
	assert(bodyguard_effects_guards() == 0);

	fresh();
	spawn_guards(1);
	rule(IS_PED, 0, 0); /* vanished since the last round-robin probe */
	assert(bodyguard_effects_action(66, 50, 7));
	assert(count(PED_DELETE) == 0 && bodyguard_effects_guards() == 0);
}

static void check_weapon(uint64_t handler, int i, uint64_t ped, uint32_t weapon)
{
	const FxHostCall* c = nth(handler, i);
	assert(c && c->slots == (handler == WEAPON_READY ? 5 : 8));
	assert(c->args[0] == ped && c->args[1] == ped + 0xa000 && c->args[2] == weapon);
	assert(c->args[3] == (handler == WEAPON_GIVE) && c->args[4] == 0);
	if (handler == WEAPON_GIVE) assert(!c->args[5] && c->args[6] == 1 && !c->args[7]);
}

static void test_spawn_weapon(void)
{
	fresh();
	g_bodyguard.weapon = 1;
	assert(bodyguard_effects_post(66, 50, 6));
	assert(!fx_host_count);
	ticks(1);                    /* command consumed and preset captured */
	g_bodyguard.weapon = 3;
	finish_job();
	assert(count(WEAPON_READY) == 1 && !count(WEAPON_GIVE));
	check_weapon(WEAPON_READY, 0, 0x100, 0x362c337e);
	rule(WEAPON_READY, 1, 0);
	ticks(14);
	assert(!count(WEAPON_GIVE));
	ticks(1);
	check_weapon(WEAPON_GIVE, 0, 0x100, 0x362c337e);
	ticks(30);
	assert(count(WEAPON_READY) == 2 && count(WEAPON_GIVE) == 1);
	dump("spawn-weapon");
}

static void test_give_weapon(void)
{
	fresh();
	g_bodyguard.count = 2;
	assert(bodyguard_effects_action(66, 50, 6));
	finish_job();
	g_bodyguard.attacker_count = 1;
	assert(bodyguard_effects_action(BODYGUARD_ATTACKERS_PAGE, 58, 2049));
	finish_job();
	assert(!count(WEAPON_READY)); /* None did not queue at spawn */
	g_bodyguard.weapon = 6;
	rule(WEAPON_READY, 1, 0);
	assert(!bodyguard_effects_post(BODYGUARD_ATTACKERS_PAGE, 50, 8));
	assert(bodyguard_effects_post(66, 50, 8));
	assert(!count(WEAPON_READY) && !count(WEAPON_GIVE));
	ticks(1);
	assert(count(WEAPON_READY) == 2 && count(WEAPON_GIVE) == 2);
	check_weapon(WEAPON_READY, 0, 0x100, 0xd1882243);
	check_weapon(WEAPON_GIVE, 0, 0x100, 0xd1882243);
	check_weapon(WEAPON_GIVE, 1, 0x101, 0xd1882243);
	assert(!count_for(WEAPON_GIVE, 0x102)); /* attacker not equipped */
	dump("give-weapon");
}

int main(void)
{
	test_spawn_weapon();
	test_give_weapon();
	test_guard_control_edges();
	test_supported_and_pages();
	test_spawn_count_guards_one_at_a_time();
	test_spawn_limits();
	test_spawn_failures();
	test_delete_only_roster_handles();
	test_delete_cancels_running_job();
	test_kill();
	test_invincible_toggle();
	test_follow_toggle();
	test_attackers();
	test_delete_attackers_and_spawned();
	test_roster_drops_dead_handles();
	test_revive();
	test_request_queue();
	puts("ok|17");
	return 0;
}
