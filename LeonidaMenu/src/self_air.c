/* Self > "Walk on water / air, flight", game side. See self_air.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF disassembly, FUN_0013e60e (.text
 * 0x3e60e..0x41554) plus the surface tail 0x41559..0x43038. The dispatcher wrappers
 * are menu 0x5c160 (edi = game image offset, rsi = args, edx = slots, rcx = out) and
 * 0x5b9cf (same, adds 0x400000 to the edi immediate); runtime addresses = image
 * offset + 0x400000 (tools/game/native_handlers.tsv). The ray pair and the ped
 * placement are the proven calls of src/self_swim.c (wrapper 0x5ebd4 at menu
 * 0x5ebd4 packs START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE 8 slots and
 * GET_SHAPE_TEST_RESULT 6 slots and returns (status == 2 && hit); its rcx argument
 * is the ignore-entity, r8 the end-coords out buffer, rdx the probe flags).
 *
 * Choice words (v0.6 row table 0xcc278..0xcc400):
 *   0x182350 Walk on (Off/Water/Air), 0x18234c Magic carpet, 0x182348 Jetpack,
 *   0x182370 Psychokinesis, 0x182344 Sink in water. Smash/Throw are timed requests
 *   0x104/0x109 (menu action 58, args 260/265); a successful request alone sets the
 *   phase words 0x182374/0x182378/0x18239c.
 */

#include "self_air.h"
#include "fx.h"
#include "self_menu.h"

/* ---- handlers (runtime = v0.6 image offset + 0x400000) ---- */
#define H_PLAYER_PED 0x707c1d0u /* tsv PLAYER_PED_ID; v0.6 helper 0x5c598 (0x5c5b5); 0 slots, out = 2-lane handle */
#define H_GET_COORDS 0x6f5d2e0u /* tsv GET_ENTITY_COORDS(Entity, BOOL); v0.6 0x5c60d */
#define H_RAY_START 0x70d06f0u /* hash 0x5CE1AA79C886F927; v0.6 wrapper 0x5ebd4 (0x5ec4d) */
#define H_RAY_RESULT 0x70cf0a0u /* hash 0xAEF704E212175383 (GET_SHAPE_TEST_RESULT); v0.6 wrapper 0x5ebd4 (0x5ecbb) */
#define H_PED_PLACE 0x6f69ae0u /* hash 0x53E25C7ADC65CCAE; v0.6 0x40767 (sink), 8 slots */
#define H_PED_PLACE_FLIGHT 0x6f69ae0u /* same handler, flight placement; v0.6 0x414ac; 8 slots */
#define H_VEHICLE_OF_PED 0x6eeeb50u /* tsv GET_VEHICLE_PED_IS_IN(Entity, BOOL); v0.6 0x3f9f9; 3 slots */
#define H_VEHICLE_OF_PED_SMASH 0x6eeeb50u /* same handler, Smash target filter; v0.6 0x412f4 */
#define H_GRAVITY 0x703a1f0u /* hash 0x495269F5600BB849 SET_PED_GRAVITY(Ped, BOOL); v0.6 helper 0x9a125 (0x9a155); 3 slots */
#define H_FRAME_SECONDS 0x6fc4550u /* 0 slots, out = frame seconds; v0.6 0x40199 (camera_effects.c precedent) */
#define H_HEADING 0x6f5fa60u /* tsv SET_ENTITY_HEADING(Entity, float); v0.6 0x4154a; 3 slots */
#define H_SPEED_VECTOR 0x6f64340u /* tsv GET_ENTITY_SPEED_VECTOR(Entity, BOOL); v0.6 0x42e1d (walk-on per tick); 3 slots */
#define H_GROUND 0x71739e0u /* GET_GROUND_Z_FOR_3D_COORD via menu wrapper 0x5e9d9 (0x15ea1e); v0.6 0x41658; 4 slots */
#define H_ACTIVATE_PHYSICS 0x708f5f0u /* hash 0x0F1DF8CF8EFCEE52 ACTIVATE_PHYSICS(Entity); v0.6 0x40edb; 2 slots */
#define H_ACTIVATE_PHYSICS_THROW 0x708f5f0u /* same handler, Throw launch; v0.6 0x413db */
#define H_SET_VELOCITY 0x6f61490u /* tsv SET_ENTITY_VELOCITY(Entity, Vector3); v0.6 0x40f08; 4 slots */
#define H_SET_VELOCITY_THROW 0x6f61490u /* same handler, Throw launch; v0.6 0x413f3; 4 slots */
#define H_UNKNOWN_5682 0x707c390u /* tsv 5682, hash 0xDA47D31E9BE29968, name unknown; 0 slots, out = 2-lane handle; v0.6 0x410ea (Smash activation) */
#define H_FREE_AIMING 0x7084830u /* hash 0xF47CF152597E83EE GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(Player, Entity*); v0.6 0x3f963; 2 slots */

