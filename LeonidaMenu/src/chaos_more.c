/* Fun > Chaos & zombies, the rows fun_storm.c / fun_ped_effects.c / fun_extra.c leave open. See chaos_more.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF (leonida06-menu.elf, vaddr = Ghidra - 0x100000). The native
 * dispatcher is menu 0x5b9cf (edi = image offset, rsi = args, edx = slots, rcx = out) and adds 0x400000 itself, so
 * every handler below is "image offset + 0x400000" (tools/game/native_handlers.tsv convention). Raw game functions and
 * data addresses carry no bias and are tagged "site .text" so tools/v06_port.py --verify leaves them alone.
 *
 * Chaos scheduler (menu .text 0x310e0..0x31228; Ghidra 0x130dca.c:301-340)
 *   toggle 0x154580 (g_funChaosMode), seconds 0x119358 (g_funChaosEvery), timer 0x154570, owned slot 0x154568,
 *   weather flag 0x154574. Off: *owned = 0, a weather event puts the menu weather word 0x13f304 back to 1, timer = 0.
 *   Due when timer == 0 or frame - timer >= 0; interval = every * 30 frames (150 when every <= 4); rng(11) picks an
 *   event of the 11-row table at .data 0xbd540 {ptr, value, name} (stride 0x18); 10 = weather change, rng(14) picks
 *   a hash of the 0xbd658 table (stride 0x10). A row whose word is already non-zero is skipped (nothing owned).
 *   Tables, verified word by word against the ELF in test_chaos_more.py:
 *     0 Super jump 0x14ea2c=1   1 Slow motion 0x14ea68=2   2 Super run 0x14ea24=1   3 Invisible 0x1510d4=1
 *     4 Rainbow car 0x154578=1  5 Riot 0x153640=1          6 Purge 0x153640=3       7 Lightning storm 0x153648=1
 *     8 Explosive bullets 0x15457c=1   9 Blackout 0x154560=1   10 Weather change
 *
 * Ped chaos (word 0x153640 = g_funPedChaos, applied word 0x153638, list count 0x15364c, list 0x153650 stride 0x20)
 *   0x12c3c  word != applied: restore every listed ped (0x12ca4 SET_PED_RELATIONSHIP_GROUP_HASH 3 slots {ped,group};
 *            0x12cd0 0x6d293e0 7 slots {ped, 0, 0, 1, 1, 0}), count = 0, applied = word.
 *   0x12fa1..0x12fca  pass when word != 0, frame % 30 == 0 and count <= 47 (arg 1 forces it, not ported)
 *   0x131b7..0x133aa  per candidate ped (FUN_0016c24c, as fun_storm.c) within 60 m (3600.0 @0xd3a78) of the player,
 *            budget 8 per pass, ped pool headroom FUN_00161d96, not already listed, group != 0x6f0783f5 (0x1323b):
 *            list it, group = 0xe3410bc9 (Riot) / 0x4bad542c (Aggressive) / Purge alternates 0xe3410bc9 (odd count),
 *            0x80ff5c4b (even count) (0x1327a..0x132f0); then TASK_COMBAT_PED 0x6d1bf30 8 slots
 *            {ped, target, 0, 0, -1, 0} when FUN_0015c049(ped) (0x1336c).
 *            target = player (Aggressive, and Purge with an even count), else the previous list entry; the first ped of
 *            Riot / odd Purge has no previous entry: v0.6 then reads the six words before the list, here it is skipped.
 *
 * Lightning strike (aim), action 45 arg 2: 0x12d98..0x12f4e. Camera 0x6b1b410 + direction floats at game 0xdc26980;
 * ray FUN_0005ebd4 (start = cam + 0.5 * dir, end = cam + 300 * dir, flags 0x17, ignore the player); a miss or a hit
 * within 10 m (d2 <= 100.0 @0xd3a7c) = FUN_0015c645(6); else flash + owned explosion 33 as fun_storm.c, FUN_0015c645(3).
 *
 * Massacre / Waypoint blasts: Ghidra 0x19a373.c (weather) and 0x19d37b.c / 0x19dad6.c, menu .text 0x9a373, 0x9d37b,
 * 0x9dad6. Words: massacre 0x182798, waypoint blasts 0x18279c, vehicle cursor 0x182848, ped cursor 0x18284c, state
 * 0x1827a8. 30 Hz profile (the FPS word 0x14ea28 stays 0 in this port, as self_move.c).
 *
 * Deviations from v0.6, all listed:
 *   - no "Chaos: <name>" notification text (FUN_0014c15a / 0015e10c / 0014c039)
 *   - the xorshift32 state is this module's own (seed 0x9e3779b9), v0.6 shares one word 0x118ff0 between modules
 *   - the ped pass runs on frame % 30 only; v0.6 also runs it on frames where a storm strike is due
 *   - the first Riot / odd-Purge ped has no combat target (see above)
 *   - handles come from game 0xc962f0 with flag 2 directly, as fun_storm.c, except 0x15c0bb which keeps its flag 0 then 1
 *   - the zombie list FUN_0016c4ec is empty here (zombie mode is not ported)
 */
