/* Movement > Super run (+ Run speed), game side. See self_move.h.
 *
 * EVIDENCE. Transcribed line by line from the v0.6 menu-ELF disassembly
 * (leonida06-menu.elf @ 0xa2bc..0xa75b, the block between the sweat rows and
 * Super jump @ 0xa760). Every game call goes through the v0.6 dispatcher
 * (menu 0x5c160 / wrapper 0x5b9cf, which adds 0x400000 to the edi immediate);
 * the constants below are the runtime results, the convention of
 * tools/game/native_handlers.tsv. Slot counts and packing are the v0.6 ones:
 * an Entity is two slots, a Vector3 argument is fx_xy(x, y) + fx_float(z).
 *
 * Per tick, in v0.6 order:
 *   0xa2da  0x6eeeb50 (tsv: GET_VEHICLE_PED_IS_IN) {ped, 0} 3 slots -> 0 (on foot)
 *   0xa2f0  the Super run toggle (v0.6 0x14ea24 = g_selfSuperRun)
 *   0xa355  0x7120250 {ped} 2 slots, bool -> must be set (name unknown, not in the tsv)
 *   0xa372  0x70374d0 {ped} 2 slots, bool -> must be clear (_0xA7E3A4AAB81B1688)
 *   0xa38f  0x70393b0 {ped} 2 slots, bool -> must be clear (_0xED6A4B3D621CD89C)
 *   0xa317  run scale: 1.0f (rodata 0xd3650); choice g_selfRunSpeed (v0.6 0x119060)
 *           0..3 -> (float)(v + 1), out of range -> 1.0f (0xa31f..0xa33f)
 *   0xa3b9  0x6f6cd60 {ped, 0} 3 slots, float -> skip when > 1.3f (rodata 0xd39e8)
 *   0xa3cb  0x6f64340 (tsv: GET_ENTITY_SPEED_VECTOR) {ped, 0} 3 slots -> Vector3;
 *           horizontal speed must be >= 3.0f (rodata 0xd39c0)
 *   0xa478  0x6f5d2e0 (tsv: GET_ENTITY_COORDS) {ped, 1} 3 slots -> Vector3
 *   step    = 2D speed * scale * dt; dt = table rodata 0xd4ab8 = {1/60, 1/30},
 *           index = (the 60 fps word 0x14ea28 == 0). This port keeps the word at 0
 *           like self_effects.c, so dt = 1/30.
 *   0xa4a5  factor = (step > 1.2f) ? 1.2f / step : 1.0f (rodata 0xd3740, 0xd3650)
 *   0xa4e5  direction scale = 1.375f (rodata 0xd3828) when step > 1.2f,
 *           else 0.45f / step + 1.0f (rodata 0xd3a30, 0xd3650)
 *   0xa6b5  ray, wrapper menu 0x5ebd4: 0x70d06f0 8 slots {start, end, 19, ped, 0}
 *           then 0x70cf0a0 6 slots {rayId, &flag, &pos, &material, &normal, 0}
 *           (the wrapper passes the out pointers as slot values). The wrapper returns
 *           (result type == 2 && flag != 0); Super run skips the placement then.
 *           start and end z are coords.z + 0.3f (rodata 0xd39bc);
 *           end.xy = coords.xy + directionScale * factor * dt * scale * speed.xy.
 *   0xa75b  0x6f69ae0 8 slots {ped, target.x, target.y, target.z, 1, 0, 0, 0} with
 *           target.xy = coords.xy + factor * dt * scale * speed.xy (0xa70f: the plain
 *           factor, without the direction scale) and
 *           target.z = coords.z + dt * scale + factor * dt * scale * speed.z (0xa71f,
 *           speed.z from the speed vector at 0xa3cb). The 1 in slot 4 is the scalar at
 *           rodata 0xd38b4 broadcast over slots 4..7 (bits 0x00000001, v0.6 0xa735).
 *
 * Nothing here needs console measurement to be correct-by-construction: it is the
 * v0.6 code path one to one. The rows stay "needs only a console run" until the
 * console confirms the feel (see tables/menu_self.c).
 */
#include "self_move.h"
#include "fx.h"
#include "self_menu.h"

/* ---- handlers (runtime = v0.6 image offset + 0x400000) ---- */
#define H_VEHICLE_PED_IS_IN 0x6eeeb50u /* tsv: GET_VEHICLE_PED_IS_IN(Entity, BOOL); v0.6 0xa2da */
#define H_GATE_PASS 0x7120250u         /* v0.6 0xa350; 2 slots {ped}; bool, must be set */
#define H_GATE_STOP_A 0x70374d0u       /* v0.6 0xa36d; 2 slots {ped}; bool, must be clear */
#define H_GATE_STOP_B 0x70393b0u       /* v0.6 0xa38a; 2 slots {ped}; bool, must be clear */
#define H_HEIGHT_ABOVE 0x6f6cd60u      /* hash 0x5F709C16F2C4A451; v0.6 0xa3b3 */
#define H_SPEED_VECTOR 0x6f64340u      /* tsv: GET_ENTITY_SPEED_VECTOR(Entity, BOOL); v0.6 0xa3c6 */
#define H_GET_COORDS 0x6f5d2e0u        /* tsv: GET_ENTITY_COORDS(Entity, BOOL); v0.6 0xa478 */
#define H_RAY_START 0x70d06f0u         /* v0.6 wrapper 0x5ebd4 first call (0x5ec4d) */
#define H_RAY_RESULT 0x70cf0a0u        /* v0.6 wrapper 0x5ebd4 second call (0x5ecbb) */
#define H_PED_PLACE 0x6f69ae0u         /* v0.6 0xa753; 8 slots; the ped placement */