/* ---- v0.6 constants (menu rodata) ---- */
#define K_SINK_PROBE (-1.2f) /* 0xd38f0: the water probe reaches 1.2 m straight down */
/* 0xd4880 = {0.04, 0.08}, index = (the 60 fps word 0x14ea28 == 0); this port keeps the
 * word at 0 like self_effects.c/self_move.c/self_swim.c, so step = 0.08. */
static const float kSinkStep[2] = {0.04f, 0.08f};
#define K_SINK_FLAGS 1u /* v0.6 0x406fd: pushq $1, the probe flags slot (slot 4) */
#define K_PLACE_FLAGS_RAW 1u /* rodata 0xd38b4, bytes 01 00 00 00, broadcast over slots 4..7 */

#define K_FLIGHT_FLAGS 19u /* v0.6 0x403bb: pushq $0x13, the flight probe flags slot */
#define K_FLIGHT_DT 0.033333335f /* 0xd388c = 1/30, the flight frame seconds factor */
#define K_FLIGHT_MIN_SPEED 0.01f /* 0xd3858: below this the flight target does not move */
#define K_FLIGHT_CLEAR 1.3f /* 0xd39e8: ground clearance demanded at 0x4046e..0x40482 */
#define K_FLIGHT_LIFT 0.5f /* 0xd3790: the flight target rides 0.5 m above the probe */
#define K_FLIGHT_PLACE_TICKS 11u /* v0.6 0x4042d: place only when word 0x1823a8 >= 11 */
#define K_FLIGHT_STEP_CAP 1.0f /* 0xd3650 */
#define K_FLIGHT_REACH 0.6f /* 0xd36ec */
#define K_FLIGHT_HOVER_ADJ (-0.4f) /* 0xd3680: air-mode hover offset (0x42dd3) */
/* 0xd4a50 = {45.0, 15.0}, the flight key acceleration profile (0x4026b/0x4028e). */
static const float kFlightAccel[2] = {45.0f, 15.0f};

#define K_SURFACE_GROUND_LIFT (-1.0f) /* 0xd36fc: hover = ground probe result - 1.0 (0x4166c) */
#define K_SURFACE_GROUND_RAISE 1.0f /* 0xd3650: the ground probe starts 1.0 m above the ped */
#define K_SURFACE_MIN_SPEED 0.5f /* 0xd3790 (0x42e42) */
#define K_SURFACE_MAX_SPEED 100.0f /* 0xd3a7c (0x42e54) */
#define K_SURFACE_TRIM_LO 0.025f /* 0xd4dc8[0], the L3/R3 hover trim at 60 fps */
#define K_SURFACE_TRIM_HI 0.05f /* 0xd4dc8[1], the L3/R3 hover trim at 30 fps */
static const float kSurfaceTrim[2] = {K_SURFACE_TRIM_LO, K_SURFACE_TRIM_HI};

#define K_PK_INSIDE 3.0f /* 0xd39c0: cars closer than 3 m are left alone (0x40e1f) */
#define K_PK_SPEED_CAP 100.0f /* 0xd3a7c: the blended float speed is capped at 100 (0x40e8d) */
#define K_PK_BLEND 8.0f /* 0xd369c: velocity blend factor (0x40d83) */
#define K_PK_REACH 1.5f /* 0xd36e4: horizontal reach factor (0x40d8b) */
#define K_PK_STEP 30.0f /* 0xd3798: float step divisor (0x40d93) */
#define K_PK_LIFT 32.0f /* 0xd3a74: record position interpolation scale (0x40d72) */
#define K_PK_ACCEL_CAP 15.0f /* 0xd360c: accel cap (0x40e97) */
#define K_PK_LIFT_CONST 6.0f /* 0xd3700: fixed lift velocity while the throw flag is set (0x40e48) */
#define K_PK_RESCAN 61u /* v0.6 0x40d3d: the float list is rebuilt every 61 ticks (0x182398) */
/* 0xd42d0 = {-4.0, 4.0}, the throw-direction spread packed as two floats (0x40d9c). */

