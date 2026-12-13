/* Host test for spooner_effects.c: roster, delete rows and the freeze toggle.
 *
 * Links against tests/fx_host_stub.c, compiled with -Dfx_native=fx_host_native_inner so this file can sit in
 * front of the recorder and answer GET_ENTITY_TYPE per entity (the stub's rules are per handler only). Every
 * call still lands in fx_host_calls[] unchanged. No game address is reached. */
#include "fx.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
#include <stdio.h>
#include <string.h>

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_ok, fx_host_fail;
void fx_host_reset(void);
void fx_host_native_inner(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]);

/* tools/game/native_handlers.tsv (runtime handlers) */
#define H_DELETE 0x6f6ca10u /* DELETE_ENTITY (Entity p0) */
#define H_FREEZE 0x6f641e0u /* v0.6 .text 0x7b14 */
#define F_RESOLVE 0xaccc70u
#define F_REMOVE 0x20748c0u
#define H_TYPE 0x6f5ba70u   /* GET_ENTITY_TYPE (Entity p0) */

/* Scripted world: an entity is alive until it is listed here. */
static FxEntity dead[160];
static int dead_count;
static int delete_refused; /* DELETE_ENTITY leaves the entity alive (the game's script-ownership gate) */

static int is_dead(uint64_t a, uint64_t b)
{
	for (int i = 0; i < dead_count; i++)
		if (dead[i].slot[0] == a && dead[i].slot[1] == b) return 1;
	return 0;
}
static void kill(FxEntity e)
{
	if (!is_dead(e.slot[0], e.slot[1])) dead[dead_count++] = e;
}

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	fx_host_native_inner(handler, args, slots, out);
	if (handler == H_TYPE && out) {
		out[0] = is_dead(args[0], args[1]) ? 0 : 3;
		out[1] = out[2] = out[3] = 0;
	}
	if (handler == H_DELETE && !delete_refused) kill((FxEntity){{args[0], args[1]}});
}

static int failures;
#define CHECK(cond) \
	do { \
		if (!(cond)) { \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			++failures; \
		} \
	} while (0)

/* Native trace keeps a logical delete marker for the pre-existing roster assertions.
 * Raw steps have their own trace, including their position relative to the native calls. */
static struct { uint64_t op, arg; int native_index; } raw[64];
static int raw_count, wrong_type, protect_player, missing_pointer;
static FxEntity resolved;
static uintptr_t ptr;

static void raw_step(uint64_t op, uint64_t arg)
{
	CHECK(raw_count < 64);
	if (raw_count >= 64) return;
	raw[raw_count].op = op;
	raw[raw_count].arg = arg;
	raw[raw_count++].native_index = fx_host_count;
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int slots)
{
	CHECK(slots == 1 && args[0]);
	if (fn == F_RESOLVE) {
		resolved = *(const FxEntity *)(uintptr_t)args[0];
		CHECK(resolved.slot[1] == resolved.slot[0] - 0xA000u + 0xB0000000u);
		ptr = 0x100000u + 16 * (uintptr_t)resolved.slot[0];
		raw_step(fn, resolved.slot[0]);
		return missing_pointer ? 0 : ptr;
	}
	CHECK(fn == F_REMOVE && args[0] == ptr && !wrong_type && !protect_player && !missing_pointer);
	raw_step(fn, args[0]);
	fx_host_native_inner(H_DELETE, resolved.slot, 2, 0); /* marker, not a native request */
	if (!delete_refused) kill(resolved);
	return 0;
}

uint32_t fx_read32(uintptr_t addr)
{
	CHECK(addr == ptr + 0x30);
	raw_step(32, addr);
	return wrong_type ? 2 : 0x1204;
}

uint64_t fx_read64(uintptr_t addr)
{
	CHECK(addr == 0xe0dbcb0u);
	raw_step(64, addr);
	return protect_player ? ptr : 0;
}

static FxEntity ent(int n)
{
	return (FxEntity){{0xA000u + (uint64_t)n, 0xB0000000u + (uint64_t)n}};
}

static void world_reset(void)
{
	fx_host_reset();
	spooner_effects_reset();
	dead_count = 0;
	raw_count = wrong_type = protect_player = missing_pointer = 0;
	delete_refused = 0;
	g_spoonerFreeze = 0;
	g_spoonerReq = g_spoonerArg = 0;
}

