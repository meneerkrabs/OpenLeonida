/* Vehicle Menu subpage effects: v0.6 p42 (Paint), p81 (Extras), p90 (Spawn options), p110 (Stance & wheels).
 * See vehsub_effects.h for the evidence map. Every native below is called exactly as v0.6 calls it: the constant
 * is v0.6's image offset + 0x400000, the slot count is the one at the cited call site, and
 * parity/v06/actions/resolve_shape.py confirms each handler is a native reading that many slots. */
#include "vehsub_effects.h"
#include "vehsub_menu.h"
#include "vehsub_game.h"
#include "tables.h"  /* kVeh: the 327 vehicle rows, the same table v0.6 has at .rodata 0xf1e30 */
#include "globals.h" /* g_rgbR/G/B/Req/Zone, g_vsIdx, g_vsReq, g_frame: the open menu's own paint and spawn path */

/* .text 0x6a90: +400. Use the actual kVeh class byte (+0xd, bit 2),
 * not the entire table suffix after the first aircraft (also contains props). */
float vehsub_spawn_height(float z, unsigned flags, int indexed)
{
    return indexed && g_vsInside && g_vehsubAircraftAir && (flags & 5u) == 4u ? z + 400.f : z - .9f;
}

/* Natives, runtime handler = v0.6 constant + 0x400000. */
#define VEHSUB_NATIVE_VEHICLE_OF_PED UINT64_C(0x6eeeb50) /* 0x6aeeb50 @ .text 0x15500: GET_VEHICLE_PED_IS_IN (ped, includeLast), 3 slots -> Entity */
#define VEHSUB_NATIVE_SET_VELOCITY UINT64_C(0x6f61490)   /* 0x6b61490 @ FUN_0019c7ce 0x9c803: SET_ENTITY_VELOCITY (veh, 0, 0), 4 slots */
#define VEHSUB_NATIVE_FREEZE UINT64_C(0x6f641e0)         /* 0x6b641e0 @ 0x9c820: (veh, on, 0), 3 slots */
#define VEHSUB_NATIVE_IS_ON_FIRE UINT64_C(0x6f54230)     /* 0x6b54230 @ 0x9c84d: (veh), 2 slots -> byte */
#define VEHSUB_NATIVE_SET_ON_FIRE UINT64_C(0x6f54400)    /* 0x6b54400 @ 0x9c86a: (veh, 1.0f, 0), 5 slots */
#define VEHSUB_NATIVE_ENGINE_KEEP UINT64_C(0x71c2e80)    /* 0x6dc2e80 @ 0x9c903: (veh, on), 3 slots */
#define VEHSUB_NATIVE_ENGINE_FLAG UINT64_C(0x7196ba0)    /* 0x6d96ba0 @ 0x9c91b: (veh, on * 2), 3 slots */
#define VEHSUB_NATIVE_ENGINE_ON UINT64_C(0x719abf0)      /* 0x6d9abf0 @ 0x9c93c: SET_VEHICLE_ENGINE_ON (veh, 1, 1), 5 slots */
#define VEHSUB_NATIVE_ALPHA_RESET UINT64_C(0x6f5f860)    /* 0x6b5f860 @ 0x9c9b3: (veh), 2 slots */
#define VEHSUB_NATIVE_ALPHA UINT64_C(0x6f5ca20)          /* 0x6b5ca20 @ 0x9c985: (veh, alpha), 4 slots */
#define VEHSUB_NATIVE_SIREN UINT64_C(0x71954e0)          /* 0x6d954e0 @ 0x9c998: (veh, on, 0), 3 slots */
#define VEHSUB_NATIVE_SIREN_MUTE UINT64_C(0x71ade20)     /* 0x6dade20 @ 0x9c836: (veh, on, 0), 3 slots */
#define VEHSUB_NATIVE_INDICATOR UINT64_C(0x71b07f0)      /* 0x6db07f0 @ 0x9c88c and 0x9c8a2: (veh, side, on), 4 slots */
#define VEHSUB_NATIVE_SPEED_VECTOR UINT64_C(0x6f64340)   /* 0x6b64340 @ .text 0x421ce: GET_ENTITY_SPEED_VECTOR (veh, 0), 3 slots -> Vector3 */
#define VEHSUB_NATIVE_ITEM_REMOVE UINT64_C(0x71a0790)    /* 0x6da0790 @ .text 0x155c5: (veh, token), 3 slots */
#define VEHSUB_NATIVE_ITEM_ADD UINT64_C(0x7193a60)       /* 0x6d93a60 @ .text 0x155ff: (veh, token), 3 slots */

