/* Bodyguard Menu effects: real guards and attackers for pages 66..72.
 *
 * Evidence, per call (nothing here is guessed):
 *   tsv    = tools/game/native_handlers.tsv, line number given (runtime handler address)
 *   v0.6   = closed Leonida v0.6 menu, decompiled function (Ghidra address) and the vaddr of the call site.
 *            v0.6 passes IMAGE OFFSETS to its native trampoline; the handler here is offset + 0x400000.
 *   slots  = parity/v06/actions/shapes.json "args" for that handler (checked by tests/test_bodyguard_effects.py)
 *
 * Ped creation itself is not done here: the open menu already owns a ped creation state machine
 * (teleport_model.inc, model_tick). This module drives it one ped at a time through ol_model_spawn_request /
 * ol_model_spawn_take and only decorates and tracks the result.
 *
 * Not implemented (rows stay requests, see REPORT.md): clone of me, vehicle attackers,
 * pet, chauffeur, convoy, formations and the per-frame follow tasks. */
#include "bodyguard_effects.h"
#include "bodyguard_attack2.h"
#include "bodyguard_more.h"
#include "bodyguard_model_picker.h"
#include "tables.h"
#include "bodyguard_menu.h"
#include "spooner_more.h"

/* ---- natives with a name and parameters in the tsv ---- */
#define BG_N_IS_ENTITY_A_PED 0x6f5b4f0u            /* tsv:5453 (Entity p0) -> Any, 2 slots */
#define BG_N_DELETE_ENTITY 0x6f6ca10u              /* tsv:678 (Entity p0) -> void, 2 slots */
#define BG_N_SET_ENTITY_INVINCIBLE 0x6f63a70u      /* tsv:1553 (Entity p0, BOOL toggle), 3 slots */
#define BG_N_GET_ENTITY_FORWARD_VECTOR 0x6f67370u  /* tsv:4223 (Entity p0) -> Vector3, 2 slots */
#define BG_N_SET_PED_CONFIG_FLAG 0x703ee80u        /* tsv:1687 (Entity ped, int flagId, BOOL p2), 4 slots */

/* ---- hash-only natives: slot values copied from the v0.6 call sites named at each use ---- */
#define BG_N_PED_DELETE 0x7033b20u       /* tsv:167 _0x066C9A3A33F10EBF, 1 slot = pointer to a handle copy */
#define BG_N_SET_COORDS 0x6f753e0u       /* tsv:4210 _0xA3DF0FC3F6E71CA9, 8 slots */
#define BG_N_REL_GROUP 0x705db90u        /* tsv:3245 _0x7D62226D37F58B53, 3 slots (ped, group hash) */
#define BG_N_COMBAT_ATTR 0x6f2fda0u      /* tsv:6455 _0xF86A1FE660886B8C, 4 slots (ped, id, on) */
#define BG_N_6F2E990 0x6f2e990u          /* tsv:5213 _0xC94D0257389DD3F2, 3 slots (ped, int) */
#define BG_N_6F2E230 0x6f2e230u          /* tsv:2028 _0x4DC1B684C39F98B8, 3 slots (ped, int) */
#define BG_N_6F2F1E0 0x6f2f1e0u          /* tsv:2629 _0x65042FA8B2635EFF, 3 slots (ped, int) */
#define BG_N_703B740 0x703b740u          /* tsv:5864 _0xE2B62149851047A3, 3 slots (ped, int) */
#define BG_N_6F2CDD0 0x6f2cdd0u          /* tsv:4912 _0xBE1267E300BE4B4E, 4 slots (ped, int, int) */
#define BG_N_7064320 0x7064320u          /* tsv:3774 _0x9268240B607556B2, 3 slots (ped, BOOL) */
#define BG_N_GROUP_OF 0x703dc40u         /* tsv:1962 _0x4B18598A0E9D1ECC, 2 slots (ped) -> 2 result slots */
#define BG_N_GROUP_JOIN 0x7045990u       /* tsv:3970 _0x9A24CE4A60CB7F01, 4 slots (ped, group lo, group hi) */
#define BG_N_GROUP_LEAVE 0x7042f10u      /* tsv:117 _0x04EB943D128BFF80, 2 slots (ped) */
#define BG_N_SET_HEALTH7 0x6f5e690u      /* tsv:3019 _0x742054EA53D89812, 7 slots (entity, health, 0,0,0,0) */
#define BG_N_TASK_COMBAT 0x711bf30u      /* tsv:6447 _0xF8453B7B0E991B7B, 8 slots (ped, target, 0, 0, -1, 0) */
#define BG_N_PED_STATE 0x70406b0u        /* tsv:3192 _0x7B4746AD264EF619, 2 slots (ped) -> int, >= 5 = dead */
#define BG_N_REVIVE_PREP 0x7037670u      /* tsv:3030 _0x74639FCA8E43717C, 2 slots (ped) */
#define BG_N_PED_HEALTH_MAX 0x703c8e0u   /* tsv:654 _0x17CDB10CB8FF5BE9, 2 slots (ped) -> int */
#define BG_N_REVIVE_TASK 0x71293e0u      /* tsv:3006 _0x73B08EDD443F0130, 7 slots (ped, 0, 0, 1, 1, 0) */
#define BG_N_WEAPON_READY 0x71791b0u     /* tsv:3092 _0x770BD74372134FD0, 5 slots, ELF 0x2fe76 */
#define BG_N_WEAPON_GIVE 0x717ebc0u      /* tsv:4396 _0xAB6883F352096D4D, 8 slots, ELF 0x2feb5 */

