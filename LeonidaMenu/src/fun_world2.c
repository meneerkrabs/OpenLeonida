/* Fun world / Funny car rows, see fun_world2.h. Transcribed from leonida06-menu.elf (v0.6); handler addresses are
 * the v0.6 dispatcher constant + 0x400000 (tools/v06_port.py --verify). Game access only through fx.h.
 *
 * Blockers (inert rows) - each names the missing building block, nothing is invented:
 *  No gravity    v0.6 0x33033 (toggle 0x1559c0) keeps a 96-entry table at 0x1550b0..: per entity pointer, id (+0x9c),
 *                type byte, saved float; marks peds with +0x228 |= 0x10000000, others +0x18 |= 0x40 of the
 *                physics object (+0x38) with +0x438 saved (FUN_0016c748/0x16c5ee). Needs raw game functions
 *                0x4113b0 / 0x574910 (offset-less, per-type physics lookup), unproven on the PS5 port.
 *  Meteor        toggle 0x155bd0; the request goes through the 4-slot queue FUN_001649b1 (log "spo queue full"),
 *                its consumer is the Spooner creator 0x1fd8210 (spooner_spawn.c), which has no velocity/lifetime
 *                lane; the model table is 4 hashes at .rodata 0xd3f60, name "Meteor", cadence >45 frames, max 6.
 *  Money rain    toggle 0x1559e0; request is built here (fun_world2_money_request) but the pickup-specific
 *                consumer of the queue (spawn + cash) is not in the port.
 *  Black hole    toggle 0x1585f8 + FUN_0013831f tail 0x39b85: 48-entry cache at 0x258620 (entity handles),
 *                force via FUN_0016c56f (0x708f5f0 wake, 0x6f61490 velocity), eligibility FUN_00165cc8 /
 *                FUN_0015c049 (raw 0x422430 / 0x4226d0 / 0x897140) and the 0x6f1b410 / 0x70d06f0 / 0x70cf0a0 ray
 *                for the aim mode. Raw game functions and ray result layout are not in the port.
 *  Funny car     Disguise / on: prop creation = FUN_001649b1 queue (hash from the 12-entry table at 0xfb260,
 *                mapping 0x1024bc) and the 0x182d68 state machine; no queue consumer for it in the port.
 *                Height: executable once a prop handle exists, see fun_world2_height_attach. */
#include "fun_world2.h"

static const char* const kBlockers[FW2_ROWS] = {
	[FW2_NO_GRAVITY] = "needs raw physics-object lookup 0x4113b0/0x574910 and the 96-entry gravity snapshot table (v0.6 0x1550b0, FUN_0016c748)",
	[FW2_METEOR] = "needs queue consumer of FUN_001649b1 with velocity+lifetime (Spooner creator 0x1fd8210 has no velocity lane)",
	[FW2_MONEY_RAIN] = "needs pickup-specific consumer of the 4-slot request queue (FUN_001649b1 -> 0x1fd8210), request itself built",
	[FW2_BLACK_HOLE] = "needs raw eligibility 0x422430/0x4226d0/0x897140 and the 48-entry target cache (v0.6 0x258620)",
	[FW2_BLACK_HOLE_STR] = "needs same force consumer as Black hole: strength global 0x119404 (1..10) feeds 0x13831f.c:948-952 only",
	[FW2_BLACK_HOLE_AIM] = "needs camera ray (0x6f1b410 view, 0x70d06f0 + 0x70cf0a0 probe, global 0x1591a8) result layout",
	[FW2_FUNNY_DISGUISE] = "needs queue consumer to create the prop of the 12-entry 0xfb260 table (index map at 0x1024bc)",
	[FW2_FUNNY_HEIGHT] = "needs the owned prop from Disguise my car; the attach call itself is fun_world2_height_attach",
	[FW2_FUNNY_ON] = "needs the 0x182d68 attach/release state machine and prop creation (queue consumer)",
};

const char* fun_world2_blocker(int row)
{
	return row >= 0 && row < FW2_ROWS ? kBlockers[row] : 0;
}

int fun_world2_money_request(uint32_t frame, const float origin[3], uint32_t r1, uint32_t r2, int32_t slider,
			     Fw2Request* out)
{
	if (frame % FW2_MONEY_PERIOD) return 0; /* 0x3401e..0x34027 */
	out->model = FW2_MONEY_HASH;
	out->pos[0] = origin[0] + (float)r1 + FW2_MONEY_XY_BIAS; /* 0x3406a: lane 0 = first draw */
	out->pos[1] = origin[1] + (float)r2 + FW2_MONEY_XY_BIAS; /* lane 1 = second draw */
	out->pos[2] = origin[2] + FW2_MONEY_Z;
	out->vel[0] = out->vel[1] = 0.0f;
	out->vel[2] = FW2_MONEY_VZ;
	out->cash = slider > 0 ? slider : FW2_MONEY_CASH_DEFAULT; /* 0x3409e..0x340af */
	out->name = FW2_MONEY_NAME;
	return 1;
}

static uint64_t bits(float v)
{
	union {
		float f;
		uint32_t u;
	} c = {.f = v};
	return c.u;
}

void fun_world2_attach_args(FxEntity prop, FxEntity car, int32_t height_cm, uint64_t args[14])
{
	for (int i = 0; i < 14; ++i) args[i] = 0;
	args[0] = prop.slot[0];
	args[1] = prop.slot[1];
	args[2] = car.slot[0];
	args[3] = car.slot[1];
	args[4] = (uint64_t)(int64_t)FW2_ATTACH_BONE;                       /* 0x9edb1 */
	args[5] = 0;                                                        /* 0x9ede5: x/y offset 0 */
	args[6] = bits((float)height_cm / FW2_HEIGHT_DIV);                  /* 0x9ed94..0x9edea: z */
	args[13] = FW2_ATTACH_ROT_ORDER;                                    /* 0x9ee03 */
}

int fun_world2_height_attach(FxEntity prop, FxEntity car, int32_t height_cm)
{
	if (!fx_valid(prop) || !fx_valid(car)) return 0;
	if (prop.slot[0] == car.slot[0] && prop.slot[1] == car.slot[1]) return 0; /* 0x9ed70 */
	uint64_t out[4];
	uint64_t detach[4] = {prop.slot[0], prop.slot[1], 1, 1};
	uint64_t prep[5] = {prop.slot[0], prop.slot[1], 0, 1, 0};
	uint64_t args[14];
	fun_world2_attach_args(prop, car, height_cm, args);
	fx_native(FW2_N_DETACH, detach, 4, out);        /* 0x9ee23 */
	fx_native(FW2_N_ATTACH_PREP, prep, 5, out);     /* 0x9ee38 */
	fx_native(FW2_N_ATTACH, args, 14, out);         /* 0x9ee4b */
	return 1;
}