/* Call i is `handler` on entity n with exactly `slots` slots; the third slot is `extra` when there is one. */
static int call_is(int i, uint64_t handler, int n, int slots, uint64_t extra)
{
	if (i >= fx_host_count) return 0;
	const FxHostCall* c = &fx_host_calls[i];
	FxEntity e = ent(n);
	if (c->handler != handler || c->slots != slots) return 0;
	if (c->args[0] != e.slot[0] || c->args[1] != e.slot[1]) return 0;
	if (slots == 3 && c->args[2] != extra) return 0;
	return 1;
}
static int count_handler(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; i++) n += fx_host_calls[i].handler == handler;
	return n;
}
/* The n-th call (0-based) to `handler`, as an index into fx_host_calls, or -1. */
static int nth(uint64_t handler, int n)
{
	for (int i = 0; i < fx_host_count; i++)
		if (fx_host_calls[i].handler == handler && n-- == 0) return i;
	return -1;
}
static void quiet_ticks(int n)
{
	while (n-- > 0) spooner_effects_tick();
}

static void test_adopt_and_count(void)
{
	world_reset();
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == 0);
	CHECK(spooner_effects_adopt((FxEntity){{0, 0}}, SPOONER_KIND_OBJECT) == 0); /* zero handle */
	CHECK(fx_host_count == 0);                                                  /* refused before any game call */
	CHECK(spooner_effects_adopt(ent(1), 0) == 0);                               /* ANY is not a kind to adopt */
	CHECK(spooner_effects_adopt(ent(1), 7) == 0);
	CHECK(fx_host_count == 0);

	CHECK(spooner_effects_adopt(ent(1), SPOONER_KIND_OBJECT) == 1);
	CHECK(fx_host_count == 1 && call_is(0, H_TYPE, 1, 2, 0)); /* liveness probe, Entity = 2 slots */
	CHECK(spooner_effects_adopt(ent(2), SPOONER_KIND_ANIMAL) == 1);
	CHECK(spooner_effects_adopt(ent(3), SPOONER_KIND_OBJECT) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 2);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == 3);
	CHECK(spooner_effects_count(7) == 0);

	/* the same entity twice stays one entry (a second DELETE_ENTITY on it must never happen) */
	CHECK(spooner_effects_adopt(ent(1), SPOONER_KIND_OBJECT) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == 3);

	/* an entity the game does not know is not adopted */
	kill(ent(9));
	CHECK(spooner_effects_adopt(ent(9), SPOONER_KIND_OBJECT) == 0);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == 3);

	/* count is pure bookkeeping: no game call (it serves a status row outside the script tick) */
	int before = fx_host_count;
	(void)spooner_effects_count(SPOONER_KIND_ANY);
	CHECK(fx_host_count == before);
}

static void test_roster_bound(void)
{
	world_reset();
	for (int i = 0; i < SPOONER_ROSTER_MAX; i++) CHECK(spooner_effects_adopt(ent(i), SPOONER_KIND_OBJECT) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == SPOONER_ROSTER_MAX);
	/* full, everyone alive: refused, nothing evicted (an evicted entity would stay in the world untracked) */
	CHECK(spooner_effects_adopt(ent(SPOONER_ROSTER_MAX), SPOONER_KIND_OBJECT) == 0);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == SPOONER_ROSTER_MAX);
	/* full, but two entries are gone: the sweep makes room */
	kill(ent(5));
	kill(ent(40));
	CHECK(spooner_effects_adopt(ent(SPOONER_ROSTER_MAX), SPOONER_KIND_ANIMAL) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == SPOONER_ROSTER_MAX - 1);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 1);
	CHECK(count_handler(H_DELETE) == 0 && count_handler(H_FREEZE) == 0);
}

static void test_action_routing(void)
{
	world_reset();
	spooner_effects_adopt(ent(1), SPOONER_KIND_OBJECT);
	spooner_effects_adopt(ent(2), SPOONER_KIND_ANIMAL);
	fx_host_reset();
	/* not this module's rows: the caller keeps the request path */
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_MAP_ICONS, 12) == 0);
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 3) == 0);
	CHECK(spooner_effects_action(74, SPOONER_MENU_ACTION_DELETE, 1) == 0);
	CHECK(spooner_effects_action(74, SPOONER_MENU_ACTION_TYPE_NAME, 32) == 0);
	CHECK(spooner_effects_action(76, SPOONER_MENU_ACTION_DROP_STASH, 3) == 0);
	CHECK(spooner_effects_action(76, SPOONER_MENU_ACTION_SPAWN_ANIMAL, 4) == 0);
	CHECK(spooner_effects_action(78, SPOONER_MENU_ACTION_TOW_PART, 16) == 0);
	CHECK(spooner_effects_action(73, SPOONER_MENU_ACTION_UNAVAILABLE, 76) == 0);
	for (int a = 0; a < 256; a++)
		if (a != SPOONER_MENU_ACTION_DELETE) CHECK(spooner_effects_action(75, (uint8_t)a, 1) == 0);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 0);
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == 2);

	/* the action itself makes no game call: pad.c runs it in the pad hook, the tick does the work */
	fx_host_reset();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 1);
	CHECK(fx_host_count == 0);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 1);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 0);

	/* nothing of that kind in the roster: 0, so the row stays a request */
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 0);
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 2) == 0);
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 5) == 1);
	spooner_effects_tick();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 13) == 0);
	/* this module never writes the request globals */
	CHECK(g_spoonerReq == 0 && g_spoonerArg == 0);
}

