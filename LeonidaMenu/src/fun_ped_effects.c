/* Fun ped effects for GTA VI PPSA38500 01.002.001. Runtime handler addresses are
 * v0.6 image offsets + 0x400000. Call-site addresses below use Ghidra (ELF VMA +
 * 0x100000), unless marked runtime. See REPORT.md for unserved branches. */
#include "fx.h"
#include "fun_menu.h"
#include "fun_ped_effects.h"

#define H_IN_VEHICLE 0x6eeeb50u /* GET_VEHICLE_PED_IS_IN; FUN_00130dca 0x132808 */
#define H_MODEL      0x705c570u /* FUN_00130dca 0x13287c, FUN_0019ddfe */
#define H_KILL       0x6f5e690u /* FUN_00130dca mode 1, 0x132906 -> 0x13297d */
#define H_EXPLOSION  0x6f54b00u /* ADD_OWNED_EXPLOSION; FUN_00130dca mode 2, 0x132932 -> 0x13297d */
#define H_IGNITE     0x6f54400u /* FUN_00130dca mode 5, 0x1329ac */
#define H_ON_FIRE    0x6f54230u /* FUN_00130dca, 0x132356 */
#define H_JUMP       0x711a130u /* FUN_0019d37b, 0x19d550 */
#define H_DOWN       0x70373f0u /* FUN_0019d37b, 0x19d52c */
#define H_GROUND     0x71739e0u /* FUN_0019d37b 0x19d926 -> FUN_0015e9d9 0x15ea1e */
#define H_SPEED      0x6f64340u /* GET_ENTITY_SPEED_VECTOR; FUN_0019d37b 0x19d98f */
#define H_PRE_LAUNCH 0x708f5f0u /* FUN_0016c56f, 0x16c5ac */
#define H_VELOCITY   0x6f61490u /* SET_ENTITY_VELOCITY; FUN_0016c56f 0x16c5e3 */
#define H_FLEE       0x6fc04f0u /* FUN_00130dca, 0x133561 */

#define MAX_ENTITIES 32
#define FIRE_SLOTS 16
#define JUMP_SLOTS 16
#define JUMP_EVERY 8u /* v0.6 FUN_0019d37b 0x19d41d, 30 Hz profile */
#define JUMP_COOLDOWN 60u /* v0.6 0x19d4b0: twice the 30 Hz rate */
#define JUMP_RADIUS 40.0f /* v0.6 0x19d449 and 0x19d8a9, DAT_001d3870 */

typedef struct TimedPed { FxEntity ped; uint32_t at; } TimedPed;
static TimedPed fire[FIRE_SLOTS], jumped[JUMP_SLOTS];
static unsigned fire_write, jump_write, jump_phase;
static uint32_t frame;
static int action_this_tick, jump_active;
static uint32_t rng = 0x9e3779b9u; /* FUN_00164185 and initial DAT_00218ff0 */

static unsigned draw(unsigned n)
{
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng % n;
}

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

/* FUN_00130dca at LAB_00132554: min(row radius, Nearby radius (m)). */
static float reach(float row_radius)
{
	float slider = (float)g_funNearbyRadius;
	return slider < row_radius ? slider : row_radius;
}

static int in_vehicle(FxEntity ped)
{
	const uint64_t a[] = {ped.slot[0], ped.slot[1], 0};
	uint64_t out[4] = {0};
	fx_native(H_IN_VEHICLE, a, 3, out); /* 0x132808 / 0x19d50e: both result slots must be zero */
	return (out[0] | out[1]) != 0;
}

static uint32_t model(FxEntity ped)
{
	uint64_t out[4] = {0};
	fx_native(H_MODEL, ped.slot, 2, out); /* 0x13287c and FUN_0019ddfe; unresolved handle returns 0 at runtime 0x705c608 */
	return (uint32_t)out[0];
}

static int protected_model(FxEntity ped)
{
	return model(ped) == 0x6f0783f5u;
}

