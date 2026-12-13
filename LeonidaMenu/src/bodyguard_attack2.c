/* Bodyguard > Spawn and attackers (v0.6 p181), group-8 rows. Transcription of leonida06-menu.elf FUN_0013e60e
 * (group 8 cases 0x1/0xa/0xb/0xc, creation tick .text 0x43f70..0x4473c, post-creation 0x44666..0x44ec8) and its helpers.
 * Native dispatcher is menu 0x5b9cf/0x5c160 (edi = handler, rsi = args, edx = slots, rcx = out): runtime = immediate +
 * 0x400000. tools/v06_port.py --verify checks every "v0.6 0x<site>" define against the immediate at that site.
 *
 * Menu globals (value pointers of the p181 rows, verified in the row records at 0xccb40/0xccb80/0xccbc0/0xccc40/0xccc80):
 *   0x184278 Model (0 Cartel -> DAT_001fbae0[5], 1 SWAT -> [3], else Security -> [1])   = g_bodyguard.attacker_model
 *   0x11a058 Count                                                                      = g_bodyguard.attacker_count
 *   0x11a080 Weapon (index into the u32 table 0xfb9b0)                                  = g_bodyguard.attacker_weapon
 *   0x184284 Vehicle attackers (0 Car, 1 Heli)                                          = g_bodyguard.vehicle_attackers
 *   0x18427c Clone of me as (0 Neutral, 1 Companion, 2 Enemy)                           = g_bodyguard.clone_as
 *   0x184280 vehicle-attacker press counter (slot = counter % 3 + 1, increments even when the job is busy)
 *
 * BUILT (row by row, see tests/test_bodyguard_attack2.py):
 *   Spawn attackers  case 1: weapon through the script-context grant FUN_0016b345 (0x6b345), kind-1 setup FUN_0019eeaa.
 *   Passengers       case 0xb: free-seat scan FUN_0019bdf6, per-ped re-scan, warp FUN_0019effe, guard group FUN_0019f039.
 *   Sentry here      case 0xc: kind 2, native 0x7132350 (10 slots) with the spawn anchor, no follow setup.
 * INERT, named blockers (bodyguard_attack2_blocker): Vehicle attackers (pure plan/anchor/seat helpers are built and
 * pinned), Clone of me as (pure slot-adoption helpers built).
 * Weapon: FUN_00169fb9(0, hash) also arms a guard-slot equipment job (state 1, 0x128a20 slot 0), but v0.6 restores the whole
 * 0x60-byte block right after (0x446be..0x446e6), so for attackers only FUN_0016b345's grant remains; there is no
 * subsequent equipment job (the poll/give of 0x2fe12 only runs on guard slots).
 * Deviations: the spawn position comes from ol_model_spawn_* (3 m ahead of the player) instead of player + forward * 2.0
 * (0xd37bc); the 0x228a20 scratch block that v0.6 saves/restores around the weapon call is not touched; a null holder in the script-context lookup returns 0 instead of dereferencing. */
#include "bodyguard_attack2.h"
#include "bodyguard_menu.h"