#include "chaos_more.h"
#include "fx.h"
#include "fun_menu.h"
#include "globals.h"
#include "self_menu.h"
#include "vehsub_menu.h"
#include "weapon_menu.h"
#include "world_rest_menu.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_SET_GROUP 0x705db90u      /* v0.6 0x12ca4; SET_PED_RELATIONSHIP_GROUP_HASH(Ped, Hash); 3 slots */
#define H_PED_RESET 0x71293e0u      /* v0.6 0x12cd0; 7 slots {ped, 0, 0, 1, 1, 0}; run after the group is put back */
#define H_GET_GROUP 0x705c570u      /* v0.6 0x1323b; GET_PED_RELATIONSHIP_GROUP_HASH(Ped); 2 slots */
#define H_TASK_COMBAT 0x711bf30u    /* v0.6 0x1336c; TASK_COMBAT_PED; 8 slots */
#define H_CAM_COORD 0x6f1b410u      /* v0.6 0x12dae; GET_FINAL_RENDERED_CAM_COORD; 0 slots */
#define H_FLASH 0x6fc8ac0u          /* v0.6 0x13135; FORCE_LIGHTNING_FLASH; 0 slots */
#define H_EXPLOSION 0x6f54b00u      /* v0.6 0x13181; ADD_OWNED_EXPLOSION; 9 slots */
#define H_SECOND_PED 0x707c390u     /* v0.6 0x12d66; second playable ped; 0 slots */
#define H_IN_VEHICLE 0x6eeeb50u     /* v0.6 0x98f7b; GET_VEHICLE_PED_IS_IN {ped, 0}; 3 slots */
#define H_LAST_VEHICLE 0x719f040u   /* v0.6 0x98f8b; 0 slots -> Entity (object stored in 0x182930) */
#define H_EXPLODE_VEHICLE 0x7192a70u /* v0.6 0x9d775; EXPLODE_VEHICLE; 6 slots */
#define H_EXPLOSION_VFX 0x6f55d00u  /* v0.6 0x9d6a5; ADD_EXPLOSION_WITH_USER_VFX; 8 slots */
#define H_GROUND 0x71739e0u         /* v0.6 0x5ea13; GET_GROUND_Z_FOR_3D_COORD wrapper 0x5e9d9; 4 slots */
#define H_SET_WEATHER 0x6fc52e0u    /* v0.6 0x9ab20; FUN_0019aae6 SET_WEATHER_TYPE; 7 slots */
#define H_SET_CURR_WEATHER 0x6fc57e0u /* v0.6 0x9ab67; FUN_0019ab33 SET_CURR_WEATHER_STATE; 4 slots */

/* ---- raw game addresses (no bias) ---- */
#define A_PED_POOL 0xe0ece80u       /* site .text 0x5b32a */
#define A_LOCAL_PED 0xe0dbcb0u      /* site .text 0x12d50 */
#define A_VEH_POOL 0xdc27180u       /* site .text 0xf339 */
#define A_POOL_HEADROOM 0xdc27100u  /* site .text 0x61d9a, FUN_00161d96 */
#define A_HANDLE_POOL_A 0xeb58108u  /* FUN_0015c1d8 */
#define A_HANDLE_POOL_B 0xea3a6c0u
#define A_ENTITY_STATES 0xb4f6398u  /* site .text 0x6c27d */
#define A_HANDLE_FROM_ENTITY 0xc962f0u /* site .text 0x5ce39 */
#define A_PED_SETTINGS 0x73a3c0u    /* site .text 0x5bfd6 */
#define A_WAYPOINT 0xb392958u       /* FUN_0015cca6 */
#define A_AIM_DIR 0xdc26980u        /* absolute vmovss at 0x12dc9 */
#define A_RELATIONS 0xb570508u      /* FUN_00161e7c */
#define A_RELATIONS_COUNT 0xb570510u
#define A_VEHICLE_SEATS 0x4029d0u   /* site .text 0xf555: vehicle id -> seat object */
#define A_PED_BRAIN 0x4226d0u       /* site .text 0x5c065 */
#define A_PED_BRAIN2 0x897140u      /* site .text 0x5c09c */
#define A_VEH_BRAIN 0x422430u       /* FUN_00165cc8 / FUN_00162003 */
#define A_MISSION_FLAG 0xe0ecd34u   /* FUN_0016c2e3 */
#define A_WEATHER_TABLE 0xdb96a38u  /* FUN_0019aa53 */
#define A_WEATHER_BLOCK 0xdb96a58u
#define A_WEATHER_LIMIT 0xdb96a00u
#define A_WEATHER_BLOCK_N 0xdb96a54u
#define A_WEATHER_A 0xdb96d10u      /* site .text 0x9a3bd */
#define A_WEATHER_B 0xdb96d14u
#define A_WEATHER_PCT 0xdb96d18u
#define A_WEATHER_C 0xdb96d4cu

/* ---- v0.6 constants ---- */
#define K_RNG_SEED 0x9e3779b9u
#define K_EVENTS 11u
#define K_WEATHERS 14u
#define K_EVENT_WEATHER 10u
#define K_CHAOS_DEFAULT 0x96
#define K_FRAMES_PER_S 0x1e
#define K_PLAYER_GROUP 0x6f0783f5u
#define K_GROUP_RIOT 0xe3410bc9u    /* 0xbf800000 + 0x23c10bc9 at 0x13002 */
#define K_GROUP_AGGRO 0x4bad542cu   /* 0x1328f */
#define K_GROUP_PURGE 0x80ff5c4bu   /* 0xa3efea0 + 0x76c05dab at 0x1300d */
#define K_PED_LIST 48
#define K_PED_BUDGET 8
#define K_PED_NEAR2 3600.0f         /* 0xd3a78 */
#define K_PED_EVERY 0x1e
#define K_PED_MAX 0x2f
#define K_AIM_START 0.5f            /* 0xd3790 */
#define K_AIM_END 300.0f            /* 0xd39c8 */
#define K_AIM_MIN2 100.0f           /* 0xd3a7c */
#define K_AIM_FLAGS 0x17u
#define K_SECTOR 32.0f              /* 0xd3a74 */
#define K_STORM_BLAST 33u
#define K_SHAKE 0.6f                /* 0x3f19999a */
#define K_MASS_STORM 0xb677829fu
#define K_MASS_ON 1000
#define K_MASS_PERIOD 10u           /* 30 Hz: 0x1e / 3 */
#define K_VEH_NEAR 15.0f            /* 0xd360c */
#define K_VEH_FAR 80.0f             /* 0xd39dc */
#define K_PED_FAR 40.0f             /* 0xd3870 */
#define K_VEH_CLEAR 12.0f           /* 0xd3a80 */
#define K_PED_CLEAR 8.0f            /* 0xd369c */
#define K_WP_RADIUS 10.5f           /* 0xd362c */
#define K_WP_MIN2 900.0f            /* 0xd399c */
#define K_WP_PROBE_Z 1000.0f        /* 0xd3640 */
#define K_WP_JITTER -4.0f           /* 0xd3600 */
#define K_WP_SHAKE 0.3f             /* 0x3e99999a */
#define K_HUMAN 0xf6a70676u
#define K_BUDGET 2                  /* local_34 = 2 at 0x198e5f */
static const uint8_t kWpTypes[3] = {0x00, 0x05, 0x07};               /* .rodata 0x102348 */

