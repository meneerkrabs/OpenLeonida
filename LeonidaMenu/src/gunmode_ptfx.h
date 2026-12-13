#ifndef LEONIDA_GUNMODE_PTFX_H
#define LEONIDA_GUNMODE_PTFX_H

#include "fx.h"

/* Particle-effect request of the v0.6 Weapon Menu: helper FUN_0019d04b (.text 0x9d04b..0x9d10e) and the asset
 * table of "Gun modes and aim > Effects > Impact FX" (.data.rel.ro 0x1022d0). Shared by the Impact FX row
 * (gunmode_aim.c, call site .text 0x97d47) and "Firework muzzle" (call site .text 0x97d76).
 *
 * One entry of the table: the dictionary hash and the particle name hash, both 32-bit. */
typedef struct GunmodePtfxAsset {
	uint32_t dict, ptfx;
} GunmodePtfxAsset;
#define GUNMODE_IMPACT_COUNT 12u /* 0 Off + 11 effects; choices 1..11 reach the call, see gunmode_ptfx_impact */
extern const GunmodePtfxAsset kGunmodeImpactFx[GUNMODE_IMPACT_COUNT];

/* FUN_0019d04b: asks the game whether the dictionary is loaded. Not loaded: at most every 16th frame it is
 * requested and nothing is started. Loaded: the dictionary is selected and the effect is started at pos with
 * rotation (rotA, rotB) and scale. Returns 1 when the effect was started, else 0. */
int gunmode_ptfx_fire(uint32_t dict, uint32_t ptfx, FxVec3 pos, float rotA, float rotB, float scale,
                      uint32_t frame);
/* The Impact FX call site (.text 0x97d14..0x97d47): choice 1..11, no rotation, scale 1.0. */
int gunmode_ptfx_impact(int32_t choice, FxVec3 pos, uint32_t frame);

#ifdef GUNMODE_PTFX_TEST
void gunmode_ptfx_reset(void); /* host tests only: forgets the started counter */
int gunmode_ptfx_started(void);
#endif

#endif
