/* Fun Menu effects: nearby-vehicle commands, world toggles and screen effects.
 *
 * Source of every call: the v0.6 `fun_act` ticker FUN_00130dca (menu vaddr 0x30dca, decompiled in
 * v06-decomp/functions/0x130dca.c) plus two small readers elsewhere, each named at its call. v0.6 hands the
 * native trampoline FUN_0015b9cf an IMAGE OFFSET; the handlers below are the same natives as RUNTIME addresses
 * (offset + 0x400000), the form tools/game/native_handlers.tsv uses. The game is reached only through fx.h.
 *
 * Row -> branch of action 45 (0x2d). Dispatcher case 44 stores the row arg: `DAT_00253644 = arg` (0xab918).
 * The ticker turns it into a mode (0x3138c..0x31418):
 *     lea eax,[rbx-0xf] ; cmp eax,0xfffffff6 ; setb cl      cl = arg NOT in 5..14
 *     test eax(mode),eax ; setne dl ; or dl,cl ; je 313e0
 *     313e0: add ebx,-4 ; mov [153c74],ebx                  mode = arg - 4, only while no mode is running
 * and the vehicle half (mode >= 6) dispatches at 0x32a2b on `mode - 3` through the table at .rodata 0xd4ff0:
 *     cmp eax,6 ; ja 32c8d ; movslq (rdx,rax,4),rax ; add rdx,rax ; jmp *rax
 *     index 4 (mode 7,  arg 11 Launch nearby vehicles) -> 0x32cff
 *     index 5 (mode 8,  arg 12 Kill nearby engines)    -> 0x32d8f
 *     index 6 (mode 9,  arg 13 Burst nearby tyres)     -> 0x32b40
 *     mode 10 (arg 14 Set off car alarms): 10 - 3 = 7 > 6 -> the `ja` default at 0x32c8d
 *
 * Differences against v0.6 (see REPORT.md):
 *  - v0.6 also filters by a physics check (FUN_00162003) and nine models (FUN_00169c26).
 *    Neither check has an equivalent established through fx.h.
 *  - v0.6 gates the two-per-tick budget on handle-pool headroom (FUN_00161d96); fx_nearby_vehicles owns the
 *    handle acquisition here. */
#include "fun_effects.h"
#include "fun_menu.h"
#include "fx.h"

/* ---- natives: runtime handler, tsv line, v0.6 call site ------------------------------------------------- */
/* named with parameters in tools/game/native_handlers.tsv */
#define FW_GET_VEHICLE_PED_IS_IN 0x6eeeb50u      /* tsv 5942 (Entity ped, BOOL includeLast) -> Entity; v0.6 0x324c9 */
#define FW_SET_ENTITY_VELOCITY 0x6f61490u        /* tsv 3742 (Entity p0, Vector3 velocity); v0.6 0x6c5de, 4 slots */
#define FW_GET_ENTITY_SPEED 0x6f5c270u           /* tsv 2365 (Entity p0); v0.6 0x6c9eb, 2 slots, float result */
#define FW_GET_ENTITY_SPEED_VECTOR 0x6f64340u    /* tsv 3855 (Entity p0, BOOL relative) -> Vector3; v0.6 0x3463a */
#define FW_GET_ENTITY_FORWARD_VECTOR 0x6f67370u  /* tsv 4223 (Entity p0) -> Vector3; the handler returns object+0x50,
                                                    the row v0.6 FUN_0016ca09 reads directly */
#define FW_IS_ENTITY_A_VEHICLE 0x6f5edb0u        /* tsv 4122 (Entity p0); stands in for v0.6's object type == 2 */
#define FW_GET_ENTITY_POPULATION_TYPE 0x6f68f00u /* tsv 1919 (Entity p0); see fw_ambient() */
#define FW_GET_PED_IN_VEHICLE_SEAT 0x71a74c0u    /* tsv 24 (Entity veh, int seat) -> Entity; see fw_vehicle_ok() */
#define FW_TIME_SCALE 0x6fc4840u                 /* tsv 4509 _0xAF7AB7A9697D509F (float level); v0.6 0xaccd, 1 slot */
/* fun_extra.c owns Fireworks and the Drunk stumble. v0.6 0x6c9ad/0x68a70
 * and shapes.json entry 0x6b55d00 agree on 8 slots, unlike the TSV signature. */