/* .data 0xbd658, 14 weather hashes (stride 0x10) */
static const uint32_t kWeather[K_WEATHERS] = {
	1632247697u, 916995460u, 821931868u, 3146353965u, 433385945u, 1500834021u, 3592150529u,
	2572975940u, 3878058453u, 1420204096u, 3061285535u, 2082228755u, 839715153u, 2977915153u,
};
/* .rodata 0xf1e30 + 16 * i, i = 318..326: archetype pointers FUN_00169c26 refuses (vehicles never blown up) */
static const uint64_t kBlockedArch[9] = {
	0x36d5b35f2db4decfull, 0xb93e52d4dd9036ffull, 0x2b33b0680b745963ull, 0x9d6ce81487aafe39ull,
	0x64784d26585b4c19ull, 0x9c1ef98e53d915cfull, 0x0d9ca116d9c1b64aull, 0xfc6d3606fce5c4b4ull,
	0xdded95fd84dec483ull,
};
static const uint32_t kSkipFlags[3] = {138u, 143u, 154u}; /* .rodata 0xfce40 */

typedef struct EventRow { int32_t* word; int32_t value; } EventRow;
static const EventRow kEvents[10] = {
	{&g_selfSuperJump, 1},    /* 0x14ea2c */
	{&g_selfSlowMotion, 2},   /* 0x14ea68 */
	{&g_selfSuperRun, 1},     /* 0x14ea24 */
	{&g_selfInvisible, 1},    /* 0x1510d4 */
	{&g_vehsubRainbow, 1},    /* 0x154578 */
	{&g_funPedChaos, 1},      /* 0x153640 Riot */
	{&g_funPedChaos, 3},      /* 0x153640 Purge */
	{&g_funLightningStorm, 1}, /* 0x153648 */
	{&g_weapon.explosiveBullets, 1}, /* 0x15457c */
	{&g_worldBlackout, 1},    /* 0x154560 */
};

typedef struct Listed { FxEntity handle; uintptr_t obj; uint32_t id, group; } Listed;

static uint32_t s_rng = K_RNG_SEED;
static int32_t* s_owned;            /* 0x154568 */
static int32_t s_timer;             /* 0x154570 */
static uint8_t s_weather_event;     /* 0x154574 */
static int32_t s_pending;           /* 0x153644 */
static int32_t s_applied;           /* 0x153638 */
static int32_t s_count;             /* 0x15364c */
static Listed s_list[K_PED_LIST];
static int32_t s_mass_state;        /* 0x1827a8 */
static uint32_t s_w_a, s_w_b, s_w_cur, s_w_c; /* 0x182838 / 3c / 40 / 44 */
static uint32_t s_w_pct;            /* 0x182854, float bits */
static uint32_t s_veh_cursor, s_ped_cursor;
static uintptr_t s_local, s_second, s_myveh, s_lastveh; /* 0x182918 .. 0x182930 */

/* ---- small helpers ---- */
static uint32_t draw(uint32_t n) /* FUN_00164185, .text 0x64185 */
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return n ? s_rng % n : 0;
}

static float as_float(uint32_t bits)
{
	union { uint32_t u; float f; } v = {.u = bits};
	return v.f;
}

static uint32_t bits_of(float f)
{
	union { uint32_t u; float f; } v = {.f = f};
	return v.u;
}