/* .text 0x41f22: v0.6 re-applies every "Car" toggle when frame % N == feature, N = 30 while menu BSS 0x14ea28
 * is 0 (its default) and 60 otherwise. */
#define VEHSUB_REFRESH_PERIOD 30
/* .text 0x13e24: a rainbow step waits 72 - 6 * speed frames. */
#define VEHSUB_RAINBOW_BASE 72
#define VEHSUB_RAINBOW_PER_SPEED 6
#define VEHSUB_RAINBOW_STEPS 141 /* gradient indices 0..140 */
/* .text 0x15498: the Finish pass runs 8 frames after the choice changed. */
#define VEHSUB_FINISH_REFRESH 9

/* Finish tokens: v0.6 .rodata 0xfaf20, seven finishes x three categories (category hashes at 0xfaf14), read as
 * tokens[finish * 3 + i] at .text 0x1559a..0x155f1. */
static const uint32_t kVehsubFinishCategories[3] = {0xc22b0bd3u, 0x1fd596cbu, 0xdd9e4400u};
static const uint32_t kVehsubFinishTokens[7][3] = {
    {0xfb76ceb1u, 0x6fdfbf3fu, 0xf33fd98eu}, /* Gloss */
    {0x11682522u, 0x642a68cau, 0xde2f9a81u}, /* Metallic */
    {0x630af3e6u, 0xf36e3644u, 0xfe2c6d59u}, /* Matte */
    {0xe3f888f4u, 0xcdc6cd1eu, 0x2cc959a4u}, /* Satin */
    {0x3ec79964u, 0x3afa0810u, 0x19a3fa89u}, /* Matte metallic */
    {0xb9fdd85au, 0x9edc4db3u, 0x14be0963u}, /* Satin metallic */
    {0xd7d4fabau, 0xe82e4e98u, 0x147395c8u}, /* Chrome */
};
/* Speed limiter, .text 0x42175..0x42256: limits in km/h (v0.6 .rodata 0x10227b) divided by 3.6 (0xd38c4); the
 * limiter acts above limit + 0.2 (0xd3808) and takes 0.25 (0xd4bc8) off per frame (0.5 when 0x14ea28 is set). */
static const uint8_t kVehsubLimitKmh[6] = {0, 30, 50, 80, 120, 160};
#define VEHSUB_LIMIT_KMH_PER_MS 3.6f
#define VEHSUB_LIMIT_MARGIN 0.2f
#define VEHSUB_LIMIT_STEP 0.25f
/* Classes the speed limiter leaves alone (.text 0x42152..0x4215e: class + 0xf1 must be above 0xfc). */
#define VEHSUB_LIMIT_SKIP_CLASS_LO 12
#define VEHSUB_LIMIT_SKIP_CLASS_HI 14

int32_t g_vehsubFxStatus;

/* ---- the "Car" toggles: FUN_0019c7ce feature by feature ---- */

typedef void (*VehsubApply)(FxEntity veh, int32_t value);

typedef struct VehsubFeature {
	const int32_t* value;
	VehsubApply apply;
	int feature; /* v0.6 array index at menu BSS 0x182480 + 4 * feature, also the periodic slot */
	FxEntity vehicle;
	int32_t applied;
} VehsubFeature;

/* FUN_0019b5d8(0x6b61490, veh, 0, 0, 4) and FUN_0019b5d8(0x6b641e0, veh, on, 0, 3): .text 0x9c7fa..0x9c825 */
static void vehsub_apply_freeze(FxEntity veh, int32_t value)
{
	uint64_t args[4] = {veh.slot[0], veh.slot[1], 0, 0};
	if (value) fx_native(VEHSUB_NATIVE_SET_VELOCITY, args, 4, 0);
	args[2] = value != 0;
	fx_native(VEHSUB_NATIVE_FREEZE, args, 3, 0);
}

