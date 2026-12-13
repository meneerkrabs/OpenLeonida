/* Self > Abilities > "Fast swim", game side. See self_swim.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF disassembly, FUN_0013e60e ( Abilities
 * applier, called every script tick; the periodic path starts at 0x3f908) block
 * .text 0x404ac..0x406b6. The dispatcher is menu 0x5b9cf (edi = game image offset,
 * rsi = args, edx = slots, rcx = out); runtime addresses = image offset + 0x400000, the
 * convention of tools/game/native_handlers.tsv.
 *
 * Per tick:
 *   0x404ac  the choice (v0.6 0x182328) must be 1..3 (0 = Off; the other state word
 *            0x182344 in the same gate belongs to a different row and is not part of it)
 *   0x404ca  0x70393b0 (hash 0xED6A4B3D621CD89C, IS_PED_SWIMMING) {ped} 2 slots -> must be set
 *   0x40514  0x6f64340 (tsv: GET_ENTITY_SPEED_VECTOR) {ped, 0} 3 slots -> world velocity
 *   0x40536  |v| = sqrt(x*x + y*y + z*z)
 *   0x4055c  skip when 0.5f > |v| (rodata 0xd3790)
 *   0x4059c  t = step*level with step from rodata 0xd4ab8 = {1/60, 1/30}, index =
 *            (the 60 fps word 0x14ea28 == 0); this port keeps the word at 0 like
 *            self_effects.c/self_move.c, so step = 0.033333335f (0x3d088889)
 *   0x405a5  cap = 1.0f / |v| (rodata 0xd3650); 0x405a9 blend -> t = min(step*level, cap),
 *            i.e. at most 1.0 m per tick
 *   0x405bf  0x6f5d2e0 (tsv: GET_ENTITY_COORDS) {ped, 1} 3 slots -> the position
 *   0x405dd  ray end: xy = pos + 1.5f * t * v.xy (1.5f = rodata 0xd36e4), z = pos.z + t*v.z
 *            (the 1.5x reach is horizontal only, 0x40606..0x4062c)
 *   0x40642  the v0.6 ray wrapper (menu 0x5ebd4):
 *            0x70d06f0 (hash 0x5CE1AA79C886F927,
 *            START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE) 8 slots
 *            {pos.xy, pos.z, end.xy, end.z, 19, ped0, ped1, 0}
 *            then 0x70cf0a0 (hash 0xAEF704E212175383, GET_SHAPE_TEST_RESULT) 6 slots
 *            {rayId, &hit, &end, &material, &normal, 0} (the out pointers travel as slot
 *            values, as the wrapper packs them at 0x5ec95..0x5eca8). Wrapper return =
 *            (status == 2 && hit) (0x5ecf1..0x5ed04); a hit rejects the step (0x40647).
 *   0x406b1  0x6f69ae0 (hash 0x53E25C7ADC65CCAE,
 *            SET_ENTITY_COORDS_NO_OFFSET(Entity, Vector3, BOOL x, BOOL y, BOOL z, float))
 *            8 slots {ped, target.xy, target.z, 1, 1, 1, 1}: target = pos + t * v
 *            (0x4067d..0x4069e); the four constants are the raw slot value 1 (rodata
 *            0xd38b4, bytes 01 00 00 00, broadcast over slots 4..7 at 0x40670).
 *
 * The v0.6 block has no extra frame-phase gate: it runs every tick.
 */
#include "self_swim.h"
#include "fx.h"
#include "self_menu.h"

/* ---- handlers (runtime = v0.6 image offset + 0x400000) ---- */
#define H_IS_SWIMMING 0x70393b0u /* hash 0xED6A4B3D621CD89C; v0.6 0x404ca; 2 slots {ped} */
#define H_SPEED_VECTOR 0x6f64340u /* tsv: GET_ENTITY_SPEED_VECTOR(Entity, BOOL); v0.6 0x40514 */
#define H_GET_COORDS 0x6f5d2e0u /* tsv: GET_ENTITY_COORDS(Entity, BOOL); v0.6 0x405bf */
#define H_RAY_START 0x70d06f0u /* hash 0x5CE1AA79C886F927; v0.6 wrapper 0x5ebd4 (0x5ec4d) */
#define H_RAY_RESULT 0x70cf0a0u /* hash 0xAEF704E212175383; v0.6 wrapper 0x5ebd4 (0x5ecbb) */
#define H_PED_PLACE 0x6f69ae0u /* hash 0x53E25C7ADC65CCAE; v0.6 0x406b1; 8 slots */