static int pointer_ok(uint64_t p) /* FUN_0015b09c's acceptance test */
{
	return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

static uintptr_t gptr(uintptr_t addr) { uint64_t p = fx_read64(addr); return pointer_ok(p) ? (uintptr_t)p : 0; }

/* FUN_0015b322 and its vehicle twin: slot `i` of a pool (base +0, stride +8, capacity +0xc, slots +0x20). */
static uintptr_t pool_at(uintptr_t pool, uint32_t i)
{
	if (!pool || i >= fx_read32(pool + 0x0c)) return 0;
	uintptr_t slots = (uintptr_t)fx_read64(pool + 0x20);
	if (!pointer_ok(slots) || (~fx_read32(slots + (uintptr_t)i * 4u) & 0x1ffffu)) return 0;
	uintptr_t base = (uintptr_t)fx_read64(pool);
	return base ? base + (uintptr_t)fx_read32(pool + 8) * i : 0;
}

static void obj_point(uintptr_t o, float p[3]) /* sector term on x/y, plain z */
{
	uint32_t cells = fx_read32(o + 0x7c);
	p[0] = as_float(fx_read32(o + 0x70)) + K_SECTOR * (float)(int16_t)(cells & 0xffffu);
	p[1] = as_float(fx_read32(o + 0x74)) + K_SECTOR * (float)(int16_t)(cells >> 16);
	p[2] = as_float(fx_read32(o + 0x78));
}

static int within(float r, uintptr_t o, const float c[3]) /* FUN_0016c6f5: 3-D, inclusive */
{
	float p[3];
	obj_point(o, p);
	float dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
	return dz * dz + dx * dx + dy * dy <= r * r;
}

static int dead_state(uintptr_t ped)
{
	uintptr_t states = (uintptr_t)fx_read64(A_ENTITY_STATES);
	if (!states) return 0;
	uint32_t st = fx_read32(states + ((uintptr_t)fx_read32(ped + 0x9c) & 0x1ffffu)) & 0xffu;
	return (uint8_t)(st - 5u) < 2u;
}

/* FUN_0015bfc3: all three config flags set (non-zero), or 2 - bit 0x80 clear when ... see storm; here as storm. */
static int guarded_ped(uintptr_t ped)
{
	uint64_t a[1] = {fx_read32(ped + 0x9c)};
	uintptr_t s = (uintptr_t)fx_call(A_PED_SETTINGS, a, 1);
	if (!pointer_ok(s)) return 0;
	for (unsigned i = 0; i < 3; ++i) {
		uint32_t f = kSkipFlags[i];
		if (!(fx_read32(s + 0x15c8u + (uintptr_t)(f >> 5) * 4u) & ((uint32_t)1 << (f & 31u)))) return 0;
	}
	return 1;
}

static int mission_flag(uintptr_t o) /* FUN_0016c2e3 */
{
	uint32_t v = fx_read32(A_MISSION_FLAG);
	if (v >= 0x3eu) return 0;
	if (!((fx_read32(o + 0x18 + (uintptr_t)((v >> 5) & 1u) * 4u) >> (v & 31u)) & 1u)) return 0;
	return fx_read64(o + 0x10) != 0;
}

static int combat_capable(uintptr_t o) /* FUN_0015c049 */
{
	if ((fx_read32(o + 0x30) & 0xffu) != 3u) return 0;
	uint64_t id[1] = {fx_read32(o + 0x9c)};
	if (!fx_call(A_PED_BRAIN, id, 1)) return 0;
	if (!pointer_ok(fx_read64(o + 0x38))) return 0;
	return fx_call(A_PED_BRAIN2, id, 1) != 0;
}

/* FUN_0016c24c, as fun_storm.c candidate(). */
static int candidate(uintptr_t ped, uintptr_t local, uintptr_t second)
{
	if (!ped || ped == local || ped == second) return 0;
	if ((fx_read32(ped + 0x30) & 0xffu) != 3u) return 0;
	uintptr_t arch = (uintptr_t)fx_read64(ped + 0x20);
	if (!arch || fx_read32(arch + 0x264) != K_HUMAN) return 0;
	if (dead_state(ped)) return 0;
	if ((fx_read32(ped + 0xe8) & 0x380000u) == 0x180000u) return 0;
	return !guarded_ped(ped);
}

/* FUN_0015ce1b: object -> Entity (flag 2, as fun_storm.c). */
static FxEntity handle_plain(uintptr_t o)
{
	FxEntity e = {{0, 0}};
	uint64_t a[3] = {o, (uintptr_t)&e, 2};
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	return e;
}

static int handles_headroom(void) /* FUN_0015c1d8 */
{
	uintptr_t a = gptr(A_HANDLE_POOL_A), b = gptr(A_HANDLE_POOL_B);
	if (!a || !b) return 0;
	if (!(fx_read32(a + 0x10) + 0x200u < fx_read32(a + 0xc))) return 0;
	return fx_read32(b + 0x10) + 0x200u < fx_read32(b + 0xc);
}

/* FUN_0015c0bb: object -> Entity, flag 0, then flag 1 while the budget lasts. */
static int handle_budget(uintptr_t o, FxEntity* out, int* budget)
{
	out->slot[0] = out->slot[1] = 0;
	if (!o || !fx_read64(o + 0x20)) return 0;
	uint64_t a[3] = {o, (uintptr_t)out, 0};
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	if (out->slot[0] || out->slot[1]) return 1;
	if (!(*budget > 0) || !handles_headroom()) return 0;
	if ((fx_read32(o + 0x30) & 0xffu) == 3u) {
		uint64_t id[1] = {fx_read32(o + 0x9c)};
		if (!fx_call(A_PED_BRAIN, id, 1)) return 0;
	}
	--*budget;
	a[2] = 1;
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	return (out->slot[0] || out->slot[1]) ? 1 : 0;
}

static int ped_headroom(void) /* FUN_00161d96 */
{
	uintptr_t p = gptr(A_POOL_HEADROOM);
	return p && fx_read32(p + 0x10) + 400u < fx_read32(p + 0xc);
}

static int group_of(FxEntity h, uint32_t* group)
{
	uint64_t a[2] = {h.slot[0], h.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(H_GET_GROUP, a, 2, out);
	*group = (uint32_t)out[0];
	return 1;
}

/* FUN_00161e7c: relationship byte between a group and the player group, 0 when unknown. */
static uint32_t relation(uint32_t group)
{
	uintptr_t t = gptr(A_RELATIONS);
	uint32_t n = fx_read32(A_RELATIONS_COUNT);
	if (n > 300u) n = 300u;
	uintptr_t other = 0, mine = 0;
	for (uint32_t i = 0; t && i < n; ++i) {
		uint32_t key = fx_read32(t + (uintptr_t)i * 16u);
		uintptr_t val = (uintptr_t)fx_read64(t + (uintptr_t)i * 16u + 8u);
		if (key == group) mine = val;
		else if (key == K_PLAYER_GROUP) other = val;
	}
	if (!other || !mine) return 0;
	uint32_t idx = fx_read32(other + 0x146) & 0xffffu;
	if (idx >= 300u) return 0;
	return fx_read32(mine + 0x14 + idx) & 0xffu;
}

static int player_side(FxEntity h) /* FUN_0019ddfe: 1 = leave this ped alone */
{
	uint32_t g;
	group_of(h, &g);
	return (uint8_t)(relation(g) - 1u) < 2u || g == K_PLAYER_GROUP;
}

/* FUN_00162069 == 0, FUN_00161f06 type 0: a living, combat-capable, unflagged ped that is not ours. */
static int hittable_ped(uintptr_t ped)
{
	if (ped == s_local || ped == s_second) return 0;
	if ((fx_read32(ped + 0x30) & 0xffu) != 3u) return 0;
	if ((fx_read32(ped + 0xe8) & 0x380000u) == 0x180000u) return 0;
	if (dead_state(ped)) return 0; /* v0.6 answers 3 for a dead ped: not 0 */
	return combat_capable(ped);
}

static uint32_t seat_ped_id(uintptr_t veh, int seat) /* FUN_0015ea2c */
{
	uint64_t id[1] = {fx_read32(veh + 0x9c)};
	uintptr_t o = (uintptr_t)fx_call(A_VEHICLE_SEATS, id, 1);
	if (!o || seat >= 0x10) return 0x1ffffu;
	return fx_read32(o + 0x84 + (uintptr_t)seat * 4u) & 0x1ffffu;
}

static int veh_state_ok(uintptr_t veh) /* (e8 >> 18 & 0xf) in 1..5 */
{
	uint32_t v = (fx_read32(veh + 0xe8) >> 0x12) & 0xfu;
	return v >= 1u && v <= 5u;
}

static int veh_brain_bad(uintptr_t veh) /* FUN_00162003 != 0 */
{
	if (!pointer_ok(fx_read64(veh + 0x38))) return 1;
	uint64_t id[1] = {fx_read32(veh + 0x9c)};
	if (!fx_call(A_PED_BRAIN2, id, 1)) return 1;
	return fx_call(A_VEH_BRAIN, id, 1) ? 0 : 1;
}

/* FUN_00161f06 type 1: a vehicle the blast may take. */
static int hittable_vehicle(uintptr_t veh)
{
	if (veh == s_lastveh || veh == s_myveh) return 0;
	if ((fx_read32(veh + 0x30) & 0xffu) != 2u) return 0;
	if (!veh_state_ok(veh) || veh_brain_bad(veh)) return 0;
	uintptr_t pool = gptr(A_PED_POOL);
	for (int s = 0; s < 0x10; ++s) {
		uint32_t pid = seat_ped_id(veh, s);
		if (pid == 0x1ffffu) continue;
		uintptr_t p = pool_at(pool, pid);
		if (!p) continue;
		if (p == s_local || p == s_second) return 0;
		uint32_t v = (fx_read32(p + 0xe8) >> 0x12) & 0xfu;
		if (v < 1u || v > 5u) return 0;
		if (guarded_ped(p)) return 0;
	}
	return 1;
}

static int blocked_vehicle(uintptr_t veh) /* FUN_00169c26 */
{
	uintptr_t arch = (uintptr_t)fx_read64(veh + 0x20);
	if (!arch) return 0;
	uint64_t key = fx_read64(arch + 0x60);
	if (!key) return 0;
	for (unsigned i = 0; i < 9; ++i)
		if (kBlockedArch[i] == key) return 1; /* entries 318..326 of the 327-entry table at 0xf1e30 */
	return 0; /* a hit among entries 0..317 answers false as well */
}

/* FUN_0019ac91: next vehicle 15..80 m away that may be blown up (round robin over the pool). */
static uintptr_t pick_vehicle(const float c[3])
{
	uintptr_t pool = gptr(A_VEH_POOL);
	uint32_t cap = 0;
	if (pool && fx_read64(pool + 0x20)) {
		cap = fx_read32(pool + 0x0c);
		if (cap > 0x1000u) return 0;
	}
	for (uint32_t left = cap; left; --left) {
		uint32_t i = s_veh_cursor++ % cap;
		uintptr_t v = pool_at(pool, i);
		if (!v || !within(K_VEH_FAR, v, c) || within(K_VEH_NEAR, v, c)) continue;
		if (!hittable_vehicle(v) || mission_flag(v) || blocked_vehicle(v)) continue;
		return v;
	}
	return 0;
}

/* FUN_0019dcfb: next ped within 40 m (round robin over 600 slots). */
static uintptr_t pick_ped(const float c[3])
{
	uintptr_t pool = gptr(A_PED_POOL);
	for (int left = 600; left; --left) {
		uint32_t i = s_ped_cursor++ % 600u;
		uintptr_t p = pool_at(pool, i);
		if (!p || (fx_read32(p + 0x30) & 0xffu) != 3u) continue;
		uintptr_t arch = (uintptr_t)fx_read64(p + 0x20);
		if (!arch || fx_read32(arch + 0x264) != K_HUMAN) continue;
		if (!within(K_PED_FAR, p, c) || within(0.0f, p, c)) continue;
		if (!hittable_ped(p) || guarded_ped(p) || mission_flag(p)) continue; /* FUN_0016c4ec: empty list */
		return p;
	}
	return 0;
}

/* FUN_0019dad6: 1 when nothing protected stands within `r` of `at`. */
static int area_clear(float r, const float at[3])
{
	uintptr_t peds = gptr(A_PED_POOL);
	for (uint32_t i = 0; i < 600u; ++i) {
		uintptr_t p = pool_at(peds, i);
		if (!p || (fx_read32(p + 0x30) & 0xffu) != 3u || !within(r, p, at)) continue;
		if (p == s_local || p == s_second) return 0;
		if ((fx_read32(p + 0xe8) & 0x380000u) == 0x180000u) return 0;
		uint32_t v = (fx_read32(p + 0xe8) >> 0x13) & 7u;
		if ((uint32_t)(2u * v - 6u) < 0xfffffffcu) return 0;
		if (guarded_ped(p) || mission_flag(p)) return 0;
	}
	uintptr_t vp = gptr(A_VEH_POOL);
	uint32_t cap = 0;
	if (vp && fx_read64(vp + 0x20)) cap = fx_read32(vp + 0x0c);
	for (uint32_t i = 0; i < cap && cap <= 0x1000u; ++i) {
		uintptr_t v = pool_at(vp, i);
		if (!v || (fx_read32(v + 0x30) & 0xffu) != 2u || !within(r, v, at)) continue;
		if (v == s_lastveh || v == s_myveh) return 0;
		if (!veh_state_ok(v)) return 0;
		for (int s = 0; s < 0x10; ++s) {
			uint32_t pid = seat_ped_id(v, s);
			if (pid == 0x1ffffu) continue;
			uintptr_t p = pool_at(peds, pid);
			if (!p) continue;
			if (p == s_local || p == s_second) return 0;
			if (!veh_state_ok(p) || guarded_ped(p)) return 0;
		}
	}
	return 1;
}

/* ---- Chaos scheduler (menu .text 0x310e0..0x31228) ---- */
static void chaos_release(void)
{
	if (s_owned) {
		*s_owned = 0;
		s_owned = 0;
	}
}

static void chaos_scheduler(void)
{
	if (!g_funChaosMode) {
		chaos_release();
		if (s_weather_event) {
			g_wxReq = 1; /* menu weather word 0x13f304 = 1: natural weather (pad action 21) */
			s_weather_event = 0;
		}
		s_timer = 0;
		return;
	}
	if (s_timer != 0 && (int32_t)((uint32_t)g_frame - (uint32_t)s_timer) < 0) return;
	int32_t every = g_funChaosEvery;
	int32_t interval = every > 4 ? every * K_FRAMES_PER_S : K_CHAOS_DEFAULT;
	s_timer = (int32_t)((uint32_t)interval + (uint32_t)g_frame);
	chaos_release();
	uint32_t pick = draw(K_EVENTS);
	if (pick == K_EVENT_WEATHER) {
		g_wxReq = (int32_t)kWeather[draw(K_WEATHERS)];
		s_weather_event = 1;
		return;
	}
	const EventRow* row = &kEvents[pick];
	if (*row->word != 0) return; /* LAB_00131228: already on, nothing owned */
	s_owned = row->word;
	*row->word = row->value;
}

/* ---- Ped chaos ---- */
static void ped_restore_all(void)
{
	for (int i = 0; i < s_count && i < K_PED_LIST; ++i) {
		Listed* e = &s_list[i];
		uintptr_t o = fx_entity_from_handle(e->handle.slot);
		if (!o || o != e->obj || fx_read32(o + 0x9c) != e->id) continue;
		uint64_t a[3] = {e->handle.slot[0], e->handle.slot[1], e->group};
		fx_native(H_SET_GROUP, a, 3, 0);
		uint64_t b[7] = {e->handle.slot[0], e->handle.slot[1], 0, 0, 1, 1, 0};
		fx_native(H_PED_RESET, b, 7, 0);
	}
	s_count = 0;
}

static uint32_t ped_group_for(int mode, int count)
{
	if (mode == 1) return K_GROUP_RIOT;
	if (mode == 2) return K_GROUP_AGGRO;
	return (count & 1) ? K_GROUP_RIOT : K_GROUP_PURGE;
}

static void ped_pass(const FxEntity* player, const float pos[3])
{
	int mode = g_funPedChaos;
	uintptr_t pool = gptr(A_PED_POOL);
	int budget = K_PED_BUDGET;
	for (uint32_t i = 0; i < 600u && budget > 0; ++i) {
		uintptr_t ped = pool_at(pool, i);
		if (!ped || !candidate(ped, s_local, s_second)) continue;
		float p[3];
		obj_point(ped, p);
		float dx = p[0] - pos[0], dy = p[1] - pos[1];
		if (s_count > K_PED_MAX || !(dx * dx + dy * dy < K_PED_NEAR2)) continue; /* 0x131b7..0x131eb */
		if (!ped_headroom()) continue;                                          /* 0x131f1 */
		int known = 0;
		for (int k = 0; k < s_count; ++k) known |= s_list[k].obj == ped;
		if (known) continue;                                                    /* 0x1320e..0x1322c */
		FxEntity h = handle_plain(ped);
		uint32_t group;
		group_of(h, &group);
		if (group == K_PLAYER_GROUP) continue;                                  /* 0x13268 */

		int n = s_count;
		Listed* e = &s_list[n];
		e->handle = h; e->obj = ped; e->id = fx_read32(ped + 0x9c); e->group = group;
		s_count = n + 1;
		uint64_t a[3] = {h.slot[0], h.slot[1], ped_group_for(mode, n)};
		fx_native(H_SET_GROUP, a, 3, 0);

		FxEntity target = h;
		int have = 1;
		if (mode == 2 || (mode == 3 && !(n & 1))) target = *player;
		else if (n == 0) have = 0;
		else target = s_list[n - 1].handle;
		if (have && combat_capable(ped)) {
			uint64_t t[8] = {h.slot[0], h.slot[1], target.slot[0], target.slot[1], 0, 0, ~(uint64_t)0, 0};
			fx_native(H_TASK_COMBAT, t, 8, 0);
		}
		--budget;
	}
}

/* ---- Lightning strike (aim) ---- */
static void aim_strike(const FxEntity* player, const float pos[3])
{
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_CAM_COORD, 0, 0, out);
	FxVec3 cam = fx_vec3(out);
	float d[3] = {as_float(fx_read32(A_AIM_DIR)), as_float(fx_read32(A_AIM_DIR + 4)), as_float(fx_read32(A_AIM_DIR + 8))};
	float hit[3] = {0.0f, 0.0f, 0.0f};
	int ok = fx_ray(cam.x + d[0] * K_AIM_START, cam.y + d[1] * K_AIM_START, cam.z + d[2] * K_AIM_START,
	                cam.x + d[0] * K_AIM_END, cam.y + d[1] * K_AIM_END, cam.z + d[2] * K_AIM_END,
	                player->slot, K_AIM_FLAGS, hit);
	if (ok) {
		float dx = hit[0] - pos[0], dy = hit[1] - pos[1];
		if (!(dx * dx + dy * dy > K_AIM_MIN2)) ok = 0;
	}
	if (!ok) { fx_sound_fail(); return; }
	uint64_t o2[4] = {0, 0, 0, 0};
	fx_native(H_FLASH, 0, 0, o2);
	uint64_t blast[9] = {player->slot[0], player->slot[1], fx_xy(hit[0], hit[1]), fx_float(hit[2]),
	                     K_STORM_BLAST, fx_float(1.0f), 1u, 0u, fx_float(K_SHAKE)};
	fx_native(H_EXPLOSION, blast, 9, o2);
	fx_sound_ok();
}

/* ---- Massacre: weather (FUN_0019a373) ---- */
static uint32_t weather_hash(uintptr_t addr) /* FUN_0019aa53 */
{
	uintptr_t tbl = gptr(A_WEATHER_TABLE), blk = gptr(A_WEATHER_BLOCK);
	uint32_t idx = fx_read32(addr);
	uint32_t h = 0;
	if ((int32_t)idx >= 0 && tbl && idx < 0x100u && idx < fx_read32(A_WEATHER_LIMIT)) {
		h = fx_read32(tbl + (uintptr_t)idx * 0x38u);
		if (blk && h) {
			uint32_t n = fx_read32(A_WEATHER_BLOCK_N);
			for (uint32_t i = 0; i < n && i <= 0x3fu; ++i)
				if (fx_read32(blk + (uintptr_t)i * 8u) == h) return 0;
		}
	}
	return h;
}

static void weather_set(uint32_t hash) /* FUN_0019aae6 */
{
	uint64_t a[7] = {hash, 1, 1, 0, 0, 0, 1};
	fx_native(H_SET_WEATHER, a, 7, 0);
}

static void weather_state(uint32_t a, uint32_t b, uint32_t pct_bits, uint32_t flag) /* FUN_0019ab33 */
{
	uint64_t s[4] = {a, b, pct_bits, flag};
	fx_native(H_SET_CURR_WEATHER, s, 4, 0);
}

static void massacre_weather(void)
{
	int on = g_funMassacre != 0;
	int want = on ? K_MASS_ON : 0;
	if (want == s_mass_state) return;
	if (s_mass_state == 0) {
		s_w_a = weather_hash(A_WEATHER_A);
		s_w_b = weather_hash(A_WEATHER_B);
		s_w_pct = fx_read32(A_WEATHER_PCT);
		s_w_cur = as_float(s_w_pct) < 0.5f ? s_w_a : s_w_b;
		s_w_c = (int32_t)fx_read32(A_WEATHER_C) < 0 ? 0 : weather_hash(A_WEATHER_C);
	}
	if (s_w_c != 0 && s_mass_state == K_MASS_ON) weather_set(s_w_c);
	if (!s_w_a || !s_w_b) {
		g_funMassacre = 0;
		fx_sound_fail();
		want = 0;
	} else if (!on) {
		want = 0;
		weather_state(s_w_a, s_w_b, s_w_pct, 0);
	} else if (s_w_c != 0) {
		weather_set(K_MASS_STORM);
	} else {
		weather_state(s_w_cur, K_MASS_STORM, bits_of(1.0f), 1);
		want = K_MASS_ON;
	}
	s_mass_state = want;
}

/* ---- Massacre blasts and Waypoint blasts (FUN_0019d37b) ---- */
static void protect_refresh(void)
{
	s_local = gptr(A_LOCAL_PED);
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_SECOND_PED, 0, 0, out);
	FxEntity h = {{out[0], out[1]}};
	s_second = fx_valid(h) ? fx_entity_from_handle(h.slot) : 0;
}