/* objects 1,2,4,6 and animals 3,5, adopted in that order */
static void mixed_roster(void)
{
	world_reset();
	spooner_effects_adopt(ent(1), SPOONER_KIND_OBJECT);
	spooner_effects_adopt(ent(2), SPOONER_KIND_OBJECT);
	spooner_effects_adopt(ent(3), SPOONER_KIND_ANIMAL);
	spooner_effects_adopt(ent(4), SPOONER_KIND_OBJECT);
	spooner_effects_adopt(ent(5), SPOONER_KIND_ANIMAL);
	spooner_effects_adopt(ent(6), SPOONER_KIND_OBJECT);
	fx_host_reset();
}

static void test_delete_last_object(void)
{
	mixed_roster();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 1);
	spooner_effects_tick();
	/* probe, delete, confirm: all on the newest object (6), nothing else deleted */
	CHECK(call_is(0, H_TYPE, 6, 2, 0));
	CHECK(call_is(1, H_DELETE, 6, 2, 0));
	CHECK(call_is(2, H_TYPE, 6, 2, 0));
	CHECK(count_handler(H_DELETE) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 3);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 2);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);

	/* again: the animal 5 is newer than object 4 and is skipped */
	fx_host_reset();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 1);
	spooner_effects_tick();
	CHECK(call_is(0, H_TYPE, 4, 2, 0));
	CHECK(call_is(1, H_DELETE, 4, 2, 0));
	CHECK(count_handler(H_DELETE) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 2);

	/* the newest object died by itself: dropped without a DELETE_ENTITY, the next one is taken */
	fx_host_reset();
	kill(ent(2));
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 1);
	spooner_effects_tick();
	CHECK(call_is(0, H_TYPE, 2, 2, 0));
	CHECK(call_is(1, H_TYPE, 1, 2, 0));
	CHECK(call_is(2, H_DELETE, 1, 2, 0));
	CHECK(call_is(3, H_TYPE, 1, 2, 0));
	CHECK(count_handler(H_DELETE) == 1);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 0);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 2);
	/* one request = one run */
	fx_host_reset();
	quiet_ticks(4);
	CHECK(count_handler(H_DELETE) == 0);
}

static void test_delete_all_objects(void)
{
	mixed_roster();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 2) == 1);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 4);
	/* newest first: 6, 4, 2, 1; each DELETE_ENTITY is exactly the two entity slots */
	CHECK(call_is(nth(H_DELETE, 0), H_DELETE, 6, 2, 0));
	CHECK(call_is(nth(H_DELETE, 1), H_DELETE, 4, 2, 0));
	CHECK(call_is(nth(H_DELETE, 2), H_DELETE, 2, 2, 0));
	CHECK(call_is(nth(H_DELETE, 3), H_DELETE, 1, 2, 0));
	/* probe before and after every delete, same entity */
	for (int k = 0; k < 4; k++) {
		static const int order[4] = {6, 4, 2, 1};
		int d = nth(H_DELETE, k);
		CHECK(call_is(d - 1, H_TYPE, order[k], 2, 0));
		CHECK(call_is(d + 1, H_TYPE, order[k], 2, 0));
	}
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 0);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 2);
	CHECK(fx_host_ok == 1 && fx_host_fail == 0);
}

static void test_delete_animals(void)
{
	mixed_roster();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 5) == 1);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 2);
	CHECK(call_is(nth(H_DELETE, 0), H_DELETE, 5, 2, 0));
	CHECK(call_is(nth(H_DELETE, 1), H_DELETE, 3, 2, 0));
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 4);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 0);
}

static void test_delete_everything(void)
{
	mixed_roster();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 13) == 1);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 6);
	for (int k = 0; k < 6; k++) CHECK(call_is(nth(H_DELETE, k), H_DELETE, 6 - k, 2, 0));
	CHECK(spooner_effects_count(SPOONER_KIND_ANY) == 0);
	/* only roster members: no other handler, no other entity */
	CHECK(count_handler(H_DELETE) + count_handler(H_TYPE) == fx_host_count);
}