/* .text 0x9c840..0x9c874: on, only when the vehicle is not burning yet. v0.6's off branch (.text 0x9c9af) calls
 * SET_ENTITY_COLLISION(veh, 0, 0), which switches the collision of the car off instead of extinguishing it; this
 * port does not copy that call, so switching the toggle off leaves the fire to burn out (REPORT.md). */
static void vehsub_apply_fire(FxEntity veh, int32_t value)
{
	if (!value) return;
	uint64_t out[4] = {0, 0, 0, 0};
	uint64_t args[5] = {veh.slot[0], veh.slot[1], 0, 0, 0};
	fx_native(VEHSUB_NATIVE_IS_ON_FIRE, args, 2, out);
	if (out[0] & 1) return;
	args[2] = fx_float(1.0f);
	fx_native(VEHSUB_NATIVE_SET_ON_FIRE, args, 5, 0);
}

/* .text 0x9c8f5..0x9c947 */
static void vehsub_apply_engine(FxEntity veh, int32_t value)
{
	uint64_t args[5] = {veh.slot[0], veh.slot[1], (uint64_t)(value != 0), 0, 0};
	fx_native(VEHSUB_NATIVE_ENGINE_KEEP, args, 3, 0);
	args[2] = (uint64_t)(value != 0) * 2;
	fx_native(VEHSUB_NATIVE_ENGINE_FLAG, args, 3, 0);
	if (!value) return;
	args[2] = 1;
	args[3] = 1;
	fx_native(VEHSUB_NATIVE_ENGINE_ON, args, 5, 0);
}

/* .text 0x9c952..0x9c9be */
static void vehsub_apply_seethrough(FxEntity veh, int32_t value)
{
	uint64_t args[4] = {veh.slot[0], veh.slot[1], 0, 0};
	if (!value) {
		fx_native(VEHSUB_NATIVE_ALPHA_RESET, args, 2, 0);
		return;
	}
	args[2] = (uint64_t)(uint32_t)vehsub_seethrough_alpha(value);
	fx_native(VEHSUB_NATIVE_ALPHA, args, 4, 0);
}

/* .text 0x9c98c..0x9c99d */
static void vehsub_apply_siren(FxEntity veh, int32_t value)
{
	uint64_t args[3] = {veh.slot[0], veh.slot[1], (uint64_t)(value != 0)};
	fx_native(VEHSUB_NATIVE_SIREN, args, 3, 0);
}

/* .text 0x9c82a..0x9c83b */
static void vehsub_apply_mute(FxEntity veh, int32_t value)
{
	uint64_t args[3] = {veh.slot[0], veh.slot[1], (uint64_t)(value != 0)};
	fx_native(VEHSUB_NATIVE_SIREN_MUTE, args, 3, 0);
}

/* .text 0x9c879..0x9c8b6: side 1 (left) when value - 1 < 2, then side 0 (right) when (value & ~2) == 1. */
static void vehsub_apply_indicators(FxEntity veh, int32_t value)
{
	uint64_t args[4] = {veh.slot[0], veh.slot[1], 1, (uint64_t)(uint32_t)(value - 1) < 2};
	fx_native(VEHSUB_NATIVE_INDICATOR, args, 4, 0);
	args[2] = 0;
	args[3] = (value & ~2) == 1;
	fx_native(VEHSUB_NATIVE_INDICATOR, args, 4, 0);
}

static VehsubFeature s_features[7] = {
    {&g_vehsubFreeze, vehsub_apply_freeze, 1, {{0, 0}}, 0},
    {&g_vehsubFire, vehsub_apply_fire, 3, {{0, 0}}, 0},
    {&g_vehsubEngineOn, vehsub_apply_engine, 4, {{0, 0}}, 0},
    {&g_vehsubSeeThrough, vehsub_apply_seethrough, 6, {{0, 0}}, 0},
    {&g_vehsubSiren, vehsub_apply_siren, 7, {{0, 0}}, 0},
    {&g_vehsubMuteSiren, vehsub_apply_mute, 8, {{0, 0}}, 0},
    {&g_vehsubIndicators, vehsub_apply_indicators, 11, {{0, 0}}, 0},
};