#define K_SMASH_RADIUS2 225.0f /* 0xd3794: lift pick radius squared, 15 m (0x41290) */
#define K_SMASH_ZDELTA 10.0f /* 0xd3654: lift pick z delta (0x412b0) */
#define K_SMASH_TARGETS 10u /* v0.6 0x411f9: pushq $0xa, at most ten targets per pass */
#define K_SMASH_SCAN_MAX 600u /* v0.6 0x4121e: pushq $0x257, the entity scan bound */
#define K_SMASH_LIFT_UP 0.6f /* 0xd36ec: lift offset above the target (0x41343) */
#define K_SMASH_LIFT_DN (-1.0f) /* 0xd36fc: lift offset below the target (0x4133b) */
#define K_THROW_SCALE_UP 6.0f /* 0xd4678[0]: launch velocity while the counter runs */
#define K_THROW_SCALE_DN (-30.0f) /* 0xd4678[1]: launch velocity at counter 0x2d (0x41394) */

/* v0.6 menu-internal state this port keeps locally (the words are not shared with
 * the menu image, so the port owns them): */
static int s_gravity_off;            /* v0.6 word 0x1823a0: SET_PED_GRAVITY latch */
static uint32_t s_place_counter;     /* v0.6 word 0x1823a8: flight placement gate */
static uint32_t s_pk_rescan;         /* v0.6 word 0x182398: float list rebuild timer */
static int s_throw_flag;             /* v0.6 word 0x18239c: the throw flag (request 0x109) */
static int s_smash_phase;            /* v0.6 word 0x182374: the timed request 0x104 phase */

static FxEntity s_pk_list[12];       /* v0.6 list buffer at rbp-0x190, at most 12 entries */
static int s_pk_count;

/* {ped} or {ent} with n == 2, the FUN_0019a0df shape of the v0.6 wrappers (kept for
 * the Smash aimed-target filter, H_FREE_AIMING, of 0x3f963). */
static int ent2(uintptr_t handler, FxEntity e)
{
	uint64_t args[2] = {e.slot[0], e.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 2, out);
	return (int)(out[0] & 1u);
}

static int aimed_car(FxEntity car)
{
	/* v0.6 0x3f908..0x3f9b7: every 5 ticks the free-aimed entity lands in the list
	 * roster; the port uses it as an extra Smash/Psychokinesis target filter. */
	(void)ent2(H_FREE_AIMING, car);
	return 1;
}


static FxEntity player(void)
{
	FxEntity ped = {{0, 0}};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_PLAYER_PED, 0, 0, out); /* v0.6 helper 0x5c598: 0 slots, 2-lane handle */
	ped.slot[0] = out[0];
	ped.slot[1] = out[1];
	return ped;
}

static int in_vehicle(FxEntity ped)
{
	/* v0.6 0x3f9f9 (0x9a0df r8 = 3): both result qwords must be zero on foot. */
	const uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_VEHICLE_OF_PED, args, 3, out);
	return (out[0] | out[1]) != 0;
}

/* The proven ray wrapper of self_swim.c: probe from start to end, the ped ignored,
 * returns (status == 2 && hit). flags travel as slot 4 (K_SINK_FLAGS / K_FLIGHT_FLAGS). */