static void test_delete_refused_keeps_entry(void)
{
	mixed_roster();
	delete_refused = 1;
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 2) == 1);
	spooner_effects_tick();
	/* tried once each, still alive afterwards: the roster keeps them, and the user hears the refusal */
	CHECK(count_handler(H_DELETE) == 4);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 4);
	CHECK(fx_host_ok == 0 && fx_host_fail == 1);
	/* "last": one attempt on the newest, it does not walk on to older objects */
	fx_host_reset();
	CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 1);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 1 && call_is(nth(H_DELETE, 0), H_DELETE, 6, 2, 0));
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 4);
}

static void test_dead_entries_are_dropped_by_the_tick(void)
{
	mixed_roster();
	kill(ent(2));
	kill(ent(5));
	/* the sweep looks at one entry per tick; two rounds are more than enough */
	quiet_ticks(12);
	CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 3);
	CHECK(spooner_effects_count(SPOONER_KIND_ANIMAL) == 1);
	CHECK(count_handler(H_DELETE) == 0 && count_handler(H_FREEZE) == 0);
	/* at most one probe per tick, always GET_ENTITY_TYPE with the two entity slots */
	CHECK(fx_host_count == 12);
	for (int i = 0; i < fx_host_count; i++) CHECK(fx_host_calls[i].handler == H_TYPE && fx_host_calls[i].slots == 2);
	/* order of the survivors is intact: delete-all still goes 6, 4, 1 */
	fx_host_reset();
	spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 2);
	spooner_effects_tick();
	CHECK(count_handler(H_DELETE) == 3);
	CHECK(call_is(nth(H_DELETE, 0), H_DELETE, 6, 2, 0));
	CHECK(call_is(nth(H_DELETE, 1), H_DELETE, 4, 2, 0));
	CHECK(call_is(nth(H_DELETE, 2), H_DELETE, 1, 2, 0));
	/* empty roster: the tick is silent */
	world_reset();
	quiet_ticks(5);
	CHECK(fx_host_count == 0);
}

static void test_freeze_toggle(void)
{
	mixed_roster();
	/* off: nothing is frozen, nothing is unfrozen */
	quiet_ticks(3);
	CHECK(count_handler(H_FREEZE) == 0);

	/* on: every object once, (entity slot0, slot1, 1), animals untouched */
	fx_host_reset();
	g_spoonerFreeze = 1;
	spooner_effects_tick();
	CHECK(count_handler(H_FREEZE) == 4);
	CHECK(call_is(nth(H_FREEZE, 0), H_FREEZE, 1, 3, 1));
	CHECK(call_is(nth(H_FREEZE, 1), H_FREEZE, 2, 3, 1));
	CHECK(call_is(nth(H_FREEZE, 2), H_FREEZE, 4, 3, 1));
	CHECK(call_is(nth(H_FREEZE, 3), H_FREEZE, 6, 3, 1));
	/* not repeated while it stays on */
	fx_host_reset();
	quiet_ticks(10);
	CHECK(count_handler(H_FREEZE) == 0);

	/* newly adopted while on: the object is frozen on the next tick, the animal is not */
	spooner_effects_adopt(ent(7), SPOONER_KIND_OBJECT);
	spooner_effects_adopt(ent(8), SPOONER_KIND_ANIMAL);
	fx_host_reset();
	spooner_effects_tick();
	CHECK(count_handler(H_FREEZE) == 1);
	CHECK(call_is(nth(H_FREEZE, 0), H_FREEZE, 7, 3, 1));

	/* off: undone for every object that was frozen, (entity, 0), once */
	fx_host_reset();
	g_spoonerFreeze = 0;
	spooner_effects_tick();
	CHECK(count_handler(H_FREEZE) == 5);
	CHECK(call_is(nth(H_FREEZE, 0), H_FREEZE, 1, 3, 0));
	CHECK(call_is(nth(H_FREEZE, 1), H_FREEZE, 2, 3, 0));
	CHECK(call_is(nth(H_FREEZE, 2), H_FREEZE, 4, 3, 0));
	CHECK(call_is(nth(H_FREEZE, 3), H_FREEZE, 6, 3, 0));
	CHECK(call_is(nth(H_FREEZE, 4), H_FREEZE, 7, 3, 0));
	fx_host_reset();
	quiet_ticks(10);
	CHECK(count_handler(H_FREEZE) == 0);

	/* adopted while off, never frozen: switching on and off again touches it exactly twice */
	spooner_effects_adopt(ent(9), SPOONER_KIND_OBJECT);
	fx_host_reset();
	quiet_ticks(2);
	CHECK(count_handler(H_FREEZE) == 0);

	/* any non-zero value of the toggle is "on", and the BOOL slot is still exactly 1 */
	world_reset();
	spooner_effects_adopt(ent(1), SPOONER_KIND_OBJECT);
	fx_host_reset();
	g_spoonerFreeze = 5;
	spooner_effects_tick();
	CHECK(count_handler(H_FREEZE) == 1 && call_is(nth(H_FREEZE, 0), H_FREEZE, 1, 3, 1));

	/* a frozen object that is deleted is not unfrozen afterwards */
	spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 13);
	spooner_effects_tick();
	fx_host_reset();
	g_spoonerFreeze = 0;
	quiet_ticks(3);
	CHECK(fx_host_count == 0);
}