static void protect_vehicles(const FxEntity* player)
{
	uint64_t a[3] = {player->slot[0], player->slot[1], 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_IN_VEHICLE, a, 3, out);
	FxEntity v = {{out[0], out[1]}};
	s_myveh = fx_valid(v) ? fx_entity_from_handle(v.slot) : 0;
	uint64_t o2[4] = {0, 0, 0, 0};
	fx_native(H_LAST_VEHICLE, 0, 0, o2);
	FxEntity l = {{o2[0], o2[1]}};
	s_lastveh = fx_valid(l) ? fx_entity_from_handle(l.slot) : 0;
}

static void massacre_blast(const float pos[3])
{
	uint32_t f = (uint32_t)g_frame;
	if (f % K_MASS_PERIOD) return;
	int budget = K_BUDGET;
	float at[3];
	FxEntity h;
	uint64_t out[4] = {0, 0, 0, 0};
	if (!((f / K_MASS_PERIOD) & 1u)) {
		uintptr_t v = pick_vehicle(pos);
		if (!v) return;
		obj_point(v, at);
		if (!area_clear(K_VEH_CLEAR, at) || !handle_budget(v, &h, &budget)) return;
		uint64_t a[6] = {h.slot[0], h.slot[1], 1, 0, 0, 0};
		fx_native(H_EXPLODE_VEHICLE, a, 6, out);
		return;
	}
	uintptr_t p = pick_ped(pos);
	if (!p) return;
	obj_point(p, at);
	if (!area_clear(K_PED_CLEAR, at) || !handle_budget(p, &h, &budget) || player_side(h)) return;
	fx_native(H_FLASH, 0, 0, out);
	uint64_t blast[9] = {h.slot[0], h.slot[1], fx_xy(at[0], at[1]), fx_float(at[2]),
	                     K_STORM_BLAST, fx_float(1.0f), 1u, 0u, fx_float(K_SHAKE)};
	fx_native(H_EXPLOSION, blast, 9, out);
}