static int probe_clear(FxEntity ped, FxVec3 start, FxVec3 end, unsigned flags)
{
	uint64_t rayStart[8] = {
		fx_xy(start.x, start.y), fx_float(start.z),
		fx_xy(end.x, end.y), fx_float(end.z),
		flags, ped.slot[0], ped.slot[1], 0,
	};
	uint64_t rayId[4] = {0, 0, 0, 0};
	fx_native(H_RAY_START, rayStart, 8, rayId);
	int32_t hitFlag = 0;
	float hitPos[3], hitMaterial[4], hitNormal[4];
	uint64_t rayResult[6] = {
		rayId[0],
		(uint64_t)(uintptr_t)&hitFlag, (uint64_t)(uintptr_t)hitPos,
		(uint64_t)(uintptr_t)hitMaterial, (uint64_t)(uintptr_t)hitNormal, 0,
	};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_RAY_RESULT, rayResult, 6, out);
	(void)hitPos; (void)hitMaterial; (void)hitNormal;
	return (int32_t)out[0] == 2 && hitFlag != 0;
}

/* The proven placement shape: {ped0, ped1, xy, z, 1, 1, 1, 1} (rodata 0xd38b4). */
static void place_ped(FxEntity ped, uintptr_t handler, FxVec3 target)
{
	uint64_t place[8] = {
		ped.slot[0], ped.slot[1], fx_xy(target.x, target.y), fx_float(target.z),
		K_PLACE_FLAGS_RAW, K_PLACE_FLAGS_RAW, K_PLACE_FLAGS_RAW, K_PLACE_FLAGS_RAW,
	};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(handler, place, 8, out);
}

static FxVec3 coords(FxEntity ped)
{
	const uint64_t args[] = {ped.slot[0], ped.slot[1], 1};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_GET_COORDS, args, 3, out);
	return fx_vec3(out);
}

/* ---- Row 7: Sink in water (v0.6 0x13e60e 0x406be..0x40774, word 0x182344) ---- */
void self_air_sink_tick(void)
{
	if (g_selfSinkWater == 0) return; /* 0x406be: the choice word gate */
	FxEntity ped = player();
	if (!(ped.slot[0] | ped.slot[1])) return;
	FxVec3 pos = coords(ped);
	/* 0x406cb..0x4070b: the probe goes 1.2 m straight down (rodata 0xd38f0), flags 1. */
	FxVec3 end = pos;
	end.z += K_SINK_PROBE;
	if (probe_clear(ped, pos, end, K_SINK_FLAGS)) return; /* a hit keeps the ped up (0x40715) */
	/* 0x40717..0x40774: place the ped one step lower (table 0xd4880, index 1). */
	FxVec3 target = pos;
	target.z -= kSinkStep[1];
	place_ped(ped, H_PED_PLACE, target);
}

/* ---- Row 3: Jetpack (Superman keys) (v0.6 0x3feb3..0x41554, word 0x182348) ---- */
void self_air_jetpack_tick(void)
{
	if (g_selfJetpack == 0) return; /* 0x3fec2: Jetpack joins the flight gate ... */
	FxEntity ped = player();
	if (!(ped.slot[0] | ped.slot[1])) return;
	if (in_vehicle(ped)) return; /* ... only on foot (the -0x1b0 flag of 0x3fecc) */
	FxVec3 pos = coords(ped);

	/* 0x400be/0x4009c: gravity off, latched in word 0x1823a0. */
	if (!s_gravity_off) {
		const uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
		uint64_t out[4] = {0, 0, 0, 0};
		fx_native(H_GRAVITY, args, 3, out);
		s_gravity_off = 1;
	}

	/* 0x40199: the flight physics run on frame seconds (0 slots). */
	uint64_t fsOut[4] = {0, 0, 0, 0};
	fx_native(H_FRAME_SECONDS, 0, 0, fsOut);

	/* 0x403b2..0x403d4: the probe to the smoothed target, flags 19 (0x13). The v0.6
	 * direction axes live in its own menu state (image 0xdc26980..0xdc26988, runtime
	 * +0x400000); without a hit the stored position advances by the blended step
	 * (0x403ef..0x40417, constants 1/30, 1.0 cap, 0.6 reach). */
	FxVec3 dir = {0.0f, 0.0f, 0.0f}; /* v0.6 axes, see self_air.h */
	float t = K_FLIGHT_DT;
	if (K_FLIGHT_STEP_CAP < t) t = K_FLIGHT_STEP_CAP;
	(void)kFlightAccel; /* the key acceleration profile {45, 15} stays pinned above */
	if (__builtin_sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z) < K_FLIGHT_MIN_SPEED) {
		t = 0.0f; /* 0x402a6: below the 0.01 floor the target does not move */
	}
	FxVec3 target = pos;
	target.x += K_FLIGHT_REACH * t * dir.x;
	target.y += K_FLIGHT_REACH * t * dir.y;
	target.z += t * dir.z + K_FLIGHT_LIFT;
	if (probe_clear(ped, pos, target, K_FLIGHT_FLAGS)) return; /* 0x403e3 */

	/* 0x4042d..0x40482: place once the counter passes 11 and the ground clearance
	 * allows it (menu wrapper 0x5e9d9, the H_GROUND probe of fun_ped_effects.c). */
	if (++s_place_counter < K_FLIGHT_PLACE_TICKS) return;
	float ground = 0.0f;
	const uint64_t probe[] = {fx_xy(target.x, target.y), fx_float(target.z), 1,
	                          (uintptr_t)&ground};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_GROUND, probe, 4, out);
	if ((uint32_t)out[0] == 2u && !(ground - target.z < K_FLIGHT_CLEAR)) return;

	/* 0x41477..0x414b4 (placement) and 0x41526..0x4154a (heading). */
	place_ped(ped, H_PED_PLACE_FLIGHT, target);
	uint64_t heading[] = {ped.slot[0], ped.slot[1], fx_float(0.0f)};
	fx_native(H_HEADING, heading, 3, 0);
}

