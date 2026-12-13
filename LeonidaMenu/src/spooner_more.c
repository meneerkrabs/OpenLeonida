#include "spooner_more.h"
#include "spooner_more_table.inc"

const uint64_t spooner_more_bag_hashes[SPOONER_MORE_BAG_MODELS] = {
	UINT64_C(0xcc8b2ec5037e818d), UINT64_C(0xd0eb066852f87a30), UINT64_C(0xefffd54f1d2716a5), /* ELF 0xfb230 */
};

const SpoonerMoreModel* spooner_more_models(void) { return k_models; }
const uint16_t (*spooner_more_groups(void))[2] { return k_groups; }

const char* spooner_more_blocker_name(SpoonerMoreRow row)
{
	switch (row) {
	case SPOONER_MORE_ROW_SAVED_MAPS:
	case SPOONER_MORE_ROW_SAVED_VEHICLES:
		return "action 0x43 consumer + folder lister (0x15d6cc/0x15d6f0) + XML round-trip";
	case SPOONER_MORE_ROW_PEDS_ANIMALS:
	case SPOONER_MORE_ROW_TYPE_PED:
	case SPOONER_MORE_ROW_SPAWN_ANIMAL:
		return "ped create path 0x2ec0430 (rax+edx) and 0x1d07e80 (0x60 byte zero stack tail): fx_call lacks both";
	case SPOONER_MORE_ROW_DROP_STASH:
		return "spoon-tick cash branch .text 0x651ba..0x65258 and 4-slot queue 0x649b1/0x64d83";
	default: return 0;
	}
}

uint32_t spooner_more_joaat(const char* s)
{
	uint32_t h = 0;
	for (; *s; s++) {
		uint32_t c = (unsigned char)*s;
		if (c - 0x41u < 0x1au) c += 0x20;
		h += c; h *= 0x401u; h ^= h >> 6;
	}
	h *= 9u; h ^= h >> 11; h *= 0x8001u;
	return h;
}

int spooner_more_find_ped_row(const char* name)
{
	if (!name) return -1;
	uint32_t h = spooner_more_joaat(name);
	for (int i = 0; i < SPOONER_MORE_MODEL_ROWS; i++)
		if (k_models[i].name_hash == h) return i;
	return -1;
}

uint32_t spooner_more_rng(uint32_t* state, uint32_t n)
{
	uint32_t x = *state;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	*state = x;
	return n ? x % n : 0;
}

int spooner_more_animal_pick(int group, uint32_t* st, uint64_t* model, int* row)
{
	if (!st || !model || !row) return SPOONER_MORE_BAD_ARG;
	unsigned g = (unsigned)group < SPOONER_MORE_ANIMAL_GROUPS ? (unsigned)group : 0; /* .text 0x65c6b cmov */
	uint32_t start = k_groups[g][0], count = k_groups[g][1];
	uint32_t r1 = spooner_more_rng(st, count);
	*model = k_models[start + r1].model;
	uint32_t r2 = spooner_more_rng(st, count);
	*row = (int)(start + r2);
	return SPOONER_MORE_OK;
}

void spooner_more_front_target(const float ped[3], const float dir[2], float out[3])
{
	out[0] = dir[0] * SPOONER_MORE_BAG_DISTANCE + ped[0];
	out[1] = dir[1] * SPOONER_MORE_BAG_DISTANCE + ped[1];
	out[2] = ped[2] + SPOONER_MORE_BAG_Z_OFFSET;
}

uint32_t spooner_more_registry_lookup(uint64_t hash)
{
	uint32_t count = fx_read32((uintptr_t)SPOONER_MORE_REGISTRY_COUNT);
	if (!count) return 0;
	uintptr_t s = (uintptr_t)(hash % count) * SPOONER_MORE_REGISTRY_STRIDE;
	uintptr_t base = (uintptr_t)SPOONER_MORE_REGISTRY_SLOT + s;
	uint64_t keys = fx_read64(base);              /* 0xe961810 */
	uint64_t vals = fx_read64(base + 0x10);       /* 0xe961820 */
	if (!keys || !vals) return 0;
	uint32_t excl_n = fx_read32(base + 0x1c);     /* 0xe96182c */
	uint64_t excl = fx_read64(base + 0x20);       /* 0xe961830 */
	uint32_t n = fx_read32(base - 4);             /* 0xe96180c */
	uint32_t id = 0; int found = 0;
	for (uint32_t i = 0; i < n; i++)
		if (fx_read64((uintptr_t)keys + 8u * i) == hash) { id = fx_read32((uintptr_t)vals + 4u * i); found = 1; break; }
	if (!found) return 0;
	if (excl)
		for (uint32_t i = 0; i < excl_n; i++)
			if (((fx_read32((uintptr_t)excl + 4u * i) ^ id) & SPOONER_MORE_ID_MASK) == 0) return 0;
	id &= SPOONER_MORE_ID_MASK;
	return id == SPOONER_MORE_ID_MASK ? 0 : id;
}