/* hash-only in the tsv: slot values copied from the v0.6 call site, nothing else is known about them */
#define FW_N_VEH_WAKE 0x708f5f0u    /* tsv 399;  v0.6 0x6c598 (entity), 2 slots, before every velocity write */
#define FW_N_VEH_ENGINE 0x71a6780u  /* tsv 3037; v0.6 0x32d97 (veh, 0), 3 slots; the handler reads slot 2 as float */
#define FW_N_VEH_TYRES 0x52f2620u   /* tsv 4476; v0.6 0x32b48, 9 slots */
#define FW_N_VEH_ALARM 0x7198850u   /* tsv 3618; v0.6 0x32c8d (veh), 2 slots */
#define FW_N_VEH_LIGHTS 0x7196ba0u  /* tsv 2779; v0.6 0x34189 (veh, 0|1|2), 3 slots */
/* The next two return entities excluded by v0.6 (FUN_00161f06 param_4 and param_6).
 * Their identities are not established. See fw_ctx_more() for their slot-count evidence. */
#define FW_N_SKIP_VEHICLE 0x719f040u /* tsv 1839; v0.6 0x324e0 `xor esi,esi ; xor edx,edx` */
#define FW_N_SKIP_PED 0x707c390u     /* tsv 5682; v0.6 line 960 `FUN_0015b9cf(0x6c7c390,0,0,local_238)` */
#define FW_N_SHAKE_STOP 0x6f1cd30u  /* tsv 2891; v0.6 0x335b1 (1), 1 slot */
#define FW_N_SHAKE_ACTIVE 0x6f1c0a0u /* tsv 2499; v0.6 0x335ee (no args), bit 0 of the result */
#define FW_N_SHAKE_START 0x6f1a130u /* tsv 4513; v0.6 0x3363d (hash, 1.0f), 2 slots */
#define FW_N_PED_DRUNK 0x7036950u   /* tsv 4240; v0.6 0x336e8 (ped, on, on ? 1.0f : 0), 4 slots */
#define FW_N_POSTFX_CLEAR 0x6f84040u /* tsv 1095; v0.6 0x501a (no args); natives.h NATIVE_0x29CB6E04F1C0B50D */
#define FW_N_POSTFX_SET 0x6f87970u  /* tsv 5791; v0.6 0x503c (hash), 1 slot; natives.h NATIVE_0xDF6B189FEBC2F881 */
#define FW_N_POSTFX_LEVEL 0x6f88150u /* tsv 1522; v0.6 0x5052 (1.0f), 1 slot; natives.h NATIVE_0x3AB3C0C80248B363 */
#define FW_N_LIGHT 0x6f80860u       /* tsv 6293; v0.6 0x99a4e (pos, r, g, b, range, 4.0f), 7 slots */

/* ---- values copied from the v0.6 image ------------------------------------------------------------------- */
#define FWV_RNG_SEED 0x9e3779b9u    /* .data 0x118ff0, state of FUN_00164185 */
#define FWV_TYRE_HASH 0x85be39beu   /* .rodata 0xd3c20, slot 2 of the tyre call */
#define FWV_DRUNK_SHAKE 0x38208c89u /* 0x33573 `mov ebx,0x38208c89` */
#define FWV_DRUNK_POSTFX 0x926b7772u /* 0x33690 `mov ecx,0x926b7772` -> DAT_0023ff2c, consumed at 0x4fef */

#define FW_MAX 32          /* entity loop cap per tick (brief); v0.6 keeps 64 candidates */
#define FW_CMD_BUDGET 2    /* v0.6 0x1157..0x1162: two entities per tick */
#define FW_CMD_TIMEOUT 600 /* v0.6 line 1305: `600 < tick - start` ends the command */
#define FW_FIELD_SCAN 30   /* ticks between nearby-vehicle scans for Magnet mode / Crazy traffic */
#define FW_FIELD_PERIOD 2  /* apply every second tick (v0.6: every tick; the brief asks for a bounded rate) */
#define FW_FIELD_LOOK 16   /* vehicles looked at per pass (round robin over the scan) */
#define FW_CHECKS 4        /* full vehicle checks per tick, including up to 16 seat lookups each */
#define FW_DISCO_SLOTS 16  /* v0.6 DAT_002559f0[16] */

