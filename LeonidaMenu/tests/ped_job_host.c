#include <assert.h>
#include "spooner_more.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
/* Reuse the private recording stubs, not the driver's main program. */
#define main vehicle_driver_main
#define g_bodyguardModel stub_model
#define bodyguard_effects_busy stub_busy
#define ba2_busy stub_ba2_busy
#define ol_bodyguard_ped_remove stub_remove
#define fx_call stub_call
#include "test_bodyguard_veh.c"
#undef fx_call
#undef ol_bodyguard_ped_remove
#undef ba2_busy
#undef bodyguard_effects_busy
#undef g_bodyguardModel
#include "tables.h"
#undef main

static int removed, refuse_handle, refuse_remove;
int ol_bodyguard_ped_remove(FxEntity ped)
{
	assert(ped.slot[0] == OBJ(7));
	if (refuse_remove) return 0;
	++removed;
	return 1;
}
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	if (refuse_handle && fn == 0xc962f0) return 0;
	return stub_call(fn, args, n);
}

static int native_count(uintptr_t fn)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; i++) n += fx_host_calls[i].handler == fn;
	return n;
}

static int calls(uintptr_t fn)
{
	int n = 0;
	for (int i = 0; i < fxc_n; i++) n += fxc_fn[i] == fn;
	return n;
}

static void fixture(uint64_t model)
{
	reset();
	spooner_effects_reset();
	setg(BV_A_LOCAL_PED, OBJ(30));
	setg(BV_A_REG_COUNT, 1);
	setg(0xe961810, HEAP + 0x600); setg(0xe961820, HEAP + 0x700); setg(0xe96180c, 1);
	w64(HEAP + 0x600, model); w32(HEAP + 0x700, 0x1234);
	pair_rax = 0x1122334400000077ull; pair_rdx = 0xabcdef0100000005ull;
	ped_ret = OBJ(7); live[7] = 1;
	rule(BV_N_PED_POLL, 1, 0); rule(BV_N_MODEL_LOADED, 1, 0); rule(0x6f5ba70, 1, 0);
}

static void post_row(int page, int index)
{
	MenuItem item;
	assert(spooner_menu_item(page, index, &item, 0));
	spooner_menu_action(item.action, item.arg);
}