/* ---- natives (runtime = v0.6 immediate + 0x400000) ---- */
#define BA2_N_GET_VEHICLE   0x6eeeb50u /* v0.6 0x9b386: FUN_0019b35f {ped, 0} 3 slots -> vehicle handle in out[0..1] */
#define BA2_N_SEAT_COUNT    0x71ab1d0u /* v0.6 0x9be1f: FUN_0019bdf6 {veh, 0, 0} 2 slots -> int */
#define BA2_N_SEAT_FREE     0x7197c60u /* v0.6 0x9be4e: FUN_0019bdf6 {veh, seat, 0} 3 slots -> bit 0 free */
#define BA2_N_WARP          0x6eed140u /* v0.6 0x9f029: FUN_0019effe {ped, veh, seat} 5 slots */
#define BA2_N_REL_GROUP     0x705db90u /* v0.6 0x9eed2: {ped, group hash} 3 slots (also 0x9f04e) */
#define BA2_N_COMBAT_ATTR   0x6f2fda0u /* v0.6 0x9ef05: {ped, id, on} 4 slots (also 0x9ef39, 0x44e02) */
#define BA2_N_ATTACKER_A    0x6f2e990u /* v0.6 0x9ef55: {ped, 2} 3 slots */
#define BA2_N_ATTACKER_B    0x703b740u /* v0.6 0x9ef6f: {ped, 0x28} 3 slots */
#define BA2_N_NO_EVENTS     0x7064320u /* v0.6 0x9ef89: {ped, 1} 3 slots (also 0x9f06d) */
#define BA2_N_TASK_COMBAT   0x711bf30u /* v0.6 0x9efb6: FUN_0019b2c9 "P\0\0M\0" 8 slots */
#define BA2_N_INVINCIBLE    0x6f63a70u /* v0.6 0x44e1f: sentry {ped, 1} 3 slots */
#define BA2_N_SENTRY_A      0x6f641e0u /* v0.6 0x44e39: sentry {ped, 1} 3 slots */
#define BA2_N_SENTRY_B      0x6f32640u /* v0.6 0x44e57: sentry {ped, 60.0f, 0} 4 slots */
#define BA2_N_SENTRY_TASK   0x7132350u /* v0.6 0x44ebb: sentry task, 10 slots */
#define BA2_N_GIVE_CTX      0x717a0b0u /* v0.6 0x6b462: FUN_0016b345 {ped, 0x8171d92, 0x66532dd} 4 slots */
#define BA2_N_IS_PED        0x6f5b4f0u /* roster liveness, same native bodyguard_effects.c uses (IS_ENTITY_A_PED) */

/* ---- data/constants (no site verification: no mov-immediate at the source) ---- */
#define BA2_GROUP_ATTACKER 0x4bad542cu  /* v0.6 data ecx-imm at 0x9eed7 */
#define BA2_GROUP_GUARD    0xa448ef1cu  /* v0.6 data ecx-imm at 0x9f053 (FUN_0019f039) */
#define BA2_CTX_ID         0x8171d92u   /* v0.6 data FUN_0016b345 cmp at 0x6b3c5 */
#define BA2_CTX_ARG        0x66532ddu   /* v0.6 data 0x6b453 */
#define BA2_CTX_MAGIC      0xa72fa80ull /* v0.6 data 0x6b3f2 */
#define BA2_A_CTX_ARRAY    0xc71ee78u   /* v0.6 data 0x6b356: pointer */
#define BA2_A_CTX_COUNT    0xc71ee80u   /* v0.6 data 0x6b391: u16 */
#define BA2_HUMAN_CLASS    0xf6a70676u  /* v0.6 data 0x4464a: ped info +0x264 */
#define BA2_SENTRY_FLOAT   60.0f        /* v0.6 data 0x44e5c (0x42700000) */
#define BA2_SENTRY_SEATS   0            /* kind 2 has no seat */
#define BA2_VEH_CAR        0x96ced66c211414edull /* v0.6 data case 10 */
#define BA2_VEH_HELI       0x7261f9eaa39b720eull /* v0.6 data case 10 */
#define BA2_HELI_Z         40.0f        /* v0.6 data 0xd3870 */
#define BA2_VEH_DIST       (-35.0f)     /* v0.6 data 0xd37f8 */
#define BA2_VEH_DZ         (-0.9f)      /* v0.6 data 0xd39e4 */
#define BA2_GROUND_DZ      0.3f         /* v0.6 data 0xd39bc */
#define BA2_PROBE_DZ       30.0f        /* v0.6 data 0xd3798 */
#define BA2_STALL_MAX      600          /* v0.6 0x4577d: 600 ticks (300 without toggle 0x14ea28) */

/* kModels indices of DAT_001fbae0[5/3/1] (bodyguard_effects.c: BG_MODEL_*) */
#define BA2_MODEL_CARTEL   835
#define BA2_MODEL_SWAT     652
#define BA2_MODEL_SECURITY 768