static void waypoint_blast(const float pos[3])
{
	if ((uint32_t)g_frame % K_PED_EVERY) return;
	uintptr_t wp = gptr(A_WAYPOINT);
	if (!wp || (fx_read32(wp + 0x14a) & 0xffu) != 0) return; /* FUN_0015cca6: waypoint set */
	float x = as_float(fx_read32(wp + 0xd0)), y = as_float(fx_read32(wp + 0xd4));
	float jx = (float)draw(9u), jy = (float)draw(9u);
	x += jx + K_WP_JITTER;
	y += jy + K_WP_JITTER;
	float dx = x - pos[0], dy = y - pos[1];
	if (!(dx * dx + dy * dy > K_WP_MIN2)) return;
	float ground = 0.0f;
	uint64_t probe[4] = {fx_xy(x, y), fx_float(K_WP_PROBE_Z), 1, (uintptr_t)&ground}, out[4] = {0, 0, 0, 0};
	fx_native(H_GROUND, probe, 4, out);
	if ((uint32_t)out[0] != 2u) return;
	float at[3] = {x, y, ground};
	if (!area_clear(K_WP_RADIUS, at)) return;
	uint64_t blast[8] = {fx_xy(x, y), fx_float(ground), kWpTypes[draw(3u)], 0, fx_float(1.0f), 1u,
	                     (uint64_t)(g_funWaypointBlasts == 2), fx_float(K_WP_SHAKE)};
	fx_native(H_EXPLOSION_VFX, blast, 8, out);
}