static void explode(FxEntity ped, FxVec3 pos, uint64_t type, float shake)
{
	const uint64_t a[] = {ped.slot[0], ped.slot[1], fx_xy(pos.x, pos.y), fx_float(pos.z),
	                      type, fx_float(1.0f), 1, 0, fx_float(shake)};
	/* FUN_00130dca: 0x132932, type 0/shake 0.4; 0x1323e1, type 2/shake 0.1. */
	fx_native(H_EXPLOSION, a, 9, 0);
}

static void fire_recheck(void)
{
	/* FUN_00130dca: DAT_00254c30, age >9; clear one processed entry each frame. */
	for (unsigned i = 0; i < FIRE_SLOTS; ++i) {
		TimedPed* f = &fire[i];
		if (!fx_valid(f->ped) || frame - f->at <= 9u) continue;
		FxEntity ped = f->ped;
		f->ped = (FxEntity){{0, 0}};
		uint64_t out[4] = {0};
		fx_native(H_ON_FIRE, ped.slot, 2, out); /* 0x132356: bit 0 */
		FxVec3 pos;
		if (!(out[0] & 1u) && model(ped) != 0 && fx_coords(ped, &pos)) {
			pos.z -= 0.9f; /* 0x1323e1, DAT_001d39e4 */
			explode(ped, pos, 2, 0.1f);
		}
		return;
	}
}

int fun_ped_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	/* FUN_001ab7a9 case 0x2c sets DAT_00253644. FUN_00130dca 0x131228:
	 * after arg == 4 and arg == 3, if mode == 0 && 0xfffffff5 < arg - 0xfU,
	 * mode = arg - 4 (args 5..14). Else arg == 0xf && mode == 0 starts
	 * mode 7, followed by mode 3 at 0x132e8b. Modes 3/4 and the arg-15
	 * sequence are unserved here; args 10..14 belong to the vehicle module. */
	if ((page != FUN_MENU_NEARBY_PAGE && page != 210) || action != 45 ||
	    (arg != 5 && arg != 6 && arg != 9)) return 0;
	if (action_this_tick) return 0;
	action_this_tick = 1;

	FxEntity list[MAX_ENTITIES];
	/* FUN_00130dca: modes 1/2/5 start at 150 m, modes 2/5 stop at 16 successes. */
	int n = fx_nearby_peds(reach(150.0f), list, MAX_ENTITIES), done = 0;
	int limit = arg == 5 ? MAX_ENTITIES : 16;
	for (int i = 0; i < n && done < limit; ++i) {
		FxEntity ped = list[i];
		if (!fx_valid(ped) || in_vehicle(ped) || protected_model(ped)) continue;
		if (arg == 5) {
			const uint64_t a[] = {ped.slot[0], ped.slot[1], 0, 0, 0, 0, 0};
			fx_native(H_KILL, a, 7, 0); /* 0x132906 / 0x13297d */
		} else if (arg == 6) {
			FxVec3 pos;
			if (!fx_coords(ped, &pos)) continue;
			explode(ped, pos, 0, 0.4f);
		} else {
			const uint64_t a[] = {ped.slot[0], ped.slot[1], fx_float(1.0f), 0, 0};
			fx_native(H_IGNITE, a, 5, 0); /* 0x1329ac */
			fire[fire_write] = (TimedPed){ped, frame};
			fire_write = (fire_write + 1u) % FIRE_SLOTS;
		}
		++done;
	}
	if (done) fx_sound_ok(); else fx_sound_fail();
	return done != 0;
}