typedef struct FwCtx {
	FxEntity player;
	FxVec3 pos;
	int checks;          /* fw_vehicle_ok() runs left this tick, shared by every loop */
	int more;            /* the three entities below were fetched this tick */
	FxEntity player_veh; /* GET_VEHICLE_PED_IS_IN(player, 0) */
	FxEntity skip_veh;   /* FW_N_SKIP_VEHICLE */
	FxEntity skip_ped;   /* FW_N_SKIP_PED */
} FwCtx;

static uint32_t s_tick;
static uint32_t s_rng = FWV_RNG_SEED;

/* vehicle commands (action 45 args 11..14) */
static int32_t s_cmd_pending;
static int s_cmd_mode;
static FxEntity s_cmd_list[FW_MAX];
static int s_cmd_n, s_cmd_next, s_cmd_done;
static uint32_t s_cmd_start;

/* Magnet mode / Crazy traffic */
static FxEntity s_field[FW_MAX];
static int s_field_n, s_field_cur, s_field_on;
static uint32_t s_field_scan;

/* Disco lights */
static FxEntity s_disco[FW_DISCO_SLOTS];
static uint8_t s_disco_written[FW_DISCO_SLOTS];

/* Drunk mode */
static uint32_t s_drunk_shake, s_drunk_shake_next;
static int s_drunk_prev, s_drunk_postfx_owned;

/* Shared time scale */
static int s_slow_last, s_menu_slow;

/* ---- small helpers --------------------------------------------------------------------------------------- */

/* v0.6 FUN_00164185: xorshift32, `state % n` */
static uint32_t fw_rand(uint32_t n)
{
	uint32_t x = s_rng;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	s_rng = x;
	return n ? x % n : 0;
}

static int fw_same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

static FxEntity fw_entity(const uint64_t out[4])
{
	return (FxEntity){{out[0], out[1]}};
}

static float fw_result_float(const uint64_t out[4])
{
	union {
		uint32_t u;
		float f;
	} bits = {.u = (uint32_t)out[0]};
	return bits.f;
}

static void fw_ctx_more(FwCtx* c)
{
	uint64_t out[4];
	if (c->more) return;
	c->more = 1;
	/* v0.6 0x324c9: {ped, ped, 0}, 3 slots */
	uint64_t args[3] = {c->player.slot[0], c->player.slot[1], 0};
	fx_native(FW_GET_VEHICLE_PED_IS_IN, args, 3, out);
	c->player_veh = fw_entity(out);
	/* v0.6 0x324ec passes zero slots to the vehicle getter (shapes.json 0x6d9f040).
	 * The ped getter still uses the declared dummy slot: eboot 0x707c3b8 does not read it. */
	uint64_t unused[1] = {0};
	fx_native(FW_N_SKIP_VEHICLE, 0, 0, out);
	c->skip_veh = fw_entity(out);
	fx_native(FW_N_SKIP_PED, unused, 1, out);
	c->skip_ped = fw_entity(out);
}

/* v0.6 FUN_00161f06 keeps an entity whose `(object+0xe8 >> 18) & 0xf` is 1..5. The game's own
 * GET_ENTITY_POPULATION_TYPE (0x6f68f00: `bextr eax,[obj+0xe8],0x412 ; dec eax ; cmp eax,7 ; table[eax]`) maps
 * those raw values through the table at image 0x9e278d8 = {1,3,4,5,6,7,8,9}, so raw 1..5 is result 1,3,4,5,6. */
static int fw_ambient(FxEntity e)
{
	uint64_t args[2] = {e.slot[0], e.slot[1]}, out[4];
	fx_native(FW_GET_ENTITY_POPULATION_TYPE, args, 2, out);
	uint32_t type = (uint32_t)out[0];
	return type == 1 || (type >= 3 && type <= 6);
}

static int fw_is_vehicle(FxEntity e)
{
	uint64_t args[2] = {e.slot[0], e.slot[1]}, out[4];
	if (!fx_valid(e)) return 0;
	fx_native(FW_IS_ENTITY_A_VEHICLE, args, 2, out);
	return (uint32_t)out[0] != 0;
}