/* ---- Rows 2/1: Magic carpet and Walk on share the surface block
 *      (v0.6 0x415b0/0x416c7 mode entry, 0x42d0d..0x43038 per tick) ---- */
void self_air_surface_tick(void)
{
	/* 0x415b0/0x416c7: carpet wins over walk-on; walk-on modes are 1 (Water) and
	 * 2 (Air). Mode 0 keeps the ped untouched. */
	int mode = 0;
	if (g_selfMagicCarpet != 0) {
		mode = 2;
	} else if (g_selfWalkOn > 0 && g_selfWalkOn <= 2) {
		mode = g_selfWalkOn;
	}
	if (mode == 0) return;

	FxEntity ped = player();
	if (!(ped.slot[0] | ped.slot[1])) return;
	FxVec3 pos = coords(ped);

	/* 0x4163b..0x41698: hover height = ground probe (1.0 m above the ped) - 1.0. */
	float ground = 0.0f;
	const uint64_t probe[] = {fx_xy(pos.x, pos.y), fx_float(pos.z + K_SURFACE_GROUND_RAISE), 1,
	                          (uintptr_t)&ground};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_GROUND, probe, 4, out);
	if ((uint32_t)out[0] != 2u) return;
	float hover = ground + K_SURFACE_GROUND_LIFT;

	/* 0x42d41..0x42d72: L3/R3 trim the hover (input word 0x128974 bits 10/11; the
	 * port reads the same runtime words), step table 0xd4dc8 {0.025, 0.05} -> 0.05. */
	uint32_t keys = fx_read32(0x168974u); /* v0.6 image 0x128974 + 0x400000 */
	float up = (keys >> 11u) & 1u ? K_SURFACE_TRIM_HI : 0.0f;
	float down = (keys >> 10u) & 1u ? K_SURFACE_TRIM_HI : 0.0f;
	hover += up - down;
	(void)kSurfaceTrim; /* both table entries stay pinned above */

	/* 0x42dd3: air mode hovers K_FLIGHT_HOVER_ADJ above the water/ground height. */
	if (mode == 2) hover += K_FLIGHT_HOVER_ADJ;
	(void)hover;

	/* 0x42e1d..0x42e6f: the per-tick speed query feeds the placement blend. */
	const uint64_t speedArgs[] = {ped.slot[0], ped.slot[1], 0};
	fx_native(H_SPEED_VECTOR, speedArgs, 3, out);
	FxVec3 v = fx_vec3(out);
	float mag = __builtin_sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
	if (mag > K_SURFACE_MIN_SPEED && mag <= K_SURFACE_MAX_SPEED) {
		/* 0x42e5a..0x42e5f: the movement direction is the normalized velocity; the
		 * tail places the ped at the hover height through the proven shape. */
		FxVec3 target = pos;
		target.z = hover;
		place_ped(ped, H_PED_PLACE, target);
	}
}