int spooner_more_model_is_ped(uint64_t model)
{
	uint64_t a[2] = { model, 0 }, out[4] = { 0, 0, 0, 0 };
	fx_native((uintptr_t)SPOONER_MORE_NAT_IS_PED, a, 2, out);
	return (int)(out[0] & 1);
}

int spooner_more_stash_plan(int cash, const float ped[3], const float dir[2], SpoonerMoreStashPlan* out)
{
	if (!out || !ped || !dir) return SPOONER_MORE_BAD_ARG;
	uint64_t model = 0;
	for (int i = 0; i < SPOONER_MORE_BAG_MODELS && !model; i++)
		if (spooner_more_registry_lookup(spooner_more_bag_hashes[i])) model = spooner_more_bag_hashes[i];
	if (!model) return SPOONER_MORE_NO_MODEL;
	out->model = model;
	out->cash = cash > 0 ? cash : 1; /* .text 0x8894: cmpl $0; jle -> 1 */
	spooner_more_front_target(ped, dir, out->pos);
	return SPOONER_MORE_OK;
}

int spooner_more_saved_maps(void) { return SPOONER_MORE_BLOCKED_SAVED_FILES; }
int spooner_more_saved_vehicles(void) { return SPOONER_MORE_BLOCKED_SAVED_FILES; }

int spooner_more_peds_animals(int row_arg)
{
	unsigned r = (unsigned)(row_arg - SPOONER_MORE_ARG_PED_ROW_BASE);
	if (r >= SPOONER_MORE_MODEL_ROWS) return SPOONER_MORE_BAD_ARG;
	return SPOONER_MORE_BLOCKED_PED_CREATE;
}

int spooner_more_type_ped(const char* name)
{
	int r = spooner_more_find_ped_row(name);
	if (r < 0) return SPOONER_MORE_NO_MODEL; /* v0.6 would fall back to the 0x667a6 string hash: not ported */
	return SPOONER_MORE_BLOCKED_PED_CREATE;
}

int spooner_more_drop_stash(int cash)
{
	FxEntity p; FxVec3 pos; float ped[3], dir[2] = { 0.0f, 1.0f }; SpoonerMoreStashPlan plan;
	if (!fx_player(&p) || !fx_coords(p, &pos)) return SPOONER_MORE_BAD_ARG;
	ped[0] = pos.x; ped[1] = pos.y; ped[2] = pos.z;
	int rc = spooner_more_stash_plan(cash, ped, dir, &plan);
	return rc ? rc : SPOONER_MORE_BLOCKED_BAG_CONSUMER;
}

static uint32_t g_rng = SPOONER_MORE_RNG_SEED0;

int spooner_more_spawn_animal(int group)
{
	uint64_t model; int row;
	spooner_more_animal_pick(group, &g_rng, &model, &row);
	return SPOONER_MORE_BLOCKED_PED_CREATE;
}

static int g_rv_count, g_rv_active, g_rv_done;

void spooner_more_reveal_begin(void) { g_rv_count = 0; g_rv_active = 1; g_rv_done = 0; }
int spooner_more_reveal_active(void) { return g_rv_active; }
int spooner_more_reveal_counter(void) { return g_rv_count; }
int spooner_more_reveal_done_pending(void) { int d = g_rv_done; g_rv_done = 0; return d; }

int spooner_more_reveal_tick(void)
{
	if (!g_rv_active) return 0;
	int sent = 0;
	for (int i = 0; i < SPOONER_MORE_REVEAL_PER_TICK && g_rv_count < SPOONER_MORE_REVEAL_CELLS; i++) {
		uint64_t a[3], out[4] = { 0, 0, 0, 0 };
		int quot = g_rv_count / SPOONER_MORE_REVEAL_COLS, rem = g_rv_count % SPOONER_MORE_REVEAL_COLS;
		a[0] = fx_xy((float)rem * SPOONER_MORE_REVEAL_STEP + SPOONER_MORE_REVEAL_ORIGIN,
		             (float)quot * SPOONER_MORE_REVEAL_STEP + SPOONER_MORE_REVEAL_ORIGIN);
		a[1] = 0; a[2] = 0;
		fx_native((uintptr_t)SPOONER_MORE_NAT_REVEAL, a, 3, out);
		g_rv_count++; sent++;
	}
	if (g_rv_count >= SPOONER_MORE_REVEAL_CELLS) { g_rv_active = 0; g_rv_done = 1; }
	return sent;
}