/* v0.6 excludes the vehicle the player is in and the one FW_N_SKIP_VEHICLE returns (FUN_00161f06 param_5/6). */
static int fw_own_vehicle(FwCtx* c, FxEntity veh)
{
	fw_ctx_more(c);
	return (fx_valid(c->player_veh) && fw_same(veh, c->player_veh)) ||
	       (fx_valid(c->skip_veh) && fw_same(veh, c->skip_veh));
}

/* v0.6 FUN_00161f06(vehicle, 1, ...): a vehicle, ambient, and every one of the 16 seat slots is empty or holds an
 * ambient ped that is neither the player nor FW_N_SKIP_PED. v0.6 reads the 16 handles at seat-manager +0x84
 * itself (FUN_0015ea2c). fx.h has no struct access, so this asks GET_PED_IN_VEHICLE_SEAT instead: it does
 * `inc seat` and its lookup (0x2ff7880) accepts index 0..15, hence seat -1..14. NOT proven identical: the
 * native reads the array 0x40 further on in the same struct. It is the stricter-or-equal stand-in by name. */
static int fw_vehicle_ok(FwCtx* c, FxEntity veh)
{
	if (!fw_is_vehicle(veh) || !fw_ambient(veh)) return 0;
	fw_ctx_more(c);
	for (int seat = -1; seat < 15; ++seat) {
		uint64_t args[3] = {veh.slot[0], veh.slot[1], (uint32_t)seat}, out[4];
		fx_native(FW_GET_PED_IN_VEHICLE_SEAT, args, 3, out);
		FxEntity ped = fw_entity(out);
		if (!fx_valid(ped)) continue;
		if (fw_same(ped, c->player) || (fx_valid(c->skip_ped) && fw_same(ped, c->skip_ped))) return 0;
		if (!fw_ambient(ped)) return 0;
	}
	return 1;
}

/* v0.6 FUN_0016c56f(x, y, z, &entity, wake): FW_N_VEH_WAKE(entity) when wake, then
 * SET_ENTITY_VELOCITY {e0, e1, x|y, z} (0x6c5c4..0x6c5de: x at +0x10, y at +0x14, z at +0x18, 0 at +0x1c). */
static void fw_set_velocity(FxEntity e, float x, float y, float z, int wake)
{
	uint64_t out[4];
	if (wake) {
		uint64_t entity[2] = {e.slot[0], e.slot[1]};
		fx_native(FW_N_VEH_WAKE, entity, 2, out);
	}
	uint64_t args[4] = {e.slot[0], e.slot[1], fx_xy(x, y), fx_float(z)};
	fx_native(FW_SET_ENTITY_VELOCITY, args, 4, out);
}

static float fw_radius(float cap)
{
	float r = (float)g_funNearbyRadius;
	if (r < 0.0f) r = 0.0f;
	return r < cap ? r : cap; /* v0.6 0x32556: min(slider, cap) */
}

/* ---- vehicle commands ------------------------------------------------------------------------------------ */