/* ---- public ---- */
int chaos_more_action(int32_t page, uint8_t action, int32_t arg)
{
	if (page != FUN_MENU_CHAOS_PAGE || action != 45 || arg != 2) return 0;
	int32_t empty = 0;
	return __atomic_compare_exchange_n(&s_pending, &empty, arg, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

/* v0.6-patroon: poort eerst, dan pas de wereld in.
 *
 * De vorige versie vroeg elke tick PLAYER_PED_ID en GET_ENTITY_COORDS op, nog voordat er ook maar
 * een rij aanstond. In de laadfase bestaat de speler nog niet en is een native-aanroep niet
 * gegarandeerd onschadelijk; de eerste tick van de menu viel daardoor om, en dat trok het spel mee.
 *
 * De drie toestandshandlers hieronder blijven bovenaan staan, want die moeten ook een uit-zet
 * uitzetting opvangen. Ze doen alleen werk bij een echte overgang en vallen met een lege lijst
 * meteen terug. */
void chaos_more_tick(void)
{
	chaos_scheduler();
	massacre_weather();
	if (g_funPedChaos != s_applied) { /* 0x12c3c..0x12d11 */
		ped_restore_all();
		s_applied = g_funPedChaos;
	}
	int pending = __atomic_load_n(&s_pending, __ATOMIC_ACQUIRE) == 2;
	if (!pending && !g_funPedChaos && !g_funMassacre && !g_funWaypointBlasts) return; /* 0x12d1e / 0x12d23 gate */
	FxEntity player;
	FxVec3 pos;
	if (!fx_player(&player) || !fx_coords(player, &pos)) return;
	float c[3] = {pos.x, pos.y, pos.z};
	protect_refresh();
	if (pending) {
		__atomic_store_n(&s_pending, 0, __ATOMIC_RELEASE);
		aim_strike(&player, c);
	}
	if (g_funPedChaos && (uint32_t)g_frame % K_PED_EVERY == 0 && s_count <= K_PED_MAX) ped_pass(&player, c);
	if (g_funMassacre || g_funWaypointBlasts) {
		protect_vehicles(&player);
		if (g_funWaypointBlasts) waypoint_blast(c);
		if (g_funMassacre) massacre_blast(c);
	}
}

void chaos_more_reset(void)
{
	chaos_release();
	if (s_weather_event) { g_wxReq = 1; s_weather_event = 0; }
	s_timer = 0;
	ped_restore_all();
	s_applied = 0;
	if (s_mass_state) {
		g_funMassacre = 0;
		massacre_weather();
	}
}

#ifdef CHAOS_MORE_TEST
void chaos_more_seed(uint32_t state) { s_rng = state; }
int32_t chaos_more_ped_tracked(void) { return s_count; }
int32_t chaos_more_pending(void) { return s_pending; }
#endif
