#ifndef LEONIDA_FUN_WORLD2_H
#define LEONIDA_FUN_WORLD2_H

#include <stdint.h>
#include "fx.h"

/* Fun > Fun world (v0.6 p212, kFunWorld) and Vehicle > Funny car (v0.6 p177, kVehsubFunny): faithful
 * transcription of what the v0.6 menu-ELF does for 9 rows that were still open. Only the pieces that stand on
 * proven building blocks are executable (money-rain request, funny-car height attach). Every row stays inert
 * until its named blocker is gone: fun_world2_blocker(row) says which. Nothing here is wired into a tick. */

typedef enum {
	FW2_NO_GRAVITY,      /* kFunWorld[0]  */
	FW2_METEOR,          /* kFunWorld[1]  */
	FW2_MONEY_RAIN,      /* kFunWorld[3]  */
	FW2_BLACK_HOLE,      /* kFunWorld[5]  */
	FW2_BLACK_HOLE_STR,  /* kFunWorld[6]  */
	FW2_BLACK_HOLE_AIM,  /* kFunWorld[7]  */
	FW2_FUNNY_DISGUISE,  /* kVehsubFunny[0] */
	FW2_FUNNY_HEIGHT,    /* kVehsubFunny[1] */
	FW2_FUNNY_ON,        /* kVehsubFunny[2] */
	FW2_ROWS
} Fw2Row;

/* Named blocker of a row, 0 when it is not blocked. Always non-null for the nine rows today. */
const char* fun_world2_blocker(int row);

/* ---- natives, runtime address = v0.6 dispatcher constant + 0x400000 ---- */
#define FW2_N_SET_ENTITY_VELOCITY 0x6f61490u /* v0.6 0x3817d, 4 slots: gravity/force write of the nearby loop */
#define FW2_N_DETACH 0x6f5b310u              /* v0.6 0x9ee12, 4 slots {prop0, prop1, 1, 1} */
#define FW2_N_ATTACH_PREP 0x6f62a10u         /* v0.6 0x9ee2b, 5 slots {prop0, prop1, 0, 1, 0} */
#define FW2_N_ATTACH 0x6f63bb0u              /* v0.6 0x9ee40, 14 slots, ATTACH_ENTITY_TO_ENTITY */
#define FW2_N_GET_PED_VEHICLE 0x6eeeb50u     /* v0.6 0x43dc2, 3 slots {ped0, ped1, 3} */

/* ---- v0.6 constants (menu-ELF .rodata / .data, address in the comment) ---- */
#define FW2_MONEY_HASH 0xcc8b2ec5037e818dull /* 0x340c0 movabs: request model of the money pickup */
#define FW2_MONEY_PERIOD 45u                 /* 0x3401e: frame % 0x2d == 0 */
#define FW2_MONEY_RAND 11u                   /* 0x3402d: FUN_00164185(0xb) twice, x then y */
#define FW2_MONEY_XY_BIAS (-5.0f)            /* 0xd36e8 */
#define FW2_MONEY_Z (12.0f)                  /* 0xd3a80 */
#define FW2_MONEY_VZ (-1.0f)                 /* 0x3404b: 0xbf800000 */
#define FW2_MONEY_CASH_DEFAULT 1000          /* 0x340af: 0x3e8 when the slider (0x11902c) is <= 0 */
#define FW2_MONEY_SLIDER 0x11902cu           /* menu global of the cash amount (v0.6 .data, no bias) */
#define FW2_MONEY_NAME "Money rain"          /* 0xe4e53 */
#define FW2_HEIGHT_DIV 100.0f                /* 0xd3a7c: slider centimetres -> metres, 0x9ed99 */
#define FW2_ATTACH_BONE (-1)                 /* 0x9edb1: orq $-1 into slot 4 */
#define FW2_ATTACH_ROT_ORDER 2               /* 0x9ee03: slot 13 */

typedef struct Fw2Request {
	uint64_t model;
	float pos[3];
	float vel[3];
	int32_t cash;
	const char* name;
} Fw2Request;

/* Money rain, v0.6 0x3400b..0x340dd: builds the request FUN_001649b1(model, &pos, &vel, cash, name) would get.
 * Returns 0 (nothing built) off the 45-frame cadence. r1/r2 = the two FUN_00164185(11) results. slider is the
 * value of menu global 0x11902c. Pure: does not touch the game. */
int fun_world2_money_request(uint32_t frame, const float origin[3], uint32_t r1, uint32_t r2, int32_t slider,
			     Fw2Request* out);

/* Funny car height, v0.6 FUN_0019ed27 (0x9ed27..0x9ee66): detach, prepare, re-attach prop to car with
 * z = height_cm / 100. 14-slot attach lanes: {prop0, prop1, car0, car1, -1, xy=0, z, 0.., 2}. Returns 0 when the
 * prop and car are the same / either is zero (v0.6 returns 0 and the caller releases), 1 after the three calls. */
int fun_world2_height_attach(FxEntity prop, FxEntity car, int32_t height_cm);

/* Pure lane builder for the attach call, for tests. */
void fun_world2_attach_args(FxEntity prop, FxEntity car, int32_t height_cm, uint64_t args[14]);

#endif
