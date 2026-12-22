#include "spooner_more.h"
#include "spooner_more_table.inc"
#if SPOONER_MORE_PED_CAPABLE
#include "bodyguard_veh.h"
#include "bodyguard_effects.h"
#include "spooner_effects.h"
#include "spooner_menu.h"
#endif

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
		return "ped start 0x1d07e80: scratch, placement and ownership await console measurement";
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

#if SPOONER_MORE_PED_CAPABLE
/* One script-thread owner. Neither prepared nor scratch may move between ticks. */
static BvChauffeur s_driver;
static BvQueue s_car;
static FxEntity s_player;
static int s_animal;
static FxEntity s_retire;
static uintptr_t s_retire_object;

static int ped_busy(void)
{
	return s_driver.state != BV_CH_IDLE || s_driver.job.model || s_driver.job.unresolved ||
	       fx_valid(s_driver.ped) || s_car.release_mask || fx_valid(s_retire);
}
static int roster_full(void) { return spooner_effects_count(SPOONER_KIND_ANY) >= SPOONER_ROSTER_MAX; }
#endif

static int submit_ped(uint64_t model, int animal)
{
#if SPOONER_MORE_PED_CAPABLE
	if (ped_busy() || roster_full()) return SPOONER_MORE_BUSY;
	if (!bv_ped_job_begin(&s_driver.job, model)) return SPOONER_MORE_PED_FAILED;
	s_animal = animal;
	return SPOONER_MORE_OK;
#else
	(void)model; (void)animal;
	return SPOONER_MORE_BLOCKED_PED_CREATE;
#endif
}

int spooner_more_chauffeur(int speed_choice)
{
	if ((unsigned)speed_choice > 2) return SPOONER_MORE_BAD_ARG;
#if SPOONER_MORE_PED_CAPABLE
	if (ped_busy()) return SPOONER_MORE_BUSY;
	FxVec3 p;
	float fwd[2];
	if (!fx_player(&s_player) || !fx_coords(s_player, &p) || !bv_local_forward(fwd)) return SPOONER_MORE_PED_FAILED;
	float pos[3] = {p.x, p.y, p.z};
	FxEntity none = {{0, 0}};
	return bv_chauffeur_start(&s_driver, &s_car, s_player, pos, fwd, none, none, speed_choice, 0, 0)
	    ? SPOONER_MORE_OK : SPOONER_MORE_PED_FAILED;
#else
	return SPOONER_MORE_BLOCKED_PED_CREATE;
#endif
}

#if SPOONER_MORE_PED_CAPABLE
int spooner_more_chauffeur_dismiss(void)
{
	if (s_driver.state != BV_CH_IDLE) bv_chauffeur_cancel(&s_driver, &s_car);
	if (fx_valid(s_driver.ped)) {
		if (!ol_bodyguard_ped_remove(s_driver.ped)) return 0; /* keep for retry */
		s_driver.ped = (FxEntity){{0, 0}};
	}
	if (s_car.slot_h[0][0] || s_car.slot_h[0][1]) bv_slot_release(&s_car, 0, s_player);
	return !s_driver.job.unresolved && !s_car.release_mask;
}

int spooner_more_ped_menu_tick(int row_arg, const char* name, const float target[3], FxEntity* out)
{
	/* Host producer and consumer run on the same thread. No live OSK or
	 * category choice is inferred from the request argument. */
	if (s_driver.job.model || fx_valid(s_retire)) return spooner_more_ped_tick(target, out);
	int rc;
	if (g_spoonerReq == SPOONER_MENU_ACTION_UNAVAILABLE && g_spoonerArg == 74)
		rc = spooner_more_peds_animals(row_arg);
	else if (g_spoonerReq == SPOONER_MENU_ACTION_TYPE_NAME && g_spoonerArg == SPOONER_MORE_ARG_TYPE_PED)
		rc = spooner_more_type_ped(name);
	else if (g_spoonerReq == SPOONER_MENU_ACTION_SPAWN_ANIMAL && g_spoonerArg == SPOONER_MORE_ARG_SPAWN_ANIMAL)
		rc = spooner_more_spawn_animal(g_spoonerAnimal);
	else return 0;
	g_spoonerReq = 0;
	return rc;
}

int spooner_more_chauffeur_tick(void)
{
	if (s_driver.state == BV_CH_IDLE || s_driver.state == BV_CH_DRIVE) return 0;
	int rc = bv_chauffeur_tick(&s_driver, &s_car, s_player, 0, 0);
	if (rc < 0) spooner_more_chauffeur_dismiss();
	return rc;
}
#endif

int spooner_more_ped_tick(const float target[3], FxEntity* out)
{
#if SPOONER_MORE_PED_CAPABLE
	if (fx_valid(s_retire)) {
		if (!s_retire_object || fx_entity_from_handle(s_retire.slot) != s_retire_object ||
		    !ol_bodyguard_ped_remove(s_retire)) return SPOONER_MORE_PED_FAILED;
		s_retire = (FxEntity){{0, 0}};
		return 0;
	}
	if (s_driver.state != BV_CH_IDLE || !s_driver.job.model) return 0;
	int rc = bv_ped_job_tick(&s_driver.job, roster_full() ? 0 : target, SPOONER_MORE_PED_RETRY_MAX, out);
	if (rc > 0 && s_animal && !spooner_effects_adopt(*out, SPOONER_KIND_ANIMAL)) {
		s_retire_object = fx_entity_from_handle(out->slot);
		if (!s_retire_object || !ol_bodyguard_ped_remove(*out)) s_retire = *out;
		return SPOONER_MORE_PED_FAILED;
	}
	return rc;
#else
	(void)target; (void)out;
	return SPOONER_MORE_BLOCKED_PED_CREATE;
#endif
}

int spooner_more_peds_animals(int row_arg)
{
	unsigned r = (unsigned)row_arg - SPOONER_MORE_ARG_PED_ROW_BASE;
	if (r >= SPOONER_MORE_MODEL_ROWS) return SPOONER_MORE_BAD_ARG;
	for (unsigned i = 0; i < SPOONER_MORE_ANIMAL_GROUPS; ++i)
		if (r - k_groups[i][0] < k_groups[i][1]) return submit_ped(k_models[r].model, 1);
	return submit_ped(k_models[r].model, 0);
}

int spooner_more_type_ped(const char* name)
{
	int r = spooner_more_find_ped_row(name);
	if (r < 0) return SPOONER_MORE_NO_MODEL; /* v0.6 would fall back to the 0x667a6 string hash: not ported */
	return spooner_more_peds_animals(SPOONER_MORE_ARG_PED_ROW_BASE + r);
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
	/* A corrupt selector must not silently roll a different group or consume RNG. */
	if ((unsigned)group >= SPOONER_MORE_ANIMAL_GROUPS) return SPOONER_MORE_BAD_ARG;
	uint64_t model; int row;
	uint32_t next = g_rng;
	spooner_more_animal_pick(group, &next, &model, &row);
	int rc = submit_ped(model, 1);
	if (rc == SPOONER_MORE_OK) g_rng = next;
	return rc;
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