/* ---- v0.6 constants (menu rodata) ---- */
#define K_MAX_ABOVE 1.3f   /* 0xd39e8: skip when the ped is higher than this */
#define K_MIN_SPEED 3.0f   /* 0xd39c0: minimum horizontal speed */
#define K_STEP_CAP 1.2f    /* 0xd3740: the step size where both scales switch */
#define K_DIR_FAST 1.375f  /* 0xd3828: direction scale above the cap */
#define K_DIR_SLOW 0.45f   /* 0xd3a30: direction scale below the cap, /step + 1 */
#define K_Z_LIFT 0.3f      /* 0xd39bc: ray start/end z lift */
#define K_RAY_SLOT4 19u    /* 0xa6b5 pushq $0x13: fourth ray argument */

static float slot_float(uint64_t slot)
{
	union { uint32_t u; float f; } v = {(uint32_t)slot};
	return v.f;
}

/* The 2-slot bool gates of 0xa355/0xa36d/0xa38a. */
static int gate_bool(uintptr_t handler, FxEntity ped)
{
	uint64_t args[2] = {ped.slot[0], ped.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 2, out);
	return (int)(out[0] & 1u);
}

/* {ped, a2} with n == 3, the FUN_0019a0df shape of the v0.6 wrappers. */
static uint64_t ped3(uintptr_t handler, FxEntity ped, uint64_t a2)
{
	uint64_t args[3] = {ped.slot[0], ped.slot[1], a2}, out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 3, out);
	return out[0];
}

void self_move_tick(void)
{
	FxEntity ped;
	if (!fx_player(&ped)) return;                              /* the v0.6 tick only runs with a player */
	if (ped3(H_VEHICLE_PED_IS_IN, ped, 0) != 0) return;        /* 0xa2da..0xa2ed: result must be 0 */
	if (!g_selfSuperRun) return;                               /* 0xa2f0: the toggle */

	/* 0xa317..0xa33f: run scale, the Run speed row. */
	float scale = 1.0f;
	int32_t v = g_selfRunSpeed;
	if (v >= 0 && v <= 3) scale = (float)(v + 1);

	if (!gate_bool(H_GATE_PASS, ped)) return;                  /* 0xa355: must be set */
	if (gate_bool(H_GATE_STOP_A, ped)) return;                 /* 0xa372: must be clear */
	if (gate_bool(H_GATE_STOP_B, ped)) return;                 /* 0xa38f: must be clear */

	/* 0xa3ae..0xa3e8: height above the ground. */
	uint64_t args3[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_HEIGHT_ABOVE, args3, 3, out);
	if (slot_float(out[0]) > K_MAX_ABOVE) return;

	/* 0xa3c6..0xa416: the horizontal speed. */
	fx_native(H_SPEED_VECTOR, args3, 3, out);
	FxVec3 speed = fx_vec3(out);
	float speed2d = __builtin_sqrtf(speed.x * speed.x + speed.y * speed.y);
	if (speed2d < K_MIN_SPEED) return;

	/* 0xa435..0xa466: dt and the step. v0.6 table 0xd4ab8 = {1/60, 1/30}, index is
	 * (the 60 fps word 0x14ea28 == 0); this port keeps the word at 0 -> 1/30. */
	static const float kDt[2] = {1.0f / 60.0f, 1.0f / 30.0f};
	float dt = kDt[1];
	float scaleDt = scale * dt;          /* v0.6 0x50(%rsp) after 0xa466 */
	float step = speed2d * scaleDt;      /* v0.6 0x80(%rsp) lane 0 after 0xa46c */

	/* 0xa475..0xa480: the coordinates. */
	uint64_t argsCoords[3] = {ped.slot[0], ped.slot[1], 1};
	fx_native(H_GET_COORDS, argsCoords, 3, out);
	FxVec3 pos = fx_vec3(out);

	/* 0xa4a5..0xa4ff: the two scales. */
	float factor = (step > K_STEP_CAP) ? (K_STEP_CAP / step) : 1.0f;
	float dirScale = (step > K_STEP_CAP) ? K_DIR_FAST : (K_DIR_SLOW / step + 1.0f);

	/* 0xa68a..0xa6e4: the ray (v0.6 wrapper 0x5ebd4). The out pointers travel as
	 * slot values, exactly as the wrapper packs them at 0x5ec95..0x5eca8. */
	float reach = dirScale * factor * scaleDt; /* 0xa6a3..0xa6a7 */
	uint64_t rayStart[8] = {
		fx_xy(pos.x, pos.y), fx_float(pos.z + K_Z_LIFT),
		fx_xy(pos.x + reach * speed.x, pos.y + reach * speed.y), fx_float(pos.z + K_Z_LIFT),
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
	uint64_t rayOut[4] = {0, 0, 0, 0};
	fx_native(H_RAY_RESULT, rayResult, 6, rayOut);
	if ((int32_t)rayOut[0] == 2 && hitFlag != 0) return; /* wrapper return, 0x5ecf1..0x5ed04 */

	/* 0xa6e6..0xa75b: the placement. */
	float tx = pos.x + factor * scaleDt * speed.x; /* 0xa70f */
	float ty = pos.y + factor * scaleDt * speed.y;
	float tz = pos.z + scaleDt + factor * scaleDt * speed.z; /* 0xa71f */
	uint64_t place[8] = {
		ped.slot[0], ped.slot[1], fx_xy(tx, ty), fx_float(tz), 1, 0, 0, 0,
	};
	fx_native(H_PED_PLACE, place, 8, out);
	(void)hitPos; (void)hitMaterial; (void)hitNormal; /* the v0.6 wrapper fills them, Super run ignores them */
}