/* ELF 0xfb9b0, used by 0x16a6a8.c and 0x12c0fe.c. */
static const uint32_t kGuardWeapons[] = {0, 0x362c337e, 0x78f78bad, 0xf238661c, 0x298d4e30, 0x5dd5e66d, 0xd1882243};
static uint32_t guard_weapon(void)
{
	unsigned index = (unsigned)g_bodyguard.weapon;
	return index < sizeof kGuardWeapons / sizeof *kGuardWeapons ? kGuardWeapons[index] : 0;
}

/* Relationship group hashes, v0.6 immediates: FUN_0016a9f5 vaddr 0x6aa39 and FUN_0019eeaa vaddr 0x9eed7. */
#define BG_GROUP_GUARD 0xa448ef1cu
#define BG_GROUP_ATTACKER 0x4bad542cu

/* kModels[] indices. The hashes are v0.6 constants; the index is where that hash sits in this port's kModels
 * (tests/test_bodyguard_effects.py checks every pair against tables/decoded.c).
 *   v0.6 DAT_001fbae0[1] 0x4c526f3bba2d8444 's_m_x_privatesecuritybodyguard_00' -> 768
 *   v0.6 DAT_001fbae0[3] 0xe30935864a8fdb5a 's_m_x_aa_armoredswat_00'           -> 652
 *   v0.6 DAT_001fbae0[5] 0x052c28dd4e645be0 'g_m_m_coa_cartel_00'               -> 835
 *   v0.6 FUN_0013e60e group 8 case 0x1f: 0x1cfe14f55d98ce23 (attack dog)        -> 419 */
#define BG_MODEL_SECURITY 768
#define BG_MODEL_SWAT 652
#define BG_MODEL_CARTEL 835
#define BG_MODEL_DOG 419
#define BG_MODEL_COUNT 1664

#define BG_SLOTS (BODYGUARD_ROSTER_MAX + BODYGUARD_SPAWNED_MAX)
#define BG_DELETE_WAIT 10  /* ticks between two delete stages on the same ped */
#define BG_STALL_MAX 600   /* ticks a job may wait for the model state machine to become free */

enum { BG_KIND_NONE, BG_KIND_GUARD, BG_KIND_ATTACKER };
enum { BG_DEL_NONE, BG_DEL_PED, BG_DEL_ENTITY, BG_DEL_DIRECT };

typedef struct BgSlot {
	FxEntity e;
	uint8_t kind; /* BG_KIND_NONE = free */
	uint8_t del;  /* delete stage */
	uint16_t wait;
	uint32_t weapon;
	uint16_t weapon_ticks;
} BgSlot;

typedef struct BgJob {
	int32_t left;    /* peds still to request */
	int32_t made, kind, model, ticks;
	int32_t waiting; /* one ped is being created by model_tick */
	int32_t cancel;  /* a delete row ran while that ped was in flight */
	uint32_t weapon; /* preset captured for the guard spawn job */
} BgJob;

int32_t g_bodyguardModel = BG_MODEL_SECURITY;

static BgSlot s_slot[BG_SLOTS];
static BgJob s_job;
static int32_t s_prevInvincible, s_prevFollow;
static uint32_t s_cursor;
static uint64_t s_posted; /* pad/MCP producer -> script tick; single slot, newest wins */
/* The delete native wants a POINTER to a handle and clears it; keep the copy out of the roster. */
static uint64_t s_deleteCopy[2];

/* ------------------------------------------------------------------ small call helpers */

static void ped_int(uintptr_t handler, FxEntity e, uint64_t value)
{
	uint64_t a[3] = {e.slot[0], e.slot[1], value};
	fx_native(handler, a, 3, 0);
}

static void ped_int2(uintptr_t handler, FxEntity e, uint64_t first, uint64_t second)
{
	uint64_t a[4] = {e.slot[0], e.slot[1], first, second};
	fx_native(handler, a, 4, 0);
}

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