static void jump_task(FxEntity ped)
{
	/* FUN_0019d37b 0x19d498..0x19d4b2: suppress recently tasked peds. */
	for (unsigned i = 0; i < JUMP_SLOTS; ++i)
		if (same(jumped[i].ped, ped) && frame - jumped[i].at < JUMP_COOLDOWN) return;
	if (!fx_valid(ped) || protected_model(ped) || in_vehicle(ped)) return;
	uint64_t out[4] = {0};
	fx_native(H_DOWN, ped.slot, 2, out); /* 0x19d52c: bit 0 blocks task */
	if (out[0] & 1u) return;
	/* 0x19d550 passed a third, zero slot. shapes.json says 2; runtime
	 * 0x711a168..0x711a172 loads just the entity qwords, then discards the arg
	 * pointer. The handler branches on sign of arg_count, not 2 vs 3. */
	fx_native(H_JUMP, ped.slot, 2, 0);
	jumped[jump_write] = (TimedPed){ped, frame};
	jump_write = (jump_write + 1u) % JUMP_SLOTS;
}

static void jump_launch(FxEntity ped)
{
	FxVec3 pos;
	if (protected_model(ped) || !fx_coords(ped, &pos)) return;
	float ground = 0.0f;
	const uint64_t probe[] = {fx_xy(pos.x, pos.y), fx_float(pos.z + 1.0f), 1, (uintptr_t)&ground};
	uint64_t out[4] = {0};
	/* FUN_0015e9d9 0x15ea1e, synchronous float* output (runtime 0x7173c0c);
	 * FUN_0019d37b 0x19d926..0x19d94d: result must be 2, gap <1.5 m. */
	fx_native(H_GROUND, probe, 4, out);
	if ((uint32_t)out[0] != 2u || !(pos.z - ground < 1.5f)) return;
	const uint64_t query[] = {ped.slot[0], ped.slot[1], 0};
	fx_native(H_SPEED, query, 3, out); /* 0x19d98f */
	FxVec3 v = fx_vec3(out);
	/* 0x19d9aa applies DAT_001d3a48 (absolute-value mask 0x7fffffff). */
	if (!(v.z > -0.5f && v.z < 0.5f)) return;
	fx_native(H_PRE_LAUNCH, ped.slot, 2, 0); /* 0x19d9d1 -> FUN_0016c56f 0x16c5ac */
	const uint64_t a[] = {ped.slot[0], ped.slot[1], fx_xy(v.x, v.y), fx_float(v.z + 6.0f)};
	fx_native(H_VELOCITY, a, 4, 0); /* FUN_0016c56f 0x16c5e3 */
}

static void jump_tick(void)
{
	if (!g_funJumpAround) {
		if (jump_active) {
			for (unsigned i = 0; i < JUMP_SLOTS; ++i) jumped[i].ped = (FxEntity){{0, 0}};
		}
		jump_active = 0;
		jump_phase = jump_write = 0;
		return;
	}
	jump_active = 1;
	jump_phase = (jump_phase + 1u) % (2u * JUMP_EVERY);
	if (jump_phase % JUMP_EVERY != 0) return;
	/* Reserve one entity each for the fire recheck and flee pulse. One scan is
	 * reused for both jump paths. The actual task loop visits at most two peds. */
	FxEntity list[MAX_ENTITIES - 2];
	int n = fx_nearby_peds(reach(JUMP_RADIUS), list, MAX_ENTITIES - 2);
	if (n < 1) return;
	unsigned first = draw((unsigned)n);
	jump_task(list[first]);
	if (n > 1) {
		unsigned second = draw((unsigned)n - 1u);
		jump_task(list[second + (second >= first)]);
	}
	if (!jump_phase) jump_launch(list[0]);
}

void fun_ped_effects_tick(void)
{
	++frame;
	/* A one-shot can take all 32 candidates. Defer the background work by one
	 * frame and still honor an off edge. */
	if (action_this_tick) {
		action_this_tick = 0;
		if (!g_funJumpAround) jump_tick();
		return;
	}
	fire_recheck();
	jump_tick();
	FxEntity player;
	/* FUN_00130dca 0x133524..0x133561 passes the player Entity, not coords.
	 * v0.6 has no off handler; disabling the toggle stops the per-tick pulse. */
	if (g_funEveryoneFlees && fx_player(&player)) fx_native(H_FLEE, player.slot, 2, 0);
}