int fun_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	if (page != FUN_MENU_NEARBY_PAGE || action != 45 || arg < 11 || arg > 14) return 0;
	/* v0.6 0xab918 posts an argument. Keep one pending command without losing
	 * it if the pad and the script hook run concurrently. */
	int32_t empty = 0;
	return __atomic_compare_exchange_n(&s_cmd_pending, &empty, arg, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

int fun_effects_busy(void)
{
	return __atomic_load_n(&s_cmd_pending, __ATOMIC_ACQUIRE) != 0 || s_cmd_mode != 0;
}

static void fw_cmd_apply(int mode, FxEntity veh)
{
	uint64_t out[4];
	switch (mode) {
	case 7: { /* 0x32cff Launch: x, y = rand(9) - 4.0; z = rand(10) + 16.0 (table 0xd4670[1], single command) */
		float x = (float)fw_rand(9) - 4.0f;
		float y = (float)fw_rand(9) - 4.0f;
		float z = (float)fw_rand(10) + 16.0f;
		fw_set_velocity(veh, x, y, z, 1);
		return;
	}
	case 8: { /* 0x32d8f Kill engines: {veh, veh, 0}, 3 slots */
		uint64_t args[3] = {veh.slot[0], veh.slot[1], 0};
		fx_native(FW_N_VEH_ENGINE, args, 3, out);
		return;
	}
	case 9: { /* 0x32b40 Burst tyres: slots 2..5 are .rodata 0xd3c20 = {0x85be39be, 1.0f, 1, 0}, 6..8 zero */
		uint64_t args[9] = {veh.slot[0], veh.slot[1], FWV_TYRE_HASH, fx_float(1.0f), 1, 0, 0, 0, 0};
		fx_native(FW_N_VEH_TYRES, args, 9, out);
		return;
	}
	default: { /* 0x32c8d Car alarms: {veh, veh}, 2 slots */
		uint64_t args[2] = {veh.slot[0], veh.slot[1]};
		fx_native(FW_N_VEH_ALARM, args, 2, out);
		return;
	}
	}
}

static void fw_commands(FwCtx* c)
{
	int32_t pending = s_cmd_mode ? 0 : __atomic_exchange_n(&s_cmd_pending, 0, __ATOMIC_ACQ_REL);
	if (pending) {
		s_cmd_mode = pending - 4;
		/* 0x32513: modes 8 and 9 are in mask 0x340 -> 100 m; modes 7 and 10 take .rodata 0xd4948[0] = 300 m */
		float cap = (s_cmd_mode == 8 || s_cmd_mode == 9) ? 100.0f : 300.0f;
		s_cmd_n = fx_nearby_vehicles(fw_radius(cap), s_cmd_list, FW_MAX);
		if (s_cmd_n > FW_MAX) s_cmd_n = FW_MAX;
		if (s_cmd_n < 0) s_cmd_n = 0;
		s_cmd_next = s_cmd_done = 0;
		s_cmd_start = s_tick;
	}
	if (!s_cmd_mode) return;
	/* 0x32578..0x3258c: mask 0x340 -> at most 8 changed entities, otherwise 32 for modes 7 and 10 */
	int max = (s_cmd_mode == 8 || s_cmd_mode == 9) ? 8 : 32;
	int budget = FW_CMD_BUDGET;
	while (s_cmd_next < s_cmd_n && budget && c->checks && s_cmd_done < max) {
		FxEntity veh = s_cmd_list[s_cmd_next++];
		if (!fx_valid(veh) || fw_own_vehicle(c, veh)) continue;
		--c->checks;
		if (!fw_vehicle_ok(c, veh)) continue;
		fw_cmd_apply(s_cmd_mode, veh);
		++s_cmd_done;
		--budget;
	}
	if (s_cmd_next >= s_cmd_n || s_cmd_done >= max || s_tick - s_cmd_start > FW_CMD_TIMEOUT) {
		/* v0.6 line 1322: FUN_0015c645(changed == 0 ? 6 : 3) */
		if (s_cmd_done)
			fx_sound_ok();
		else
			fx_sound_fail();
		s_cmd_mode = 0;
		s_cmd_n = 0;
	}
}

/* ---- Disco lights (v0.6 DAT_00255b30, lines 1808..1995) ---------------------------------------------------- */

static void fw_disco(void)
{
	int on = g_funDiscoLights != 0;
	uint64_t out[4];
	for (int i = 0; i < FW_DISCO_SLOTS; ++i) {
		if (!fx_valid(s_disco[i])) continue;
		if (on && ((s_tick ^ (uint32_t)i) & 7)) continue; /* 0x3414b: `xor eax,r12d ; test al,7` */
		int alive = (on || s_disco_written[i]) && fw_is_vehicle(s_disco[i]);
		if (alive) {
			/* 0x3416d: on -> 1 + bit 3 of the tick, off -> 0; {veh, veh, state}, 3 slots */
			uint64_t args[3] = {s_disco[i].slot[0], s_disco[i].slot[1], on ? ((s_tick >> 3) & 1) + 1 : 0};
			fx_native(FW_N_VEH_LIGHTS, args, 3, out);
		}
		if (on && alive) {
			s_disco_written[i] = 1;
			continue;
		}
		s_disco[i] = (FxEntity){{0, 0}};
		s_disco_written[i] = 0;
	}
	if (!on || s_tick % 10) return; /* line 1919: one adoption attempt every 10 ticks */
	int slot = -1;
	for (int i = 0; i < FW_DISCO_SLOTS && slot < 0; ++i)
		if (!fx_valid(s_disco[i])) slot = i;
	if (slot < 0) return;
	FxEntity near[FW_MAX];
	int n = fx_nearby_vehicles(fw_radius(300.0f), near, FW_MAX); /* line 1927: min(slider, 300) */
	for (int i = 0; i < n && i < FW_MAX; ++i) {
		int tracked = 0;
		if (!fx_valid(near[i])) continue;
		for (int k = 0; k < FW_DISCO_SLOTS; ++k) tracked |= fw_same(near[i], s_disco[k]);
		if (tracked) continue;
		s_disco[slot] = near[i];
		return;
	}
}

/* ---- Magnet mode / Crazy traffic (v0.6 DAT_00255cb0 / DAT_00255cac, lines 1996..2130) ----------------------- */

static void fw_field(FwCtx* c)
{
	int magnet = g_funMagnetMode != 0, crazy = g_funCrazyTraffic != 0;
	uint64_t out[4];
	int mask = magnet | (crazy << 1);
	if (!mask) return;
	if (s_field_on != mask || s_tick - s_field_scan >= FW_FIELD_SCAN) {
		/* 0x34737 / 0x3476b: magnet reaches 30 m (900.0), crazy 150 m (22500.0) */
		s_field_n = fx_nearby_vehicles(crazy ? 150.0f : 30.0f, s_field, FW_MAX);
		if (s_field_n > FW_MAX) s_field_n = FW_MAX;
		if (s_field_n < 0) s_field_n = 0;
		/* Preserve rotation across scans; resetting to zero starves farther candidates. */
		if (s_field_cur >= s_field_n) s_field_cur = 0;
		s_field_scan = s_tick;
		s_field_on = mask;
	}
	if (s_tick % FW_FIELD_PERIOD || !s_field_n) return;
	fw_ctx_more(c);
	FxVec3 own = {0.0f, 0.0f, 0.0f};
	if (magnet && fx_valid(c->player_veh)) {
		/* 0x3463a: GET_ENTITY_SPEED_VECTOR {veh, veh, 0}, 3 slots, of the player's own vehicle */
		uint64_t args[3] = {c->player_veh.slot[0], c->player_veh.slot[1], 0};
		fx_native(FW_GET_ENTITY_SPEED_VECTOR, args, 3, out);
		own = fx_vec3(out);
	}
	int look = s_field_n < FW_FIELD_LOOK ? s_field_n : FW_FIELD_LOOK;
	for (int seen = 0; seen < look && c->checks; ++seen) {
		int i = s_field_cur;
		s_field_cur = (s_field_cur + 1) % s_field_n;
		FxEntity veh = s_field[i];
		FxVec3 at;
		if (!fx_valid(veh) || fw_own_vehicle(c, veh)) continue;
		if (!fx_coords(veh, &at)) continue;
		float dx = at.x - c->pos.x, dy = at.y - c->pos.y, dz = at.z - c->pos.z;
		float square = dz * dz + dx * dx + dy * dy;
		int pull = magnet && square < 900.0f;
		if (!pull && !(crazy && square < 22500.0f)) continue;
		/* The scan caches handles only, not eligibility: the vehicle may now
		 * be gone or a protected ped may have got in since the previous pass. */
		--c->checks;
		if (!fw_vehicle_ok(c, veh)) continue;
		if (pull) {
			/* 0x3482c..0x348cb: dist = sqrt(d2) + 0.01; strength = clamp((dist - 5) * 1.2, 0, 25);
			 * velocity = own vehicle velocity - strength * unit(delta); +1.0 on z beyond 8 m */
			float dist = __builtin_sqrtf(square) + 0.01f;
			float strength = (dist - 5.0f) * 1.2f;
			if (strength > 25.0f) strength = 25.0f;
			if (strength < 0.0f) strength = 0.0f;
			float lift = dist > 8.0f ? 1.0f : 0.0f;
			fw_set_velocity(veh, own.x - strength * (dx / dist), own.y - strength * (dy / dist),
			                lift + (own.z - strength * (dz / dist)), 1);
			continue;
		}
		/* 0x347e7: crazy traffic only touches a vehicle whose first seat is taken */
		uint64_t seat[3] = {veh.slot[0], veh.slot[1], (uint32_t)-1};
		fx_native(FW_GET_PED_IN_VEHICLE_SEAT, seat, 3, out);
		if (!fx_valid(fw_entity(out))) continue;
		/* FUN_0016c9b8 / 0x348e4: only between 3 and 50 m/s; FUN_0016ca09: velocity += 3.0 * forward */
		uint64_t entity[2] = {veh.slot[0], veh.slot[1]};
		fx_native(FW_GET_ENTITY_SPEED, entity, 2, out);
		float speed = fw_result_float(out);
		if (!(speed > 3.0f && speed < 50.0f)) continue;
		uint64_t vel_args[3] = {veh.slot[0], veh.slot[1], 0};
		fx_native(FW_GET_ENTITY_SPEED_VECTOR, vel_args, 3, out);
		FxVec3 vel = fx_vec3(out);
		fx_native(FW_GET_ENTITY_FORWARD_VECTOR, entity, 2, out);
		FxVec3 fwd = fx_vec3(out);
		fw_set_velocity(veh, fwd.x * 3.0f + vel.x, fwd.y * 3.0f + vel.y, fwd.z * 3.0f + vel.z, 0);
	}
}

/* ---- Drunk mode (v0.6 DAT_002559d8, 0x33566..0x337a1) ------------------------------------------------------- */

static void fw_drunk(FwCtx* c)
{
	int on = g_funDrunkMode != 0;
	uint32_t want = on ? FWV_DRUNK_SHAKE : 0;
	uint64_t out[4];
	if (s_drunk_shake && want != s_drunk_shake) { /* 0x33599: stop the shake, {1} */
		uint64_t args[1] = {1};
		fx_native(FW_N_SHAKE_STOP, args, 1, out);
	}
	if (on && (s_drunk_shake != FWV_DRUNK_SHAKE || (int32_t)(s_tick - s_drunk_shake_next) >= 0)) {
		s_drunk_shake_next = s_tick + 30;
		fx_native(FW_N_SHAKE_ACTIVE, 0, 0, out);
		if (s_drunk_shake != FWV_DRUNK_SHAKE || !(out[0] & 1)) { /* 0x3361d: {hash, 1.0f} */
			uint64_t args[2] = {FWV_DRUNK_SHAKE, fx_float(1.0f)};
			fx_native(FW_N_SHAKE_START, args, 2, out);
		}
	}
	s_drunk_shake = want;

	int apply = on != s_drunk_prev || (on && s_tick % 150 == 0); /* 0x3365d: re-assert every 150 ticks */
	if (!apply) return;
	if (on != s_drunk_prev) {
		/* 0x33686 -> DAT_0023ff2c, consumed by the postfx block at 0x4fef. */
		if (on) {
			uint64_t hash[1] = {FWV_DRUNK_POSTFX}, level[1] = {fx_float(1.0f)};
			fx_native(FW_N_POSTFX_SET, hash, 1, out);
			fx_native(FW_N_POSTFX_LEVEL, level, 1, out);
		} else if (s_drunk_postfx_owned) {
			fx_native(FW_N_POSTFX_CLEAR, 0, 0, out);
		}
		s_drunk_postfx_owned = on;
	}
	/* 0x336bb: {ped, ped, on, on ? 1.0f : 0}, 4 slots */
	uint64_t args[4] = {c->player.slot[0], c->player.slot[1], on ? 1u : 0u, on ? fx_float(1.0f) : 0};
	fx_native(FW_N_PED_DRUNK, args, 4, out);
	s_drunk_prev = on;
}

void fun_effects_postfx_override(void)
{
	s_drunk_postfx_owned = 0;
}

void fun_effects_set_menu_slow(int active)
{
	s_menu_slow = active != 0;
}


/* ---- Slow motion (v0.6 DAT_0024ea68, giant per-frame function 0xac5c..0xacd7) ------------------------------- */

static void fw_slow_motion(void)
{
	/* .rodata 0xfb700: {1.0, 0.75, 0.5, 0.25} for the options Off / 75% / 50% / 25% (.data.rel.ro 0xc7660) */
	static const float kScale[4] = {1.0f, 0.75f, 0.5f, 0.25f};
	int choice = g_funSlowMotion;
	if (choice < 0 || choice > 3) choice = 0; /* 0xac5c..0xac70 */
	if (s_menu_slow) choice = 3; /* v0.6 0xac76..0xac91: override while the menu is visible */
	if (choice == s_slow_last && !(choice && s_tick % 30 == 0)) return;
	uint64_t args[1] = {fx_float(kScale[choice])}, out[4];
	fx_native(FW_TIME_SCALE, args, 1, out);
	s_slow_last = choice;
}

/* ---- Light aura + Aura range (v0.6 DAT_00282c48 / DAT_0021a068, FUN_00199239 0x99927..0x99a53) --------------- */

static void fw_aura(const FwCtx* c)
{
	/* .rodata 0x10234b: White, Red, Blue, Green as r, g, b bytes */
	static const uint8_t kRgb[4][3] = {{255, 255, 255}, {255, 40, 40}, {40, 80, 255}, {40, 255, 80}};
	int aura = g_funLightAura;
	uint32_t t = s_tick, rgb[3];
	if (aura < 1 || aura > 7) return;
	if (aura == 6 && !(t & 8)) return; /* Strobe: white, dark while bit 3 of the tick is clear */
	if (aura == 5) {
		/* Rainbow, FUN_0019bb39: three triangle waves of period 180, 60 ticks apart */
		for (uint32_t k = 0; k < 3; ++k) {
			uint32_t m = (t + 60 * k) % 180;
			uint32_t u = m < 90 ? m : 180 - m;
			rgb[k] = ((u * 255) & 0xffff) / 90;
		}
	} else {
		uint32_t i = aura == 6 ? 0 : aura == 7 ? ((t >> 3) & 1) + 1 : (uint32_t)aura - 1; /* Police: red / blue */
		rgb[0] = kRgb[i][0];
		rgb[1] = kRgb[i][1];
		rgb[2] = kRgb[i][2];
	}
	/* v0.6 places the light at the ped matrix point (0, 0, 0.5) (FUN_0015b296); fx.h has no matrix, so this is
	 * GET_ENTITY_COORDS + 0.5 m world up, the same point for an upright ped. */
	uint64_t args[7] = {fx_xy(c->pos.x, c->pos.y), fx_float(c->pos.z + 0.5f), rgb[0], rgb[1], rgb[2],
	                    fx_float((float)g_funAuraRange), fx_float(4.0f)};
	uint64_t out[4];
	fx_native(FW_N_LIGHT, args, 7, out);
}

/* ---- entry points ------------------------------------------------------------------------------------------ */

/* fw_tick(write_time): the time scale is written only when write_time is set. The runtime
 * calls fun_effects_tick_without_time(); self_effects.c is the single time-scale writer
 * (shared Self/Fun preset plus the ESP menu override). fun_effects_tick() stays for the
 * standalone Fun host tests. */
static void fw_tick(int write_time)
{
	FwCtx c = {.checks = FW_CHECKS, .more = 0};
	++s_tick;
	if (write_time) fw_slow_motion();
	if (!g_funCrazyTraffic && !g_funMagnetMode) s_field_n = s_field_on = 0;
	int disco = 0;
	for (int i = 0; i < FW_DISCO_SLOTS; ++i) disco |= fx_valid(s_disco[i]);
	if (!fun_effects_busy() && !g_funDiscoLights && !disco && !g_funMagnetMode && !g_funCrazyTraffic &&
	    !g_funDrunkMode && !s_drunk_prev && !s_drunk_shake && !g_funLightAura)
		return;
	/* v0.6 0x31239: no player ped or no coords -> no entity effects. */
	if (!fx_player(&c.player) || !fx_coords(c.player, &c.pos)) return;
	fw_commands(&c);
	fw_disco();
	fw_field(&c);
	fw_drunk(&c);
	fw_aura(&c);
}

void fun_effects_tick(void) { fw_tick(1); }
void fun_effects_tick_without_time(void) { fw_tick(0); }

void fun_effects_reset(void)
{
	s_tick = 0;
	s_rng = FWV_RNG_SEED;
	__atomic_store_n(&s_cmd_pending, 0, __ATOMIC_RELAXED);
	s_cmd_mode = s_cmd_n = s_cmd_next = s_cmd_done = 0;
	s_cmd_start = 0;
	s_field_n = s_field_cur = s_field_on = 0;
	s_field_scan = 0;
	for (int i = 0; i < FW_DISCO_SLOTS; ++i) {
		s_disco[i] = (FxEntity){{0, 0}};
		s_disco_written[i] = 0;
	}
	s_drunk_shake = s_drunk_shake_next = 0;
	s_drunk_prev = s_drunk_postfx_owned = 0;
	s_slow_last = s_menu_slow = 0;
}