static const uint8_t kCombat[8] = {6, 7, 16, 17, 23, 36, 43, 102}; /* v0.6 data 0xd4e80 */
static const uint8_t kFriendly[3] = {138, 143, 154};               /* v0.6 data 0xfce40 */
static const uint32_t kWeapon[7] = {0, 0x362c337e, 0x78f78bad, 0xf238661c, 0x298d4e30, 0x5dd5e66d, 0xd1882243}; /* 0xfb9b0 */
/* FUN_0016b345: weapon hash -> value at 0xf8c20[index of the hash in the 0x6f-entry table 0xef550] */
static const uint32_t kGrant[6][2] = {
	{0x362c337e, 0x56942ded}, {0x78f78bad, 0x24de69e6}, {0xf238661c, 0x097f53ad},
	{0x298d4e30, 0xae11dba5}, {0x5dd5e66d, 0xba1880ba}, {0xd1882243, 0x636719b7},
};

typedef struct { FxEntity e; uint8_t kind; } Own;
static Own s_own[BA2_OWN_MAX];
static struct { int active, kind, model, left, made, ticks, waiting, seat; FxEntity veh; } s_job;

static int same(FxEntity a, FxEntity b) { return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1]; }

static void call(uintptr_t h, const uint64_t* a, int n, uint64_t* out) { fx_native(h, a, n, out); }
static void ped_val(uintptr_t h, FxEntity p, uint64_t v) { uint64_t a[3] = {p.slot[0], p.slot[1], v}; call(h, a, 3, 0); }
static void ped_val2(uintptr_t h, FxEntity p, uint64_t v, uint64_t w) { uint64_t a[4] = {p.slot[0], p.slot[1], v, w}; call(h, a, 4, 0); }

uint32_t ba2_weapon_hash(int index) { return index >= 0 && index < 7 ? kWeapon[index] : 0; }

int ba2_attacker_model_index(int m) { return m == 0 ? BA2_MODEL_CARTEL : m == 1 ? BA2_MODEL_SWAT : BA2_MODEL_SECURITY; }

/* ---- FUN_0016b345: weapon grant through the script context ---- */
static uintptr_t script_ctx(void)
{
	uint64_t arr = fx_read64(BA2_A_CTX_ARRAY);
	uint32_t n = arr ? (fx_read32(BA2_A_CTX_COUNT) & 0xffffu) : 0;
	if (n > 0xfff) return 0;
	for (uint32_t i = 0; i < n; ++i) {
		uintptr_t e = (uintptr_t)arr + 0x10u + (uintptr_t)i * 0x18u;
		if (fx_read32(e - 0x10u) != BA2_CTX_ID || (fx_read32(e) & 0xffffu) != 1u) continue;
		uint64_t holder = fx_read64(e - 8u);
		uint64_t ctx = holder ? fx_read64((uintptr_t)holder) : 0;
		if (!ctx) continue; /* v0.6 keeps scanning while the context is null */
		return fx_read64((uintptr_t)ctx) == BA2_CTX_MAGIC ? (uintptr_t)ctx : 0;
	}
	return 0;
}

static int grant_weapon(FxEntity ped, uint32_t hash)
{
	uint32_t am = 0;
	for (int i = 0; i < 6; ++i)
		if (kGrant[i][0] == hash) am = kGrant[i][1];
	uintptr_t ctx = am ? script_ctx() : 0;
	if (!ctx) return 0;
	uint32_t save[5];
	for (int i = 0; i < 5; ++i) save[i] = fx_read32(ctx + 0x18u + 4u * (unsigned)i); /* memcpy 0x14 bytes */
	fx_write32(ctx + 0x18u, hash);
	fx_write32(ctx + 0x1cu, am); /* 16-byte store at +0x1c: {am, 0, 500 (u64)} from rodata 0xd3840 words {0,500,..} */
	fx_write32(ctx + 0x20u, 0);
	fx_write32(ctx + 0x24u, 500);
	fx_write32(ctx + 0x28u, 0);
	uint64_t a[4] = {ped.slot[0], ped.slot[1], BA2_CTX_ID, BA2_CTX_ARG};
	call(BA2_N_GIVE_CTX, a, 4, 0);
	for (int i = 0; i < 5; ++i) fx_write32(ctx + 0x18u + 4u * (unsigned)i, save[i]);
	return 1;
}

