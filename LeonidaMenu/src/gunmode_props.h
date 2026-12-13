#ifndef LEONIDA_GUNMODE_PROPS_H
#define LEONIDA_GUNMODE_PROPS_H

#include "fx.h"

/* Weapon > Gun modes and aim: the prop table and the Objects mode (gun mode 10) of the v0.6 weapon block
 * (.text 0x95f54..0x98a1e, FUN_00195f54). See gunmode_props.c for the evidence. */

#define GUNMODE_PROP_COUNT 49u /* the slider "Objects: prop # (0 random)" runs 0..49, row value word 0x182590 */
typedef struct GunmodeProp {
	uint64_t model; /* model hash, the u64 at .rodata 0xfb260 + 16 * index */
	const char* name; /* the u16 at +8 of the entry, an offset into the name pool at .rodata 0xfafe0 */
} GunmodeProp;
extern const GunmodeProp kGunmodeProps[GUNMODE_PROP_COUNT];

/* FUN_00164185 (.text 0x64185): xorshift32 shared by every v0.6 effect, seed 0x9e3779b9, result state % n
 * (0 for n == 0). One generator for the Gun modes block of this port; the other modules keep their own. */
uint32_t gunmode_rng(uint32_t n);

/* .text 0x98b5e..0x98c41: slider value 1..49 picks entry value - 1; 0 (and anything outside 1..49) draws
 * gunmode_rng(49), so an entry 0..48. */
uint32_t gunmode_prop_pick(int32_t slider);

/* Gun mode 10 (Objects), .text 0x98c43..0x98d2c: one prop at aimStart + 2 m along the aim. Returns 1 when the
 * spawn request was accepted, 0 when it was refused (v0.6 plays the refusal sound, 0x98d31). */
int gunmode_props_throw(uint32_t frame, FxVec3 aimStart, FxVec3 dir);

/* Once per tick of the weapon block, after the mode cleanup and before the mode switch: the pending flag only
 * lives in mode 10 (.text 0x96669), expires after 300 frames (600 with an FPS patch, 0x96640..0x96667) and
 * the thrown prop gets its velocity the frame it exists within 8 m of the player (.text 0x968ed..0x9699c). */
void gunmode_props_tick(uint32_t frame, int32_t mode, FxVec3 pos, FxVec3 dir, int fps);

#ifdef GUNMODE_PROPS_TEST
void gunmode_props_reset(void);       /* host tests only: seed and pending state back to the start */
int gunmode_props_pending(void);
#endif

#endif