int main(void)
{
	FxEntity h = {{0, 0}};
	float pos[] = {11, 12, 13};
	const SpoonerMoreModel* models = spooner_more_models();
	fixture(models[0].model);
	assert(spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE) == SPOONER_MORE_OK);
	assert(spooner_more_spawn_animal(1) == SPOONER_MORE_BUSY);
	assert(pair_calls == 1 && tail_calls == 1 && tail_a[2]);
	uint64_t *p = (uint64_t*)(uintptr_t)tail_a[0];
	assert(p[0] == pair_rax && p[1] == 5);
	assert(!spooner_more_chauffeur_tick()); /* must not poll the standalone job */
	assert(spooner_more_ped_tick(pos, &h) == 1 && h.slot[0] == OBJ(7) && h.slot[1] == 1);
	assert(spooner_more_ped_tick(pos, &h) == 0);
	assert(calls(BV_F_PED_CREATE) == 1 && calls(BV_F_PED_RELEASE) == 1);
	assert(fxc_fn[0] == BV_F_PED_CREATE);
	const uint8_t* req = (const uint8_t*)(uintptr_t)fxc_a[0][0];
	const uint32_t tail[3] = {0x77, 0x11223344, 5};
	assert(memcmp(req + 0x40, pos, sizeof pos) == 0 && memcmp(req + 0x54, tail, sizeof tail) == 0);
	assert(native_count(BV_N_MODEL_RELEASE) == 1 && fxc_a[fxc_n-1][0] == tail_a[0]);

	/* The callee receives a mutable pointer. Release follows acquisition even
	 * if start invalidates the first word before cancellation. */
	fixture(models[0].model);
	assert(spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE) == SPOONER_MORE_OK);
	*(uint64_t*)(uintptr_t)tail_a[0] = 0;
	assert(spooner_more_ped_tick(0, &h) < 0);
	assert(calls(BV_F_PED_RELEASE) == 1 && native_count(BV_N_MODEL_RELEASE) == 1);

	int r = spooner_more_find_ped_row("cs_tal_kb");
	assert(r >= 0);
	fixture(models[r].model);
	post_row(SPOONER_MENU_PAGE_SPAWN, 6);
	assert(spooner_more_ped_menu_tick(0, "not/a/ped", pos, &h) == SPOONER_MORE_NO_MODEL);
	assert(!g_spoonerReq && !fx_host_count && !pair_calls);
	pair_rdx = 0; /* v0.6 tests eax, not edx */
	post_row(SPOONER_MENU_PAGE_SPAWN, 6);
	assert(!spooner_more_ped_menu_tick(0, "cs_tal_kb", pos, &h) && !g_spoonerReq);
	assert(fx_host_calls[0].args[0] == models[r].model);
	assert(spooner_more_ped_tick(pos, &h) == 1);
	assert(calls(BV_F_PED_RELEASE) == 1 && native_count(BV_N_MODEL_RELEASE) == 1);

	fixture(models[0].model);
	pair_rax = 1ull << 32;
	assert(spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE) < 0);
	assert(!tail_calls && !calls(BV_F_PED_RELEASE) && native_count(BV_N_MODEL_RELEASE) == 1);

	fixture(models[0].model);
	fx_host_rule_result[0][0] = 0;
	assert(spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE) == SPOONER_MORE_OK);
	for (int i = 1; i < SPOONER_MORE_PED_RETRY_MAX; ++i) {
		assert(!spooner_more_ped_tick(pos, &h));
		fx_host_count = 0;
	}
	assert(spooner_more_ped_tick(pos, &h) < 0);
	assert(!spooner_more_ped_tick(pos, &h));
	assert(!calls(BV_F_PED_CREATE) && calls(BV_F_PED_RELEASE) == 1 && native_count(BV_N_MODEL_RELEASE) == 1);

	uint32_t seed = SPOONER_MORE_RNG_SEED0;
	uint64_t animal;
	spooner_more_animal_pick(1, &seed, &animal, &r);
	fixture(animal);
	for (int i = -1; i <= 7; i += 8) {
		g_spoonerAnimal = i;
		post_row(SPOONER_MENU_PAGE_EXTRAS, 5);
		assert(spooner_more_ped_menu_tick(0, 0, pos, &h) == SPOONER_MORE_BAD_ARG);
		assert(!g_spoonerReq && !fx_host_count && !pair_calls);
	}
	g_spoonerAnimal = 1;
	post_row(SPOONER_MENU_PAGE_EXTRAS, 5);
	assert(!spooner_more_ped_menu_tick(0, 0, pos, &h) && !g_spoonerReq);
	assert(fx_host_calls[0].args[0] == animal);
	assert(spooner_more_ped_tick(pos, &h) == 1 && spooner_effects_count(SPOONER_KIND_ANIMAL) == 1);
	/* Refusal at the delete boundary must leave the adopted animal tracked. */
	MenuItem del;
	assert(spooner_menu_item(SPOONER_MENU_PAGE_REMOVE, 2, &del, 0));
	assert(spooner_effects_action(SPOONER_MENU_PAGE_REMOVE, del.action, del.arg));
	spooner_effects_tick();
	assert(native_count(0x6f6ca10) == 1 && spooner_effects_count(SPOONER_KIND_ANIMAL) == 1);
	for (int i = 1; i < SPOONER_ROSTER_MAX; ++i)
		assert(spooner_effects_adopt((FxEntity){{(unsigned)i, 5}}, SPOONER_KIND_OBJECT));
	assert(spooner_more_spawn_animal(1) == SPOONER_MORE_BUSY && pair_calls == 1);

	fixture(BV_CHAUFFEUR_PED);
	assert(spooner_more_chauffeur(1) < 0); /* no waypoint */
	setg(BV_A_WAYPOINT_CTX, HEAP + 0x500);
	assert(spooner_more_chauffeur(1) == SPOONER_MORE_OK);
	assert(spooner_more_chauffeur(1) == SPOONER_MORE_BUSY);
	assert(spooner_more_type_ped("cs_tal_kb") == SPOONER_MORE_BUSY);
	assert(spooner_more_chauffeur_tick() < 0); /* missing pool */
	assert(native_count(BV_N_MODEL_RELEASE) == 1);

	BvChauffeur c = {.state = BV_CH_PED_REQUEST};
	BvQueue q = {0};
	q.slot_h[0][0] = OBJ(2); q.slot_h[0][1] = 1; live[2] = 1;
	assert(!bv_chauffeur_tick(&c, &q, H(1), 0, &h));
	live[2] = 0;
	assert(bv_chauffeur_tick(&c, &q, H(1), 0, &h) < 0);
	assert(!bv_chauffeur_tick(&c, &q, H(1), 0, &h));
	assert(!calls(BV_F_PED_CREATE) && calls(BV_F_PED_RELEASE) == 1 && native_count(BV_N_MODEL_RELEASE) == 2);
	/* Use the actual menu row, post queue and script tick, including dismissal. */
	fixture(BV_CHAUFFEUR_PED);
	const MenuItem *start = &kBodyguardOtherPeds[3], *dismiss = &kBodyguardOtherPeds[4];
	setg(BV_A_WAYPOINT_CTX, HEAP + 0x500);
	*start->value = 1;
	wf(HEAP + 0x5d0, 71); wf(HEAP + 0x5d4, -19);
	uint64_t pool = HEAP + 0x1000, slots = HEAP + 0x1200;
	setg(BV_VEH_POOL, pool); w64(pool, OBJ(2)); w64(pool + 0x20, slots);
	w32(pool + 8, 0x200); w32(pool + 0xc, 1);
	assert(!bodyguard_effects_post(BODYGUARD_ATTACKERS_PAGE, start->action, start->arg));
	assert(bodyguard_effects_post(BODYGUARD_OTHER_PEDS_PAGE, start->action, start->arg));
	assert(!fx_host_count);
	bodyguard_effects_tick();
	w32(slots, 0x1ffff); live[2] = 1;
	w64(OBJ(2) + 0x20, HEAP + 0x3000); w64(HEAP + 0x3060, BV_CHAUFFEUR_CAR);
	w32(OBJ(2) + 0x30, 2); wf(OBJ(2) + 0x70, 10); wf(OBJ(2) + 0x74, 20);
	for (int i = 0; i < 4; ++i) bodyguard_effects_tick();
	assert(calls(BV_F_PED_CREATE) == 1 && native_count(BV_N_WARP) == 2);
	int seats = 0;
	for (int i = 0; i < fx_host_count; ++i) {
		FxHostCall *call = &fx_host_calls[i];
		if (call->handler == BV_N_WARP) {
			assert(call->slots == 5 && call->args[2] == OBJ(2));
			assert(call->args[4] == (seats ? 0 : UINT64_MAX));
			++seats;
		} else if (call->handler == 0x7133f10) {
			assert(seats == 2 && call->slots == 9);
			assert(call->args[0] == OBJ(7) && call->args[2] == OBJ(2));
			assert(call->args[4] == fx_xy(71, -19) && call->args[6] == fx_float(30));
			assert(call->args[7] == 0x104083 && call->args[8] == fx_float(10));
		}
	}
	assert(native_count(0x7133f10) == 1);
	assert(spooner_more_chauffeur(1) == SPOONER_MORE_BUSY);
	assert(bodyguard_effects_post(BODYGUARD_OTHER_PEDS_PAGE, dismiss->action, dismiss->arg));
	bodyguard_effects_tick();
	assert(removed == 1 && calls(BV_F_DELETE_VEHICLE) == 1);
	assert(spooner_more_chauffeur_dismiss() && removed == 1 && calls(BV_F_DELETE_VEHICLE) == 1);
	assert(calls(BV_F_PED_RELEASE) == 1 && native_count(BV_N_MODEL_RELEASE) == 2);

	spooner_more_animal_pick(1, &seed, &animal, &r);
	fixture(animal);
	fx_host_rule_result[2][0] = 0;
	assert(spooner_more_spawn_animal(1) == SPOONER_MORE_OK);
	refuse_remove = 1;
	assert(spooner_more_ped_tick(pos, &h) < 0 && removed == 1);
	assert(spooner_more_spawn_animal(1) == SPOONER_MORE_BUSY);
	refuse_remove = 0;
	assert(!spooner_more_ped_tick(pos, &h) && removed == 2);

	fixture(models[391].model);
	/* Legacy host request only: the installed category list is read-only. */
	spooner_menu_action(SPOONER_MENU_ACTION_UNAVAILABLE, 74);
	assert(!spooner_more_ped_menu_tick(SPOONER_MORE_ARG_PED_ROW_BASE + 391, 0, pos, &h) && !g_spoonerReq);
	post_row(SPOONER_MENU_PAGE_EXTRAS, 2); /* do not consume Drop stash bag */
	assert(spooner_more_ped_menu_tick(0, 0, pos, &h) == 1);
	assert(g_spoonerReq == SPOONER_MENU_ACTION_DROP_STASH);
	assert(spooner_more_ped_menu_tick(0, 0, pos, &h) == 0 && g_spoonerReq == SPOONER_MENU_ACTION_DROP_STASH);
	assert(spooner_effects_count(SPOONER_KIND_ANIMAL) == 1);

	fixture(BV_CHAUFFEUR_PED);
	setg(BV_A_WAYPOINT_CTX, HEAP + 0x500);
	assert(spooner_more_chauffeur(1) == SPOONER_MORE_OK);
	assert(spooner_more_chauffeur_dismiss() && spooner_more_chauffeur_dismiss());
	assert(native_count(BV_N_MODEL_RELEASE) == 1 && !pair_calls);
	assert(spooner_more_chauffeur_tick() == 0);

	fixture(models[0].model);
	refuse_handle = 1;
	assert(spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE) == SPOONER_MORE_OK);
	assert(spooner_more_ped_tick(pos, &h) < 0);
	assert(calls(BV_F_PED_RELEASE) == 1 && native_count(BV_N_MODEL_RELEASE) == 1);
	assert(spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE) == SPOONER_MORE_BUSY);
	return 0;
}