/* v0.6 0x4461e..0x446be: not for kinds 3/5, ped info pointer valid and human (+0x264), DAT_0021a080 != 0 */
int bodyguard_attack2_equip(FxEntity ped, int kind)
{
	if (kind == 3 || kind == 5 || !g_bodyguard.attacker_weapon) return 0;
	uintptr_t ent = fx_entity_from_handle(ped.slot);
	uint64_t info = ent ? fx_read64(ent + 0x20u) : 0;
	if (info < 0x10000ull || info >= 0x800000000000ull || (info & 7u) || fx_read32((uintptr_t)info + 0x264u) != BA2_HUMAN_CLASS) return 0;
	return grant_weapon(ped, ba2_weapon_hash(g_bodyguard.attacker_weapon));
}

/* ---- FUN_0019eeaa / FUN_0019f039 / FUN_0019effe ---- */
void ba2_attacker_setup(FxEntity ped, FxEntity player, int combat)
{
	ped_val(BA2_N_REL_GROUP, ped, BA2_GROUP_ATTACKER);
	for (int i = 0; i < 8; ++i) ped_val2(BA2_N_COMBAT_ATTR, ped, kCombat[i], 1);
	for (int i = 0; i < 3; ++i) ped_val2(BA2_N_COMBAT_ATTR, ped, kFriendly[i], 0);
	ped_val(BA2_N_ATTACKER_A, ped, 2);
	ped_val(BA2_N_ATTACKER_B, ped, 0x28);
	ped_val(BA2_N_NO_EVENTS, ped, 1);
	if (combat && ol_bodyguard_task_room()) {
		uint64_t a[8] = {ped.slot[0], ped.slot[1], player.slot[0], player.slot[1], 0, 0, ~UINT64_C(0), 0};
		call(BA2_N_TASK_COMBAT, a, 8, 0);
	}
}

static void guard_group(FxEntity ped)
{
	ped_val(BA2_N_REL_GROUP, ped, BA2_GROUP_GUARD);
	ped_val(BA2_N_NO_EVENTS, ped, 1);
}

static void warp(FxEntity ped, FxEntity veh, int seat)
{
	uint64_t a[5] = {ped.slot[0], ped.slot[1], veh.slot[0], veh.slot[1], (uint64_t)(int64_t)seat};
	call(BA2_N_WARP, a, 5, 0);
}

