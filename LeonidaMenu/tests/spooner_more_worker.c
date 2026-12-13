/* Host worker for spooner_more.c: no game, mocked memory (fx_write_stub) and recorded natives (fx_host_stub). */
#include <stdio.h>
#include <string.h>
#include "../src/spooner_more.h"
extern void fx_stub_map(uintptr_t base);
typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256]; extern int fx_host_count; extern void fx_host_reset(void);
extern uint64_t fx_host_result[4]; extern FxVec3 fx_host_player_pos;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static void w64(uintptr_t a, uint64_t v) { fx_write32(a, (uint32_t)v); fx_write32(a + 4, (uint32_t)(v >> 32)); }
int main(void)
{
	const SpoonerMoreModel* m = spooner_more_models();
	CHECK(m[0].model == 0x6b13b6b43f959856ull && m[0].name_hash == 0xe472b687u);
	CHECK(m[0x67f].model == 0x201823ead37caaba && m[0x67f].name_hash == 0x8ce9a76fu);
	CHECK(spooner_more_groups()[0][0] == 391 && spooner_more_groups()[0][1] == 43);
	CHECK(spooner_more_groups()[6][0] == 619 && spooner_more_groups()[6][1] == 33);
	/* every typed name hash resolves to its own row (names are ELF strings hashed with the same function) */
	CHECK(spooner_more_joaat("cs_tal_kb") != 0);
	CHECK(spooner_more_find_ped_row("not_a_ped_name_zz") == -1);
	CHECK(spooner_more_find_ped_row(0) == -1);
	CHECK(spooner_more_find_ped_row("CS_TAL_KB") == spooner_more_find_ped_row("cs_tal_kb")); /* lower-casing */
	CHECK(spooner_more_find_ped_row("cs_tal_kb") == 350);
	CHECK(spooner_more_find_ped_row("s_m_x_aa_armoredswat_00") == 652);
	/* rng: xorshift32 13/17/5 from the v0.6 seed, n==0 gives 0 */
	uint32_t st = SPOONER_MORE_RNG_SEED0;
	uint32_t a = spooner_more_rng(&st, 0);
	CHECK(a == 0);
	uint32_t x = 0x9e3779b9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	CHECK(st == x); /* state advances even for n == 0 (.text 0x641a0 stores before the test) */
	st = SPOONER_MORE_RNG_SEED0;
	CHECK(spooner_more_rng(&st, 43) == x % 43);
	/* animal pick: two independent rolls, model from roll 1, row from roll 2 */
	uint64_t model; int row; st = SPOONER_MORE_RNG_SEED0;
	CHECK(spooner_more_animal_pick(0, &st, &model, &row) == SPOONER_MORE_OK);
	uint32_t y = x; y ^= y << 13; y ^= y >> 17; y ^= y << 5;
	CHECK(model == m[391 + x % 43].model && row == (int)(391 + y % 43));
	st = SPOONER_MORE_RNG_SEED0;
	CHECK(spooner_more_animal_pick(99, &st, &model, &row) == SPOONER_MORE_OK && row >= 391 && row < 391 + 43); /* out of range -> group 0 */
	/* front target: dir*4 + pos, z - 0.9 */
	float ped[3] = { 10, 20, 30 }, dir[2] = { 0, 1 }, out[3];
	spooner_more_front_target(ped, dir, out);
	CHECK(out[0] == 10.0f && out[1] == 24.0f && out[2] == 30.0f - 0.9f);
	/* reveal map: 0x1104 cells, 0x30 per tick, native 0x7115a90 with 3 slots, origin -6500 step 200, 66 columns */
	fx_host_reset(); spooner_more_reveal_begin();
	CHECK(spooner_more_reveal_active() == 1);
	CHECK(spooner_more_reveal_tick() == 0x30 && fx_host_count == 0x30 && spooner_more_reveal_counter() == 0x30);
	CHECK(fx_host_calls[0].handler == 0x7115a90 && fx_host_calls[0].slots == 3 && fx_host_calls[0].args[1] == 0 && fx_host_calls[0].args[2] == 0);
	float f[2]; memcpy(f, &fx_host_calls[0].args[0], 8); CHECK(f[0] == -6500.0f && f[1] == -6500.0f);
	memcpy(f, &fx_host_calls[1].args[0], 8); CHECK(f[0] == -6300.0f && f[1] == -6500.0f);
	int total = 0x30; int guard = 0;
	while (spooner_more_reveal_active() && guard++ < 1000) total += spooner_more_reveal_tick();
	CHECK(total == 0x1104 && spooner_more_reveal_counter() == 0x1104 && spooner_more_reveal_active() == 0);
	CHECK(spooner_more_reveal_done_pending() == 1 && spooner_more_reveal_done_pending() == 0);
	CHECK(spooner_more_reveal_tick() == 0);
	/* inert rows: no native may be issued */
	fx_host_reset();
	CHECK(spooner_more_saved_maps() == SPOONER_MORE_BLOCKED_SAVED_FILES);
	CHECK(spooner_more_saved_vehicles() == SPOONER_MORE_BLOCKED_SAVED_FILES);
	CHECK(spooner_more_peds_animals(0x200000) == SPOONER_MORE_BLOCKED_PED_CREATE);
	CHECK(spooner_more_peds_animals(0x200680) == SPOONER_MORE_BAD_ARG);
	CHECK(spooner_more_type_ped("cs_tal_kb") == SPOONER_MORE_BLOCKED_PED_CREATE);
	CHECK(spooner_more_type_ped("zz") == SPOONER_MORE_NO_MODEL);
	CHECK(spooner_more_spawn_animal(1) == SPOONER_MORE_BLOCKED_PED_CREATE);
	CHECK(fx_host_count == 0);
	/* stash: registry lookup through fx_read; empty registry -> NO_MODEL */
	fx_stub_map(0xe961000);
	CHECK(spooner_more_drop_stash(5000) == SPOONER_MORE_NO_MODEL);
	/* one slot (count 1): keys at 0xe962000, vals at 0xe962100, 2 entries; 2nd bag hash lives at index 1 */
	fx_write32(0xe961804, 1);
	w64(0xe961810, 0xe962000); w64(0xe961820, 0xe962100); fx_write32(0xe96180c, 2);
	w64(0xe962000, 0x1111); w64(0xe962008, spooner_more_bag_hashes[1]);
	fx_write32(0xe962100, 0x40000005u); fx_write32(0xe962104, 0x00001234u);
	CHECK(spooner_more_registry_lookup(spooner_more_bag_hashes[1]) == 0x1234);
	CHECK(spooner_more_registry_lookup(spooner_more_bag_hashes[0]) == 0);
	SpoonerMoreStashPlan plan;
	CHECK(spooner_more_stash_plan(5000, ped, dir, &plan) == SPOONER_MORE_OK);
	CHECK(plan.model == spooner_more_bag_hashes[1] && plan.cash == 5000 && plan.pos[1] == 24.0f && plan.pos[2] == 30.0f - 0.9f);
	CHECK(spooner_more_stash_plan(-3, ped, dir, &plan) == SPOONER_MORE_OK && plan.cash == 1);
	fx_host_player_pos.x = 1; fx_host_count = 0;
	CHECK(spooner_more_drop_stash(5000) == SPOONER_MORE_BLOCKED_BAG_CONSUMER);
	CHECK(fx_host_count == 0);
	/* blocker names present exactly for the inert rows */
	CHECK(spooner_more_blocker_name(SPOONER_MORE_ROW_REVEAL_MAP) == 0);
	for (int r = 0; r < SPOONER_MORE_ROW_COUNT; r++) if (r != SPOONER_MORE_ROW_REVEAL_MAP) CHECK(spooner_more_blocker_name((SpoonerMoreRow)r) != 0);
	printf("%d checks failed\n", fails);
	return fails != 0;
}