static void test_delete_then_freeze_in_one_tick(void)
{
	mixed_roster();
	g_spoonerFreeze = 1;
	spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1);
	spooner_effects_tick();
	/* the delete runs first, so the deleted object 6 is never frozen */
	CHECK(count_handler(H_DELETE) == 1);
	CHECK(count_handler(H_FREEZE) == 3);
	CHECK(nth(H_DELETE, 0) < nth(H_FREEZE, 0));
	for (int i = 0; i < fx_host_count; i++)
		if (fx_host_calls[i].handler == H_FREEZE) CHECK(fx_host_calls[i].args[0] != ent(6).slot[0]);
}

static void check_raw_delete(int at, int n, int native_index)
{
	uint64_t handle = ent(n).slot[0], object = 0x100000u + 16 * handle;
	const uint64_t ops[] = {F_RESOLVE, 32, 64, F_REMOVE};
	const uint64_t args[] = {handle, object + 0x30, 0xe0dbcb0u, object};
	CHECK(at + 4 <= raw_count);
	for (int i = 0; i < 4; ++i) {
		CHECK(raw[at + i].op == ops[i] && raw[at + i].arg == args[i]);
		CHECK(raw[at + i].native_index == native_index);
	}
}

static void test_exact_object_delete(void)
{
	for (int arg = 1; arg <= 2; ++arg) {
		mixed_roster();
		CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, arg) == 1);
		CHECK(raw_count == 0 && fx_host_count == 0);
		spooner_effects_tick();
		int count = arg == 1 ? 1 : 4;
		CHECK(raw_count == 4 * count && fx_host_count == 3 * count + 1);
		const int order[] = {6, 4, 2, 1};
		for (int i = 0; i < count; ++i) {
			CHECK(call_is(3*i, H_TYPE, order[i], 2, 0));
			check_raw_delete(4*i, order[i], 3*i+1);
			CHECK(call_is(3*i+2, H_TYPE, order[i], 2, 0));
		}
	}
	for (int i = 0; i < 3; ++i) {
		mixed_roster();
		missing_pointer = i == 0; wrong_type = i == 1; protect_player = i == 2;
		CHECK(spooner_effects_action(75, SPOONER_MENU_ACTION_DELETE, 1) == 1);
		spooner_effects_tick();
		CHECK(raw_count == i + 1 && count_handler(H_DELETE) == 0);
		CHECK(spooner_effects_count(SPOONER_KIND_OBJECT) == 4 && fx_host_fail == 1);
	}
}

static void test_manual_freeze_is_not_repeated(void)
{
	world_reset();
	g_spoonerFreeze = 1;
	CHECK(spooner_effects_adopt_manual(ent(1), 1));
	spooner_effects_tick();
	CHECK(count_handler(H_FREEZE) == 0);
	g_spoonerFreeze = 0;
	spooner_effects_tick();
	CHECK(count_handler(H_FREEZE) == 1 && call_is(nth(H_FREEZE, 0), H_FREEZE, 1, 3, 0));
}

int main(void)
{
	test_exact_object_delete();
	test_manual_freeze_is_not_repeated();
	test_adopt_and_count();
	test_roster_bound();
	test_action_routing();
	test_delete_last_object();
	test_delete_all_objects();
	test_delete_animals();
	test_delete_everything();
	test_delete_refused_keeps_entry();
	test_dead_entries_are_dropped_by_the_tick();
	test_freeze_toggle();
	test_delete_then_freeze_in_one_tick();
	if (failures) {
		printf("spooner effects: %d failure(s)\n", failures);
		return 1;
	}
	printf("spooner effects: ok\n");
	return 0;
}