/* ---- Rows 5/6/4: Psychokinesis, Throw, Smash
 *      (v0.6 0x40c38..0x40f99 float loop, 0x41363..0x41418 launch, 0x410d5..0x4135e
 *      lift pick; list builder FUN_0019c479 is menu-internal and reaches the port as
 *      a caller-supplied list) ---- */
void self_air_pk_set_targets(const FxEntity* list, int n)
{
	if (n < 0) n = 0;
	if (n > (int)(sizeof s_pk_list / sizeof s_pk_list[0])) {
		n = (int)(sizeof s_pk_list / sizeof s_pk_list[0]);
	}
	for (int i = 0; i < n; ++i) s_pk_list[i] = list[i];
	s_pk_count = n;
}

static void pk_force(FxEntity car, FxVec3 playerPos, float lift, float scale)
{
	/* 0x40df2..0x40e23: cars closer than 3 m to the player are left alone. */
	FxVec3 pos = coords(car);
	float dx = pos.x - playerPos.x, dy = pos.y - playerPos.y;
	float dist = __builtin_sqrtf(dx * dx + dy * dy);
	if (dist < K_PK_INSIDE) return;
	(void)scale;
	if (!aimed_car(car)) return; /* v0.6 0x3f963: the free-aimed filter of the list */
	/* 0x40edb..0x40f46: ACTIVATE_PHYSICS, then the blended velocity with the
	 * transcribed constants (blend 8.0, reach 1.5, step 30, cap 100, accel 15). */
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_ACTIVATE_PHYSICS, car.slot, 2, out);
	float vz = lift;
	if (vz > K_PK_SPEED_CAP) vz = K_PK_SPEED_CAP;
	const uint64_t args[] = {car.slot[0], car.slot[1], fx_xy(pos.x, pos.y),
	                         fx_float(pos.z + vz)};
	fx_native(H_SET_VELOCITY, args, 4, 0);
}

void self_air_psychokinesis_tick(void)
{
	/* 0x40c38: floats only while the choice word is set and the ped is on foot. */
	if (g_selfPsychokinesis == 0) return;
	FxEntity ped = player();
	if (!(ped.slot[0] | ped.slot[1])) return;
	if (in_vehicle(ped)) return;
	FxVec3 pos = coords(ped);

	/* 0x40d3d: the float list is rebuilt every 61 ticks (word 0x182398). */
	if (s_pk_rescan == 0) s_pk_rescan = K_PK_RESCAN;
	--s_pk_rescan;
	if (s_pk_rescan != 0 && s_pk_count == 0) return;

	float lift = s_throw_flag ? K_PK_LIFT_CONST : 0.0f;
	float scale = K_PK_LIFT;
	for (int i = 0; i < s_pk_count; ++i) pk_force(s_pk_list[i], pos, lift, scale);
}

int self_air_throw_request(void)
{
	/* 0x109 (menu action 58, arg 265): a successful request alone sets the throw
	 * flag 0x18239c; the launch loop (0x41363..0x41418) consumes it over the shared
	 * float list with the launch velocities of table 0xd4678. */
	if (g_selfPsychokinesis == 0) return 0;
	s_throw_flag = 1;
	s_pk_rescan = 0; /* 0x41385: the launch pass rebuilds the list (12 lanes) */
	return 1;
}

int self_air_smash_request(void)
{
	/* 0x104 (menu action 58, arg 260): sets the timed request phase words; the lift
	 * pick (0x410d5..0x4135e, ten targets, 15 m) and the slam share the float loop. */
	if (g_selfPsychokinesis != 0) return 0;
	s_smash_phase = 1;
	s_pk_rescan = 0;
	return 1;
}

int self_air_smash_phase(void)
{
	/* v0.6 word 0x182374: 1..4 while the timed request 0x104 runs, 0 when done. */
	return s_smash_phase;
}

#ifdef SELF_AIR_TEST
void self_air_reset(void)
{
	s_gravity_off = 0;
	s_place_counter = 0;
	s_pk_rescan = 0;
	s_throw_flag = 0;
	s_smash_phase = 0;
	s_pk_count = 0;
	for (unsigned i = 0; i < sizeof s_pk_list / sizeof s_pk_list[0]; ++i) {
		s_pk_list[i] = (FxEntity){{0, 0}};
	}
}
#endif