/* ---- FUN_0019b35f + FUN_0019bdf6 ---- */
int ba2_free_seat(FxEntity ped, FxEntity* vehicle)
{
	uint64_t a[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
	call(BA2_N_GET_VEHICLE, a, 3, out);
	FxEntity v = {{out[0], out[1]}};
	if (vehicle) *vehicle = v;
	if (!(v.slot[0] | v.slot[1])) return -2;
	uint64_t c[3] = {v.slot[0], v.slot[1], 0}, n[4] = {0, 0, 0, 0};
	call(BA2_N_SEAT_COUNT, c, 2, n);
	int32_t count = (int32_t)n[0];
	for (int s = 0; s < count && s < 16; ++s) {
		uint64_t b[3] = {v.slot[0], v.slot[1], (uint64_t)s}, r[4] = {0, 0, 0, 0};
		call(BA2_N_SEAT_FREE, b, 3, r);
		if (r[0] & 1u) return s;
	}
	return -2;
}

/* ---- roster ---- */
static int alive(FxEntity e)
{
	uint64_t a[2] = {e.slot[0], e.slot[1]}, out[4] = {0, 0, 0, 0};
	if (!fx_valid(e)) return 0;
	call(BA2_N_IS_PED, a, 2, out);
	return (int)(out[0] & 1u);
}

int ba2_owned(int kind)
{
	int n = 0;
	for (int i = 0; i < BA2_OWN_MAX; ++i)
		if (s_own[i].kind && (!kind || s_own[i].kind == kind)) ++n;
	return n;
}

static int own_add(FxEntity e, int kind)
{
	for (int i = 0; i < BA2_OWN_MAX; ++i)
		if (!s_own[i].kind) { s_own[i].e = e; s_own[i].kind = (uint8_t)kind; return 1; }
	return 0;
}

int ba2_busy(void) { return s_job.active; }

/* v0.6 FUN_0019b039(mask): remove owned peds of the kinds in the bit mask (case 2: 0x42, case 9: 0x7e) */
int bodyguard_attack2_delete(uint32_t kind_mask)
{
	int n = 0;
	for (int i = 0; i < BA2_OWN_MAX; ++i) {
		if (!s_own[i].kind || !((kind_mask >> s_own[i].kind) & 1u)) continue;
		if (alive(s_own[i].e)) { ol_bodyguard_ped_remove(s_own[i].e); ++n; }
		s_own[i].kind = 0;
	}
	return n;
}

/* ---- creation job (FUN_0019bb8a state machine over the existing model hooks) ---- */
static int job_start(int kind, int model, int count)
{
	if (s_job.active) { fx_sound_fail(); return 0; } /* v0.6 FUN_0015c645(6) */
	s_job.active = 1; s_job.kind = kind; s_job.model = model; s_job.left = count < 1 ? 1 : count > 20 ? 20 : count;
	s_job.made = s_job.ticks = s_job.waiting = 0; s_job.seat = -2;
	return 1;
}

static void job_end(int fail)
{
	s_job.active = 0; s_job.waiting = 0;
	if (fail) fx_sound_fail();
}

/* the part after a ped exists: weapon first (0x44666), then the kind switch (0x4471e) */
static void post_create(FxEntity ped, FxEntity player)
{
	bodyguard_attack2_equip(ped, s_job.kind);
	switch (s_job.kind) {
	case BA2_KIND_ATTACKER: ba2_attacker_setup(ped, player, 1); break;
	case BA2_KIND_PASSENGER: {
		warp(ped, s_job.veh, s_job.seat); /* vehicle and seat of the scan before this ped (0x44f8f) */
		guard_group(ped);
		break;
	}
	case BA2_KIND_SENTRY: {
		FxVec3 pos = {0, 0, 0}, here = {0, 0, 0};
		fx_coords(ped, &pos);
		fx_coords(player, &here);
		guard_group(ped);
		for (int i = 0; i < 8; ++i) ped_val2(BA2_N_COMBAT_ATTR, ped, kCombat[i], 1);
		ped_val(BA2_N_INVINCIBLE, ped, 1);
		ped_val(BA2_N_SENTRY_A, ped, 1);
		ped_val2(BA2_N_SENTRY_B, ped, fx_float(BA2_SENTRY_FLOAT), 0);
		if (ol_bodyguard_task_room()) {
			uint64_t a[10] = {ped.slot[0], ped.slot[1], fx_xy(pos.x, pos.y), fx_float(here.z), fx_float(BA2_SENTRY_FLOAT),
			                  ~UINT64_C(0), 0, 0, 0, 0};
			call(BA2_N_SENTRY_TASK, a, 10, 0);
		}
		break;
	}
	default: break;
	}
}

void bodyguard_attack2_tick(void)
{
	FxEntity player = {{0, 0}};
	if (s_job.active) {
		if (!fx_player(&player)) { job_end(1); }
		else if (!s_job.waiting) {
			if (s_job.kind == BA2_KIND_PASSENGER) { /* seat re-scan before every ped: 0x44f8f..0x44fa4 */
				s_job.seat = ba2_free_seat(player, &s_job.veh);
				if (s_job.seat < 0) { job_end(1); goto prune; }
			}
			int r = ol_model_spawn_request(s_job.model);
			if (r > 0) { s_job.waiting = 1; s_job.ticks = 0; }
			else if (r < 0 || ++s_job.ticks > BA2_STALL_MAX) job_end(1);
		} else {
			FxEntity ped = {{0, 0}};
			int st = ol_model_spawn_take(&ped);
			if (st == 0) { if (++s_job.ticks > BA2_STALL_MAX) job_end(1); }
			else {
				s_job.waiting = 0;
				if (st < 0 || same(ped, player) || !alive(ped) || !own_add(ped, s_job.kind)) job_end(1);
				else {
					post_create(ped, player);
					++s_job.made;
					if (--s_job.left <= 0) s_job.active = 0;
				}
			}
		}
	}
prune:
	for (int i = 0; i < BA2_OWN_MAX; ++i) /* one liveness probe per tick, like the effects roster */
		if (s_own[i].kind && !alive(s_own[i].e)) { s_own[i].kind = 0; break; }
}

/* ---- action rows ---- */
int bodyguard_attack2_action(int32_t arg)
{
	FxEntity player;
	switch (arg) {
	case BODYGUARD_PED_SPAWN_ATTACKERS: /* case 1: kind 1, Count, slot 0 */
		return job_start(BA2_KIND_ATTACKER, ba2_attacker_model_index(g_bodyguard.attacker_model), g_bodyguard.attacker_count);
	case BODYGUARD_PED_PASSENGERS: /* case 0xb: needs a free seat now, else the "Sit in a vehicle" message */
		if (!fx_player(&player) || ba2_free_seat(player, 0) < 0) { fx_sound_fail(); return 0; }
		return job_start(BA2_KIND_PASSENGER, ba2_attacker_model_index(g_bodyguard.attacker_model), g_bodyguard.attacker_count);
	case BODYGUARD_PED_SENTRY: /* case 0xc: kind 2, count 1, slot 0 */
		return job_start(BA2_KIND_SENTRY, ba2_attacker_model_index(g_bodyguard.attacker_model), 1);
	default: return -1; /* VEHICLE_ATTACKERS, CLONE: inert */
	}
}

const char* bodyguard_attack2_blocker(int32_t arg)
{
	if (arg == BODYGUARD_PED_VEHICLE_ATTACKERS)
		return "vehicle creation: FUN_0019bc68 -> FUN_0015d11c (game fn 0x57a8970 with the 0x400-byte request 0x233b80), FUN_0015e9d9 ground probe and FUN_0015b90e heading are not ported; ol_model_spawn_* only spawns a ped 3 m ahead";
	if (arg == BODYGUARD_PED_CLONE)
		return "clone creation: FUN_0016a033 (FUN_0015cdff model of the player, snapshot natives 0x6baefa0/0x6bb2990, state machine FUN_0016b490) is not ported";
	return 0;
}

/* ---- pure transcription of the inert rows ---- */
void ba2_vehicle_plan(int heli, uint32_t press_counter, int menu_model, Ba2VehiclePlan* out)
{
	out->vehicle_hash = heli ? BA2_VEH_HELI : BA2_VEH_CAR;
	out->z_offset = heli ? BA2_HELI_Z : 0.0f;
	out->slot = (int)(press_counter % 3u) + 1;
	out->model = ba2_attacker_model_index(menu_model);
	out->crew = 2;
	out->kind = BA2_KIND_CREW;
}

void ba2_vehicle_anchor(const Ba2VehiclePlan* plan, float fwd_x, float fwd_y, const float pos[3], int ground_found,
                        float ground_z, float out[3])
{
	out[0] = fwd_x * BA2_VEH_DIST + pos[0];
	out[1] = fwd_y * BA2_VEH_DIST + pos[1];
	float z = pos[2] + BA2_VEH_DZ;
	if (ground_found) z = ground_z + BA2_GROUND_DZ;
	out[2] = z + plan->z_offset;
}

int ba2_crew_seat(int made) { return made - 1; } /* first ped drives (-1), then 0, 1.. (0x44713 area) */

void ba2_crew_place(FxEntity ped, FxEntity vehicle, int made, FxEntity player)
{
	int seat = ba2_crew_seat(made);
	warp(ped, vehicle, seat);
	ba2_attacker_setup(ped, player, seat != -1); /* case 6: FUN_0019eeaa(ped, player, seat != -1) */
}

unsigned ba2_clone_begin(int clone_as, const uint8_t filled_before[8], int job_started)
{
	if (clone_as == 1) return 0; /* Companion: FUN_0016a033(player, 1), no adoption */
	unsigned mask = 0;
	for (int i = 0; i < 8; ++i) mask |= (unsigned)(filled_before[i] == 0) << i;
	return job_started && clone_as == 2 ? mask + 1 : 0;
}

int ba2_clone_adopt(unsigned token, int job_done, const uint8_t filled_now[8], int out_slots[8])
{
	int n = 0;
	if (!token || !job_done) return 0;
	for (int i = 0; i < 8; ++i)
		if (((token - 1u) >> i & 1u) && filled_now[i]) out_slots[n++] = i;
	return n;
}

void bodyguard_attack2_reset(void)
{
	for (int i = 0; i < BA2_OWN_MAX; ++i) s_own[i].kind = 0;
	s_job.active = s_job.waiting = s_job.left = s_job.made = s_job.ticks = 0;
	s_job.seat = -2;
}