/* ---- v0.6 constants (menu rodata) ---- */
#define K_MIN_SPEED 0.5f    /* 0xd3790: skip below this |v| */
#define K_STEP_CAP 1.0f     /* 0xd3650: cap = K_STEP_CAP / |v|, so 1 m per tick at most */
#define K_REACH 1.5f        /* 0xd36e4: horizontal probe reach factor */
#define K_RAY_SLOT4 19u     /* 0x40631 pushq $0x13: the ray flags argument */
/* rodata 0xd4ab8 = {1/60, 1/30}, index = (the 60 fps word 0x14ea28 == 0) -> 1/30. */
static const float kStep[2] = {0.016666668f, 0.033333335f};

/* {ped} with n == 2, the FUN_0019a0df shape of the v0.6 wrappers. */
static int ped2(uintptr_t handler, FxEntity ped)
{
	uint64_t args[2] = {ped.slot[0], ped.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 2, out);
	return (int)(out[0] & 1u);
}

void self_swim_tick(void)
{
	/* 0x404ac/0x404e0: the choice, Off/x2/x3/x4. */
	int32_t level = g_selfFastSwim;
	if (level < 1 || level > 3) return;
	FxEntity ped;
	if (!fx_player(&ped)) return;
	/* 0x404ca..0x404da: swimming is the gate the v0.6 block shares with nothing else. */
	if (!ped2(H_IS_SWIMMING, ped)) return;

	/* 0x40514..0x4055c: the world velocity and the |v| gate. */
	uint64_t args3[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_SPEED_VECTOR, args3, 3, out);
	FxVec3 v = fx_vec3(out);
	float mag = __builtin_sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
	if (K_MIN_SPEED > mag) return;

	/* 0x4059c..0x405ae: the step, capped at 1 m. */
	float t = kStep[1] * (float)level; /* this port keeps the 60 fps word at 0 -> index 1 */
	float cap = K_STEP_CAP / mag;
	if (cap < t) t = cap;

	/* 0x405bf..0x405f2: the position. */
	uint64_t argsCoords[3] = {ped.slot[0], ped.slot[1], 1};
	fx_native(H_GET_COORDS, argsCoords, 3, out);
	FxVec3 pos = fx_vec3(out);

	/* 0x405dd..0x40649: the probe, 1.5x reach horizontally, 1x vertically. */
	float ex = pos.x + K_REACH * t * v.x;
	float ey = pos.y + K_REACH * t * v.y;
	float ez = pos.z + t * v.z;
	uint64_t rayStart[8] = {
		fx_xy(pos.x, pos.y), fx_float(pos.z),
		fx_xy(ex, ey), fx_float(ez),
		K_RAY_SLOT4, ped.slot[0], ped.slot[1], 0,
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
	fx_native(H_RAY_RESULT, rayResult, 6, out);
	if ((int32_t)out[0] == 2 && hitFlag != 0) return; /* a blocked hit rejects the step */

	/* 0x4064b..0x406b9: the placement, pos + t * v, constants 1/1/1/1 in slots 4..7. */
	float px = pos.x + t * v.x;
	float py = pos.y + t * v.y;
	uint64_t place[8] = {
		ped.slot[0], ped.slot[1], fx_xy(px, py), fx_float(ez), 1, 1, 1, 1,
	};
	fx_native(H_PED_PLACE, place, 8, out);
	(void)hitPos; (void)hitMaterial; (void)hitNormal; /* filled by the wrapper, unused here */
}

#ifdef SELF_SWIM_TEST
void self_swim_reset(void)
{
	/* the module is stateless: every decision is re-taken per tick */
}
#endif