static int same_vehicle(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

/* .text 0x41dc7..0x41f92: for every feature, undo it on the vehicle it was applied to when the toggle is off or
 * the player has changed vehicle; apply it to the current vehicle when the toggle is on, on change and once
 * per period. */
static void vehsub_features_tick(FxEntity car, int in_car)
{
	for (unsigned i = 0; i < sizeof s_features / sizeof s_features[0]; ++i) {
		VehsubFeature* f = &s_features[i];
		int32_t value = *f->value;
		int saved = fx_valid(f->vehicle);
		if (saved && (!value || !same_vehicle(f->vehicle, car))) {
			f->apply(f->vehicle, 0);
			f->vehicle = (FxEntity){{0, 0}};
			saved = 0;
		}
		if (!value || !in_car) continue;
		if (saved && !same_vehicle(f->vehicle, car)) continue;
		if (saved && f->applied == value && (uint32_t)g_frame % VEHSUB_REFRESH_PERIOD != (uint32_t)f->feature) continue;
		f->apply(car, value);
		f->vehicle = car;
		f->applied = value;
	}
}

/* ---- Speed limiter: .text 0x4213b..0x42256 ---- */

static void vehsub_limiter_tick(FxEntity car, int in_car)
{
	int32_t choice = g_vehsubSpeedLimiter % 6;
	if (!in_car || !g_vehsubSpeedLimiter) return;
	uintptr_t object = vehsub_game_vehicle_object(car);
	int kind = vehsub_game_vehicle_class(object);
	if (kind >= VEHSUB_LIMIT_SKIP_CLASS_LO && kind <= VEHSUB_LIMIT_SKIP_CLASS_HI) return;
	if (vehsub_game_vehicle_is_aircraft(object)) return; /* FUN_0015ee07 == 3 */
	uint64_t out[4] = {0, 0, 0, 0};
	uint64_t args[4] = {car.slot[0], car.slot[1], 0, 0};
	fx_native(VEHSUB_NATIVE_SPEED_VECTOR, args, 3, out);
	FxVec3 v = fx_vec3(out);
	float square = v.x * v.x + v.y * v.y + v.z * v.z;
	if (!(square > 0.0f)) return;
	/* tp_move.c tp_forward_target: __builtin_sqrtf of a value proven positive, so no libcall is emitted. */
	float speed = __builtin_sqrtf(square);
	float limit = (float)kVehsubLimitKmh[choice] / VEHSUB_LIMIT_KMH_PER_MS;
	if (speed <= limit + VEHSUB_LIMIT_MARGIN) return;
	float target = speed - VEHSUB_LIMIT_STEP;
	if (target < limit) target = limit;
	float scale = target / speed;
	args[2] = fx_xy(v.x * scale, v.y * scale);
	args[3] = fx_float(v.z * scale);
	fx_native(VEHSUB_NATIVE_SET_VELOCITY, args, 4, 0);
}

/* ---- Paint: v0.6 p42 ---- */

void vehsub_gradient(int c, int* r, int* g, int* b)
{
	static const uint32_t anchors[8] = {0xffffffu, 0xff0000u, 0xffff00u, 0xff00u, 0xffffu, 0xffu, 0xff00ffu, 0u};
	if (c < 0) c = 0;
	if (c > 140) c = 140;
	uint32_t start = anchors[(unsigned)c / 20], end = (unsigned)c / 20 + 1 < 8 ? anchors[(unsigned)c / 20 + 1] : 0;
	unsigned frac = (unsigned)c % 20;
	*r = (int)((((end & 0xffu) * frac) + ((start & 0xffu) * (20 - frac))) / 20);
	*g = (int)((((((end >> 8) & 0xffu) * frac) + (((start >> 8) & 0xffu) * (20 - frac))) / 20));
	*b = (int)((((((end >> 16) & 0xffu) * frac) + (((start >> 16) & 0xffu) * (20 - frac))) / 20));
}

int vehsub_seethrough_alpha(int choice)
{
	static const uint8_t transparency[5] = {0, 25, 50, 75, 90}; /* v0.6 .rodata 0x1022a8 */
	int t = transparency[((unsigned)choice % 5)];
	return (100 - t) * 255 / 100;
}

/* The open menu's own colour path: veh_item_tick (hook_vehicle.inc) turns g_rgbReq into the nearest paint of
 * kPaintCat[g_rgbZone] for the vehicle the player is in. v0.6 reaches its paint through FUN_0016425a from the
 * same RGB (.text 0x13ba9..0x13bd8); this port hands the RGB to the open path instead. */
static FxEntity s_colourVehicle;
static int32_t s_colourApplied = -1;
static uint32_t s_rainbowTimer, s_rainbowIndex = 20; /* v0.6 starts its hue list at index 0; the gradient's first step is the same */

static void vehsub_request_colour(int c)
{
	int r, g, b;
	vehsub_gradient(c, &r, &g, &b);
	g_rgbR = r;
	g_rgbG = g;
	g_rgbB = b;
	g_rgbZone = 0; /* whole body */
	g_rgbReq = 1;
}

static void vehsub_paint_tick(FxEntity car, int in_car)
{
	if (!in_car || !same_vehicle(s_colourVehicle, car)) s_colourApplied = -1;
	if (in_car && !g_vehsubRainbow && g_vehsubColour != s_colourApplied) {
		vehsub_request_colour(g_vehsubColour);
		s_colourApplied = g_vehsubColour;
		s_colourVehicle = car;
	}
	if (!in_car) {
		s_rainbowTimer = 0;
		return;
	}
	if (!g_vehsubRainbow) return;
	uint32_t wait = VEHSUB_RAINBOW_BASE - VEHSUB_RAINBOW_PER_SPEED * (unsigned)g_vehsubRainbowSpeed;
	/* v0.6 .text 0x13e16: the counter is raised first and the step runs when it has reached the wait. */
	if (++s_rainbowTimer < wait) return;
	s_rainbowTimer = 0;
	s_rainbowIndex = (s_rainbowIndex + 1) % VEHSUB_RAINBOW_STEPS;
	vehsub_request_colour((int)s_rainbowIndex);
	s_colourApplied = (int32_t)s_rainbowIndex;
	s_colourVehicle = car;
}

/* Finish: .text 0x1555c..0x1560a. For each of the three categories, the vehicle's current item token is compared
 * with the finish's token; a different token is removed and the finish's token added. */
static uint32_t s_finishCounter; /* v0.6 menu BSS 0x156e80 */

static void vehsub_finish_pass(FxEntity car, int32_t finish)
{
	uintptr_t object = vehsub_game_vehicle_object(car);
	if (!object) return;
	uintptr_t data = vehsub_game_vehicle_data(object);
	if (!data) return;
	for (unsigned i = 0; i < 3; ++i) {
		uint32_t want = kVehsubFinishTokens[(unsigned)finish % 7][i];
		uint32_t current = (uint32_t)vehsub_game_category_token(data, kVehsubFinishCategories[i]);
		if (current == want) continue;
		uint64_t args[3] = {car.slot[0], car.slot[1], current};
		if (current) fx_native(VEHSUB_NATIVE_ITEM_REMOVE, args, 3, 0);
		args[2] = want;
		fx_native(VEHSUB_NATIVE_ITEM_ADD, args, 3, 0);
	}
}

/* .text 0x15469..0x154b4 and 0x15613: a changed Finish choice starts a counter at 1; when it reaches 9 the pass
 * above runs once (in a vehicle) and the counter goes back to 0. An unchanged choice touches nothing. */
static void vehsub_finish_tick(FxEntity car, int in_car)
{
	static int32_t applied;
	if (g_vehsubFinish != applied) {
		applied = g_vehsubFinish;
		s_finishCounter = 1;
		return;
	}
	if (!s_finishCounter || ++s_finishCounter < VEHSUB_FINISH_REFRESH) return;
	s_finishCounter = 0;
	if (in_car) vehsub_finish_pass(car, g_vehsubFinish);
}

/* ---- commands ---- */

/* Action 30 arg 1 "Reset to stock": FUN_001ab7a9 case 0x1d zeroes the 20 dwords at v0.6 BSS 0x184f30..0x184f7c,
 * which are the eighteen Stance & wheels sliders and both light tints. The items the sliders added stay on the
 * car until the stat-mod flow of .text 0x35d5d exists in this port (REPORT.md). */
static void vehsub_reset_stock(void)
{
	g_vehsubRideHeight = g_vehsubRideHeightFront = g_vehsubRideHeightRear = 0;
	g_vehsubCamber = g_vehsubCamberFront = g_vehsubCamberRear = 0;
	g_vehsubTrackWidth = g_vehsubTrackWidthFront = g_vehsubTrackWidthRear = 0;
	g_vehsubRimSize = g_vehsubRimSizeFront = g_vehsubRimSizeRear = 0;
	g_vehsubWheelSize = g_vehsubWheelSizeFront = g_vehsubWheelSizeRear = 0;
	g_vehsubWheelWidth = g_vehsubWheelWidthFront = g_vehsubWheelWidthRear = 0;
	g_vehsubTailTint = g_vehsubHeadTint = 0;
	g_vehsubFxStatus = VEHSUB_FX_DONE;
}

/* Action 58 arg 533 "Clone last car (model)": .text 0x4545f..0x45548. The last vehicle's model is looked up in the
 * vehicle table; a hit becomes the spawn index, a miss the spawn request itself. Both are read by the open
 * veh_spawn_tick (g_vsIdx / g_vsReq). v0.6 takes the last vehicle from native 0x719f040 (no arguments); this port
 * asks GET_VEHICLE_PED_IS_IN with includeLast = 1 for it. */
static void vehsub_clone_last_car(void)
{
	FxEntity ped, last = {{0, 0}};
	if (!fx_player(&ped)) {
		g_vehsubFxStatus = VEHSUB_FX_NO_PLAYER;
		return;
	}
	uint64_t out[4] = {0, 0, 0, 0};
	uint64_t args[3] = {ped.slot[0], ped.slot[1], 1};
	fx_native(VEHSUB_NATIVE_VEHICLE_OF_PED, args, 3, out);
	last.slot[0] = out[0];
	last.slot[1] = out[1];
	if (!fx_valid(last)) {
		g_vehsubFxStatus = VEHSUB_FX_NO_LAST_CAR;
		return;
	}
	uint64_t model = vehsub_game_vehicle_model(vehsub_game_vehicle_object(last));
	if (!model) {
		g_vehsubFxStatus = VEHSUB_FX_NO_MODEL;
		return;
	}
	int32_t index = -1;
	for (unsigned i = 0; i < sizeof kVeh / sizeof kVeh[0]; ++i) {
		if (((uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32)) == model) {
			index = (int32_t)i;
			break;
		}
	}
	/* g_vsReq is written by the loader, never by the menu, so write it through a volatile pointer or LTO folds
	 * the read in veh_spawn_tick to its zero initialiser (see there). */
	*(volatile uint64_t*)&g_vsReq = index < 0 ? model : 0;
	g_vsIdx = index;
	g_vehsubFxStatus = VEHSUB_FX_DONE;
}

int vehsub_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	(void)page;
	if (action == 30 && arg == 1) {
		vehsub_reset_stock();
		fx_sound_ok();
		return 1;
	}
	if (action == 58 && arg == 533) {
		vehsub_clone_last_car();
		if (g_vehsubFxStatus == VEHSUB_FX_DONE)
			fx_sound_ok();
		else
			fx_sound_fail();
		return 1;
	}
	g_vehsubFxStatus = VEHSUB_FX_UNSUPPORTED;
	return 0;
}

void vehsub_effects_tick(void)
{
	/* The vehicle the player sits in (includeLast = 0, like v0.6 .text 0x15500 / 0x13c92); zero when on foot. */
	FxEntity ped, car = {{0, 0}};
	int in_car = 0;
	if (fx_player(&ped)) {
		uint64_t out[4] = {0, 0, 0, 0};
		uint64_t args[3] = {ped.slot[0], ped.slot[1], 0};
		fx_native(VEHSUB_NATIVE_VEHICLE_OF_PED, args, 3, out);
		car.slot[0] = out[0];
		car.slot[1] = out[1];
		in_car = fx_valid(car);
	}
	vehsub_features_tick(car, in_car);
	vehsub_limiter_tick(car, in_car);
	vehsub_paint_tick(car, in_car);
	vehsub_finish_tick(car, in_car);
}