/* Liveness: IS_ENTITY_A_PED (tsv:5453) is 0 as soon as the handle no longer resolves to a ped. */
static int alive(FxEntity e)
{
	uint64_t a[2] = {e.slot[0], e.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	if (!fx_valid(e)) return 0;
	fx_native(BG_N_IS_ENTITY_A_PED, a, 2, out);
	return (int)(out[0] & 1);
}

static int count_kind(int kind)
{
	int n = 0;
	for (int i = 0; i < BG_SLOTS; ++i)
		if (s_slot[i].kind == kind) ++n;
	return n;
}

static int capacity(int kind)
{
	return kind == BG_KIND_GUARD ? BODYGUARD_ROSTER_MAX : BODYGUARD_SPAWNED_MAX;
}

static void drop(BgSlot* s)
{
	s->e.slot[0] = s->e.slot[1] = 0;
	s->kind = BG_KIND_NONE;
	s->del = BG_DEL_NONE;
	s->wait = 0;
	s->weapon = s->weapon_ticks = 0;
}

static BgSlot* add(FxEntity e, int kind)
{
	if (count_kind(kind) >= capacity(kind)) return 0;
	for (int i = 0; i < BG_SLOTS; ++i) {
		if (s_slot[i].kind != BG_KIND_NONE) continue;
		s_slot[i].e = e;
		s_slot[i].kind = (uint8_t)kind;
		s_slot[i].del = BG_DEL_NONE;
		s_slot[i].wait = 0;
		return &s_slot[i];
	}
	return 0;
}

/* ------------------------------------------------------------------ what v0.6 does to a new ped */

/* "Follow me" as far as v0.6 proves it: group membership.
 * Guard setup (FUN_0016a6a8, vaddr 0x6a724..0x6a77a):
 *   if (follow && (*0x2cd14d0)() != 0) { g = native 0x6c3dc40(player) [2 slots, result lo/hi];
 *                                        native 0x6c45990(guard, g.lo, g.hi) [4 slots]; }
 * Toggle edge (FUN_0012c0fe, vaddr 0x2fd15..0x2fdc5): the same two calls when the toggle went on and the
 * gate holds, otherwise native 0x6c42f10(guard) [2 slots].
 * The per-frame follow tasks of v0.6 (formation slots, 0x6d3c070 / 0x6d219a0) are not ported. */
static int group_join(FxEntity guard, FxEntity player)
{
	if (!ol_bodyguard_group_ready()) return 0;
	uint64_t p[2] = {player.slot[0], player.slot[1]};
	uint64_t group[4] = {0, 0, 0, 0};
	fx_native(BG_N_GROUP_OF, p, 2, group);
	ped_int2(BG_N_GROUP_JOIN, guard, group[0], group[1]);
	return 1;
}

static void follow_edge(FxEntity guard, FxEntity player, int follow)
{
	if (follow && group_join(guard, player)) return;
	uint64_t g[2] = {guard.slot[0], guard.slot[1]};
	fx_native(BG_N_GROUP_LEAVE, g, 2, 0);
}

/* v0.6 guard spawn position (FUN_0012c0fe, Ghidra lines around LAB_0012e1d3, table DAT_001fbb20):
 *   pos = right * off[n % 8].x + forward * off[n % 8].y + player position, z = player z
 * v0.6 reads right/forward from the ped matrix (+0x40 / +0x50) and creates the ped there. Here the ped
 * already exists (model_tick put it 3 m ahead), so it is MOVED: forward comes from
 * GET_ENTITY_FORWARD_VECTOR (tsv:4223) and right = (forward.y, -forward.x). This step is composed from
 * proven calls, it is not a copy of a v0.6 call site.
 * The move itself is the native the open menu already uses for peds (runtime.c create_ped_at, v0.6 vaddr
 * 0x5e809..0x5e851): 8 slots = entity, x|y, z|0, heading, 0, 0, 0 with 1.0e9f as "keep heading". */
static void place_guard(FxEntity guard, FxEntity player, int index)
{
	static const float kOffset[8][2] = {{1.5f, 0.0f},  {-1.5f, 0.0f}, {0.0f, -1.5f}, {1.5f, -1.5f},
	                                    {-1.5f, -1.5f}, {0.0f, -3.0f}, {3.0f, 0.0f},  {-3.0f, 0.0f}};
	FxVec3 pos;
	uint64_t p[2] = {player.slot[0], player.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	if (!fx_coords(player, &pos)) return;
	fx_native(BG_N_GET_ENTITY_FORWARD_VECTOR, p, 2, out);
	FxVec3 forward = fx_vec3(out);
	/* no usable heading (zero, straight up, or not a unit vector): leave the ped where model_tick put it */
	float length2 = forward.x * forward.x + forward.y * forward.y;
	if (!(length2 >= 0.25f && length2 <= 1.5f)) return;
	float ox = kOffset[index & 7][0], oy = kOffset[index & 7][1];
	float x = pos.x + forward.y * ox + forward.x * oy;
	float y = pos.y - forward.x * ox + forward.y * oy;
	uint64_t a[8] = {guard.slot[0], guard.slot[1], fx_xy(x, y), fx_float(pos.z), fx_float(1.0e9f), 0, 0, 0};
	fx_native(BG_N_SET_COORDS, a, 8, 0);
}

/* v0.6 FUN_0016a6a8(slot, &player, 1) (vaddr 0x6a6a8..0x6a8e9) with FUN_0016a9f5 (vaddr 0x6a9f5) inlined, in
 * call order. The weapon step at its end (FUN_00169fb9) patches game memory and is not ported. */
static void setup_guard(FxEntity guard, FxEntity player)
{
	static const uint8_t kFriendly[3] = {138, 143, 154};                      /* v0.6 DAT_001fce40 */
	static const uint8_t kCombat[9] = {6, 7, 16, 17, 23, 36, 43, 102, 141};   /* v0.6 DAT_001fb9cc */
	static const uint16_t kFlags[2] = {222, 69};                              /* v0.6 DAT_001d3980 */
	ped_int(BG_N_SET_ENTITY_INVINCIBLE, guard, g_bodyguard.invincible != 0);  /* 0x6a70c */
	ped_int(BG_N_REL_GROUP, guard, BG_GROUP_GUARD);                           /* 0x6aa34 */
	for (int i = 0; i < 3; ++i) ped_int2(BG_N_COMBAT_ATTR, guard, kFriendly[i], 1); /* 0x6aa5f */
	if (g_bodyguard.follow) group_join(guard, player);                        /* 0x6a724 */
	for (int i = 0; i < 9; ++i) ped_int2(BG_N_COMBAT_ATTR, guard, kCombat[i], 1); /* 0x6a7a6 */
	ped_int2(BG_N_COMBAT_ATTR, guard, 8, 0);                                  /* 0x6a7e8 */
	ped_int(BG_N_6F2E990, guard, 2);                                          /* 0x6a80b */
	ped_int(BG_N_6F2E230, guard, 1);                                          /* 0x6a825 */
	ped_int(BG_N_6F2F1E0, guard, 2);                                          /* 0x6a842 */
	ped_int(BG_N_703B740, guard, 0x3c);                                       /* 0x6a862 */
	ped_int2(BG_N_6F2CDD0, guard, 8, 0);                                      /* 0x6a889 */
	ped_int(BG_N_7064320, guard, 1);                                          /* 0x6a8a6 */
	for (int i = 0; i < 2; ++i) ped_int2(BG_N_SET_PED_CONFIG_FLAG, guard, kFlags[i], 1); /* 0x6a8d5 */
}

/* v0.6 FUN_0019eeaa(ped, &player, 1) (vaddr 0x9eeaa..0x9efcc), the "kind 1" branch after a spawn in
 * FUN_0013e60e (switchD_00144735_caseD_1). The last call is FUN_0019b2c9(0x6d1bf30, ped, "P\0\0M\0", 8,
 * &player): 'P' = the player's two slots, 'M' = -1, so 8 slots = ped, player, 0, 0, -1, 0. v0.6 only issues
 * it when FUN_00161d96() reports room in the task pool. */
static void setup_attacker(FxEntity ped, FxEntity player)
{
	static const uint8_t kCombat[8] = {6, 7, 16, 17, 23, 36, 43, 102}; /* v0.6 DAT_001d4e80 */
	static const uint8_t kFriendly[3] = {138, 143, 154};               /* v0.6 DAT_001fce40 */
	ped_int(BG_N_REL_GROUP, ped, BG_GROUP_ATTACKER);                   /* 0x9eed2 */
	for (int i = 0; i < 8; ++i) ped_int2(BG_N_COMBAT_ATTR, ped, kCombat[i], 1);   /* 0x9ef05 */
	for (int i = 0; i < 3; ++i) ped_int2(BG_N_COMBAT_ATTR, ped, kFriendly[i], 0); /* 0x9ef39 */
	ped_int(BG_N_6F2E990, ped, 2);                                     /* 0x9ef55 */
	ped_int(BG_N_703B740, ped, 0x28);                                  /* 0x9ef6f */
	ped_int(BG_N_7064320, ped, 1);                                     /* 0x9ef89 */
	if (ol_bodyguard_task_room()) {
		uint64_t a[8] = {ped.slot[0], ped.slot[1], player.slot[0], player.slot[1], 0, 0, ~UINT64_C(0), 0};
		fx_native(BG_N_TASK_COMBAT, a, 8, 0);                          /* 0x9efb6 */
	}
}

/* ------------------------------------------------------------------ roster actions */

/* Deleting a tracked ped, mildest call first. A later stage only runs when the ped still exists
 * BG_DELETE_WAIT ticks after the previous one (IS_ENTITY_A_PED). Only roster handles reach any stage.
 *   1. the open menu's own ped_delete path (runtime.c ped_delete): a 1-slot native that takes a POINTER to
 *      a copy of the handle (v0.6 uses the same native the same way at vaddr 0x5d2bc).
 *   2. DELETE_ENTITY (tsv:678).
 *      Both handlers (0x7033b20, 0x6f6ca10) only remove an entity that the calling script owns, so on a ped
 *      made by model_tick they may do nothing. That is why there is a third stage:
 *   3. ol_bodyguard_ped_remove: what v0.6 "Delete all bodyguards" and "Delete attackers" themselves do
 *      (FUN_0012c0fe / FUN_0019b039 -> FUN_0016a2e7 -> FUN_0015e85c, vaddr 0x5e85c): the game's entity
 *      removal on the ped object, no native involved. */
static void delete_begin(BgSlot* s)
{
	if (s->kind == BG_KIND_NONE || s->del != BG_DEL_NONE) return;
	s_deleteCopy[0] = s->e.slot[0];
	s_deleteCopy[1] = s->e.slot[1];
	uint64_t a[1] = {(uint64_t)(uintptr_t)s_deleteCopy};
	fx_native(BG_N_PED_DELETE, a, 1, 0);
	s->weapon = 0;
	s->del = BG_DEL_PED;
	s->wait = BG_DELETE_WAIT;
}

static int roster_target(BgSlot* s, FxEntity player)
{
	if (same(s->e, player) || !alive(s->e)) {
		drop(s);
		return 0;
	}
	return 1;
}

static int give_guards(void)
{
	uint32_t weapon = guard_weapon();
	FxEntity player;
	if (!weapon || !fx_player(&player)) return 0;
	int queued = 0;
	for (int i = 0; i < BG_SLOTS; ++i) {
		BgSlot* s = &s_slot[i];
		if (s->kind != BG_KIND_GUARD || s->del != BG_DEL_NONE || !roster_target(s, player)) continue;
		s->weapon = weapon;
		s->weapon_ticks = 0;
		++queued;
	}
	return queued;
}

/* ELF 0x2fe12..0x2feba: 0x10 job state, 0x20 weapon hash, poll every 15
 * ticks, then give exactly once. Slots 3..6 come from .rodata 0xd3cc0.
 * Bound retries so a ped without a usable inventory doesn't poll indefinitely. */
static void equipment_tick(void)
{
	FxEntity player = {{0, 0}};
	int checked = 0;
	for (int i = 0; i < BG_SLOTS; ++i) {
		BgSlot* s = &s_slot[i];
		if (!s->weapon || s->kind != BG_KIND_GUARD || s->del != BG_DEL_NONE) continue;
		if (s->weapon_ticks >= BG_STALL_MAX) { s->weapon = 0; fx_sound_fail(); continue; }
		if (s->weapon_ticks++ % 15) continue;
		if (!checked) { fx_player(&player); checked = 1; }
		if (!roster_target(s, player)) continue;
		uint64_t args[8] = {s->e.slot[0], s->e.slot[1], s->weapon, 0, 0, 0, 0, 0};
		uint64_t out[4] = {0};
		fx_native(BG_N_WEAPON_READY, args, 5, out);
		if (!(out[0] & 1u)) continue;
		args[3] = args[6] = 1;
		fx_native(BG_N_WEAPON_GIVE, args, 8, 0);
		s->weapon = 0;
	}
}

static void delete_kind(int kind)
{
	FxEntity player = {{0, 0}};
	fx_player(&player);
	for (int i = 0; i < BG_SLOTS; ++i)
		if (s_slot[i].kind == kind && s_slot[i].del == BG_DEL_NONE && roster_target(&s_slot[i], player))
			delete_begin(&s_slot[i]);
	if (s_job.kind == kind && (s_job.left > 0 || s_job.waiting)) {
		s_job.left = 0;
		s_job.cancel = s_job.waiting; /* the ped in flight is deleted on arrival */
	}
}

/* v0.6 "Revive dead ped next to me" (FUN_0012c0fe uVar49 == 0xb, vaddr 0x2d137..0x2d277), natives in call order:
 *   state = native 0x6c406b0(ped) [2 slots]; refuse when state < 5 or FUN_00161d96() == 0
 *   native 0x6c37670(ped) [2 slots]
 *   h = native 0x6c3c8e0(ped) [2 slots]; if (h <= 0) h = 200
 *   native 0x6b5e690(ped, h, 0, 0, 0, 0) [7 slots]
 *   native 0x6d293e0(ped, 0, 0, 1, 1, 0) [7 slots; slots 2..5 are the constant at v0.6 0xd3b40]
 *     shapes.json says 3 for this handler because its slot count stops at the first gap. The handler at
 *     0x71293e0 reads slots 0, 1, 2, 4, 5 and 6 ([rax+0x10], +0x20, +0x28, +0x30), so the v0.6 count of 7
 *     is the right one and a 3-slot call would read past the argument array.
 * v0.6 picks the nearest dead HUMAN within 10 m from its own pool walk (model type field, flags). Here the
 * candidates are fx_nearby_peds(10 m), nearest first, and "dead" is the same state native: animals are not
 * filtered out. */
static int revive_nearest(void)
{
	FxEntity near[16];
	int n = fx_nearby_peds(10.0f, near, 16);
	for (int i = 0; i < n; ++i) {
		uint64_t ped[2] = {near[i].slot[0], near[i].slot[1]};
		uint64_t out[4] = {0, 0, 0, 0};
		fx_native(BG_N_PED_STATE, ped, 2, out);
		if ((int32_t)out[0] < 5) continue;
		if (!ol_bodyguard_task_room()) return 0;
		fx_native(BG_N_REVIVE_PREP, ped, 2, 0);
		out[0] = 0;
		fx_native(BG_N_PED_HEALTH_MAX, ped, 2, out);
		int32_t health = (int32_t)out[0] > 0 ? (int32_t)out[0] : 200;
		uint64_t set[7] = {ped[0], ped[1], (uint64_t)(int64_t)health, 0, 0, 0, 0};
		fx_native(BG_N_SET_HEALTH7, set, 7, 0);
		uint64_t task[7] = {ped[0], ped[1], 0, 0, 1, 1, 0};
		fx_native(BG_N_REVIVE_TASK, task, 7, 0);
		return 1;
	}
	return 0;
}

/* v0.6 "Kill all bodyguards" (FUN_0012c0fe local_10c == 9, vaddr 0x2e078..0x2e106), per guard:
 *   SET_ENTITY_INVINCIBLE(guard, 0) [3 slots]; native 0x6b5e690(guard, 0, 0, 0, 0, 0) [7 slots].
 * The same native with a positive third slot is what v0.6 uses to restore health (vaddr 0x2d1f4). */
static void kill_guards(void)
{
	FxEntity player = {{0, 0}};
	fx_player(&player);
	for (int i = 0; i < BG_SLOTS; ++i) {
		BgSlot* s = &s_slot[i];
		if (s->kind != BG_KIND_GUARD || s->del != BG_DEL_NONE || !roster_target(s, player)) continue;
		ped_int(BG_N_SET_ENTITY_INVINCIBLE, s->e, 0);
		uint64_t a[7] = {s->e.slot[0], s->e.slot[1], 0, 0, 0, 0, 0};
		fx_native(BG_N_SET_HEALTH7, a, 7, 0);
	}
}

static int job_start(int kind, int model, int count)
{
	int room = capacity(kind) - count_kind(kind);
	if (s_job.left > 0 || s_job.waiting || ba2_busy()) return 0; /* one job at a time: model_tick creates one ped at a time */
	if (model < 0 || model >= BG_MODEL_COUNT || room <= 0 || count <= 0) return 0;
	s_job.left = count < room ? count : room;
	s_job.made = 0;
	s_job.kind = kind;
	s_job.model = model;
	s_job.ticks = 0;
	s_job.cancel = 0;
	return 1;
}

/* v0.6 "Spawn attackers" model (FUN_0013e60e group 8 case 1): DAT_00284278 0 -> DAT_001fbae0[5],
 * 1 -> [3], anything else -> [1]. The v0.6 list is Cartel / Armored SWAT / Security. */
static int attacker_model(void)
{
	if (g_bodyguard.attacker_model == 0) return BG_MODEL_CARTEL;
	return g_bodyguard.attacker_model == 1 ? BG_MODEL_SWAT : BG_MODEL_SECURITY;
}

static int clamp(int value, int low, int high)
{
	return value < low ? low : value > high ? high : value;
}

static int chauffeur_supported(uint8_t action, int32_t arg)
{
	return SPOONER_MORE_PED_CAPABLE && action == BODYGUARD_ACTION_EXTRA &&
	       (arg == BODYGUARD_PED_CHAUFFEUR || arg == BODYGUARD_PED_DISMISS_CHAUFFEUR);
}

int bodyguard_effects_supported(uint8_t action, int32_t arg)
{
	if (chauffeur_supported(action, arg)) return 1;
	if (action == BODYGUARD_ACTION_PEDS)
		return arg == BODYGUARD_PEDS_SPAWN || arg == BODYGUARD_PEDS_DELETE || arg == BODYGUARD_PEDS_KILL ||
		       arg == BODYGUARD_PEDS_REVIVE || arg == BODYGUARD_PEDS_GIVE_WEAPON;
	if (action == BODYGUARD_ACTION_EXTRA)
		return arg == BODYGUARD_PED_PASSENGERS || arg == BODYGUARD_PED_SENTRY ||
		       arg == BODYGUARD_PED_SPAWN_ATTACKERS || arg == BODYGUARD_PED_DELETE_ATTACKERS ||
		       arg == BODYGUARD_PED_DELETE_SPAWNED || arg == BODYGUARD_PED_ATTACK_DOGS;
	return 0;
}

static int supported_at(int32_t page, uint8_t action, int32_t arg)
{
	if (!bodyguard_effects_supported(action, arg)) return 0;
	if (chauffeur_supported(action, arg)) return page == BODYGUARD_OTHER_PEDS_PAGE;
	if (action == BODYGUARD_ACTION_PEDS) return page == BODYGUARD_MENU_PAGE;
	return page == (arg == BODYGUARD_PED_DELETE_SPAWNED ? BODYGUARD_OTHER_PEDS_PAGE : BODYGUARD_ATTACKERS_PAGE);
}

int bodyguard_effects_post(int32_t page, uint8_t action, int32_t arg)
{
	if (!supported_at(page, action, arg)) return 0;
	uint64_t word = ((uint64_t)page << 40) | ((uint64_t)action << 32) | (uint32_t)arg;
	__atomic_store_n(&s_posted, word, __ATOMIC_RELEASE);
	return 1;
}

int bodyguard_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	if (!supported_at(page, action, arg)) return 0;
	int ok = 1;
	if (arg >= BMP_ARG_BASE) { /* gekozen uit de Model Changer-lijst: alleen de spawn-index zetten */
		int n = arg - BMP_ARG_BASE;
		if (n < 0 || n >= (int)(sizeof kModels / sizeof kModels[0])) return 0;
		g_bodyguardModel = n;
		fx_sound_ok();
		return 1;
	}
	if (action == BODYGUARD_ACTION_PEDS) {
		switch (arg) {
		case BODYGUARD_PEDS_SPAWN: /* v0.6 FUN_0016a033(&player, 1, Count): one model, Count peds */
			ok = job_start(BG_KIND_GUARD, g_bodyguardModel, clamp(g_bodyguard.count, 1, 10));
			if (!ok) fx_sound_fail(); /* the per-ped sounds of a running job come from model_tick */
			else s_job.weapon = guard_weapon();
			return ok;
		case BODYGUARD_PEDS_GIVE_WEAPON:
			if (!give_guards()) { fx_sound_fail(); return 0; }
			break;
		case BODYGUARD_PEDS_DELETE: delete_kind(BG_KIND_GUARD); break;
		case BODYGUARD_PEDS_REVIVE:
			if (!revive_nearest()) {
				fx_sound_fail();
				return 0;
			}
			break;
		default: kill_guards(); break;
		}
	} else {
		switch (arg) {
#if SPOONER_MORE_PED_CAPABLE
		case BODYGUARD_PED_CHAUFFEUR:
			ok = !bodyguard_effects_busy() && !ba2_busy() && !bodyguard_more_busy() &&
			     spooner_more_chauffeur(g_bodyguard.chauffeur) == SPOONER_MORE_OK;
			if (!ok) fx_sound_fail();
			return ok;
		case BODYGUARD_PED_DISMISS_CHAUFFEUR:
			return spooner_more_chauffeur_dismiss();
#endif
		case BODYGUARD_PED_SPAWN_ATTACKERS: /* v0.6 group 8 case 1: FUN_0019bb8a(model, Count, kind 1, 0) */
			ok = job_start(BG_KIND_ATTACKER, attacker_model(), clamp(g_bodyguard.attacker_count, 1, 20));
			if (!ok) fx_sound_fail();
			return ok;
		case BODYGUARD_PED_ATTACK_DOGS: /* v0.6 group 8 case 0x1f: the same spawn with the dog model */
			ok = job_start(BG_KIND_ATTACKER, BG_MODEL_DOG, clamp(g_bodyguard.attacker_count, 1, 20));
			if (!ok) fx_sound_fail();
			return ok;
		/* v0.6 case 2 sweeps spawn kinds 1 and 6 (mask 0x42), case 9 every spawn kind (mask 0x7e). This
		 * module only creates kind 1 (attackers and dogs), so both rows clear the same list; neither
		 * touches the bodyguards, exactly as in v0.6. */
		case BODYGUARD_PED_PASSENGERS: /* v0.6 group 8 case 0xb: warp the peds into free seats */
		case BODYGUARD_PED_SENTRY:     /* v0.6 group 8 case 0xc: guard group plus a 60 m sentry task */
			ok = !bodyguard_effects_busy() && bodyguard_attack2_action(arg) > 0;
			if (!ok) fx_sound_fail();
			return ok;
		case BODYGUARD_PED_VEHICLE_ATTACKERS: /* inert: the vehicle creator is not in this port */
		case BODYGUARD_PED_CLONE:
			fx_sound_fail();
			return 0;
		default:
			delete_kind(BG_KIND_ATTACKER);
			if (arg == BODYGUARD_PED_DELETE_SPAWNED)
				bodyguard_attack2_delete((1u << BA2_KIND_PASSENGER) | (1u << BA2_KIND_SENTRY));
			bodyguard_more_delete_spawned(); /* v0.6 mask 0x28/0x7e: pets (kind 3) and chauffeur (kind 5) */
			break;
		}
	}
	fx_sound_ok();
	return ok;
}

/* ------------------------------------------------------------------ tick */

static int spawn_busy_internal(void) { return s_job.left > 0 || s_job.waiting; }

static void job_tick(void)
{
	if (s_job.left <= 0 && !s_job.waiting) return;
	if (!s_job.waiting) {
		if (count_kind(s_job.kind) >= capacity(s_job.kind)) {
			s_job.left = 0;
			return;
		}
		int accepted = ol_model_spawn_request(s_job.model);
		if (accepted > 0) {
			s_job.waiting = 1;
			s_job.ticks = 0;
		} else if (accepted < 0 || ++s_job.ticks > BG_STALL_MAX) {
			s_job.left = 0; /* refused (see the hook) or the model state machine never became free */
			fx_sound_fail();
		}
		return;
	}
	FxEntity ped = {{0, 0}};
	int state = ol_model_spawn_take(&ped);
	/* Keep ownership until the loader returns a terminal result, even after Delete. */
	if (!state) return;
	int cancelled = s_job.cancel;
	s_job.waiting = 0;
	s_job.cancel = 0;
	s_job.ticks = 0;
	FxEntity player = {{0, 0}};
	int has_player = fx_player(&player);
	/* Never adopt the player or a handle that no longer resolves to a ped. */
	if (state < 0 || (has_player && same(ped, player)) || !alive(ped)) {
		s_job.left = 0;
		return;
	}
	BgSlot* slot = add(ped, s_job.kind);
	if (!slot) {
		/* cannot be tracked: do not leave an untracked ped behind */
		s_deleteCopy[0] = ped.slot[0];
		s_deleteCopy[1] = ped.slot[1];
		uint64_t a[1] = {(uint64_t)(uintptr_t)s_deleteCopy};
		fx_native(BG_N_PED_DELETE, a, 1, 0);
		s_job.left = 0;
		return;
	}
	if (cancelled) {
		delete_begin(slot);
		return;
	}
	if (has_player) {
		if (s_job.kind == BG_KIND_GUARD) {
			place_guard(ped, player, s_job.made);
			setup_guard(ped, player);
			slot->weapon = s_job.weapon;
		} else {
			/* v0.6 0x4469a..0x446e6: the weapon grant runs after the creation, before the task setup. */
			(void)bodyguard_attack2_equip(ped, BA2_KIND_ATTACKER);
			setup_attacker(ped, player);
		}
	}
	++s_job.made;
	--s_job.left;
}

static void toggles_tick(void)
{
	int invincible = g_bodyguard.invincible != 0, follow = g_bodyguard.follow != 0;
	if (invincible == s_prevInvincible && follow == s_prevFollow) return;
	FxEntity player = {{0, 0}};
	int has_player = fx_player(&player);
	if (invincible != s_prevInvincible) {
		/* v0.6 FUN_0012c0fe vaddr 0x2fdf0: SET_ENTITY_INVINCIBLE(guard, toggle) on the toggle edge */
		s_prevInvincible = invincible;
		for (int i = 0; i < BG_SLOTS; ++i)
			if (s_slot[i].kind == BG_KIND_GUARD && s_slot[i].del == BG_DEL_NONE && roster_target(&s_slot[i], player))
				ped_int(BG_N_SET_ENTITY_INVINCIBLE, s_slot[i].e, (uint64_t)invincible);
	}
	if (follow != s_prevFollow && (!follow || has_player)) {
		s_prevFollow = follow;
		for (int i = 0; i < BG_SLOTS; ++i)
			if (s_slot[i].kind == BG_KIND_GUARD && s_slot[i].del == BG_DEL_NONE && roster_target(&s_slot[i], player))
				follow_edge(s_slot[i].e, player, follow);
	}
}

/* Roster upkeep. One entry per tick is checked for liveness and dropped when the ped is gone. Entries
 * with a delete in progress count down; when the ped is still there the next stage runs. */
static void upkeep_tick(void)
{
	BgSlot* probe = &s_slot[s_cursor++ % BG_SLOTS];
	if (probe->kind != BG_KIND_NONE && probe->del == BG_DEL_NONE && !alive(probe->e)) drop(probe);
	FxEntity player = {{0, 0}};
	int checked_player = 0;
	for (int i = 0; i < BG_SLOTS; ++i) {
		BgSlot* s = &s_slot[i];
		if (s->kind == BG_KIND_NONE || s->del == BG_DEL_NONE) continue;
		if (s->wait) {
			--s->wait;
			continue;
		}
		if (!checked_player) { fx_player(&player); checked_player = 1; }
		if (!roster_target(s, player)) continue;
		s->wait = BG_DELETE_WAIT;
		if (s->del == BG_DEL_PED) {
			uint64_t a[2] = {s->e.slot[0], s->e.slot[1]};
			fx_native(BG_N_DELETE_ENTITY, a, 2, 0);
			s->del = BG_DEL_ENTITY;
		} else if (s->del == BG_DEL_ENTITY) {
			ol_bodyguard_ped_remove(s->e);
			s->del = BG_DEL_DIRECT;
		} else {
			s->del = BG_DEL_NONE; /* every stage failed: keep the handle so the row can be used again */
			s->wait = 0;
		}
	}
}

void bodyguard_effects_tick(void)
{
	uint64_t word = __atomic_exchange_n(&s_posted, 0, __ATOMIC_ACQ_REL);
	if (word) bodyguard_effects_action((int32_t)(word >> 40), (uint8_t)(word >> 32), (int32_t)word);
#if SPOONER_MORE_PED_CAPABLE
	if (spooner_more_chauffeur_tick() < 0) fx_sound_fail();
#endif
	toggles_tick();
	job_tick();
	/* Hetzelfde loader-slot als job_tick, dus nooit tegelijk: alleen als de effectenjob vrij is. */
	if (!spawn_busy_internal()) bodyguard_attack2_tick();
	upkeep_tick();
	equipment_tick();
}

int bodyguard_effects_guards(void)
{
	return count_kind(BG_KIND_GUARD);
}

/* Handles of the live guards in roster order. bodyguard_more.c needs them to grant a typed weapon,
 * which used to be impossible because only a count was exported. Returns how many were written. */
int bodyguard_effects_guard_list(FxEntity* out, int max)
{
	if (!out || max <= 0) return 0;
	int n = 0;
	for (int i = 0; i < BG_SLOTS && n < max; i++) {
		BgSlot* s = &s_slot[i];
		if (s->kind == BG_KIND_GUARD && s->del == BG_DEL_NONE) out[n++] = s->e;
	}
	return n;
}

int bodyguard_effects_spawned(void)
{
	return count_kind(BG_KIND_ATTACKER);
}

int bodyguard_effects_busy(void)
{
	return s_job.left > 0 || s_job.waiting;
}

void bodyguard_effects_reset(void)
{
	for (int i = 0; i < BG_SLOTS; ++i) drop(&s_slot[i]);
	s_job.left = s_job.made = s_job.kind = s_job.model = s_job.waiting = s_job.ticks = s_job.cancel = 0;
	s_prevInvincible = g_bodyguard.invincible != 0;
	s_prevFollow = g_bodyguard.follow != 0;
	__atomic_store_n(&s_posted, 0, __ATOMIC_RELAXED);
	s_cursor = 0;
}
