#ifndef LEONIDA_GUNMODE_AIM_H
#define LEONIDA_GUNMODE_AIM_H

#include "fx.h"

/* Weapon > Gun modes and aim (v0.6 p82): the four rows of batch 8 that share the trigger state and the muzzle of
 * the big weapon block (v0.6 .text 0x95f54..0x97d47): "Aim snap" (row 12), "Laser sight (L2)" (row 13),
 * "Laser colour" (row 14), "Flamethrower (R2)" (row 17) and the call site of "Impact FX" (row 16, the effect
 * itself is gunmode_ptfx.c). The rows write g_weapon (weapon_menu.h). See gunmode_aim.c.
 *
 * The laser line is drawn by the integrator: hooks.c already has the projected line renderer of the ESP
 * (esp_project + esp_line, the port's form of v0.6 FUN_0015b36e / FUN_0015b4d7, same native and colour table). */

/* v0.6 FUN_0015b36e: world point to normalised screen point; 1 when the point is in front of the camera. */
typedef int GunmodeAimProject(FxVec3 world, float* x, float* y);
/* v0.6 FUN_0015b4d7 via FUN_0019cf9b: one line, colour = index into kEspRgb (the v0.6 table at 0xea730). */
typedef void GunmodeAimLine(float x0, float y0, float x1, float y1, int colour, unsigned alpha);
/* v0.6 .text 0x9ce04..0x9cead: aim point of a ped with a skeleton (the SKEL_Head bone) instead of the chest.
 * Returns 1 when it replaced *point. Optional: without it v0.6 also keeps the chest point (no skeleton, no
 * flag 0x10 at +0xb0, no head index). */
typedef int GunmodeAimHead(uintptr_t pedObject, FxVec3* point);

typedef struct GunmodeAimDraw {
	GunmodeAimProject* project;
	GunmodeAimLine* line;
	GunmodeAimHead* head;
} GunmodeAimDraw;

/* Per-frame snapshot of the weapon block (v0.6 .text 0x95f54..0x98a1e) for the sibling modules of the Gun modes page
 * (gunmode_bullets.c, gunmode_modes.c, gunmode_props.c). Every field is a value the v0.6 block holds in a local at
 * the cited point. Fields a hook runs too early to know are zero (see GunmodeAimExtra). */
typedef struct GunmodeAimFrame {
	uint32_t frame;
	int blocked;
	FxEntity ped;
	FxVec3 pos;               /* player coordinates, [rbp-0xc0] */
	uintptr_t player;         /* local ped object, [rbp-0x1a0] */
	FxEntity vehicle;
	uintptr_t vehicleObj;     /* the object of the player's vehicle, 0 on foot ([rbp-0x68]) */
	int inVehicle;
	uint32_t held, heldFlags; /* held weapon hash and its FUN_0019cba9 flags */
	int l2Window, shooting, shotFlag, trigger, triggerEdge;
	FxVec3 cam, dir;          /* FUN_00167d8f: camera position and forward */
	FxVec3 aimStart;          /* player + 1.2 * dir, z + 0.6: [rbp-0x1d0] */
	FxVec3 rayPoint, laserEnd;
	int rayHit;
	FxEntity hit;             /* the entity the aim ray hit ([rbp-0x90]) */
	uintptr_t target;         /* the hit object, 0 for the player and his own vehicle ([rbp-0x58]) */
	float dist2;              /* [rbp-0x2c]: squared distance player -> ray hit, 1e9 without a hit (.text 0x97bba..0x97c0e) */
	/* Gun mode fire gate (.text 0x966d3..0x9670a): the trigger went down, or is held for 8 frames (never repeating
	 * for Duplicate 9 and Tether 12), and the Gun mode row is not Off. mode is the effective choice (r12d, 0 unless
	 * fire), gunMode the raw row value (r14d). */
	int fire;
	int32_t mode, gunMode;
} GunmodeAimFrame;

/* Sibling effects that live in the same v0.6 block, in the order the block runs them:
 *   active(): any of their rows or state words is on (the OR gate at .text 0x95f54..0x95fbe)
 *   early():  .text 0x96624..0x96a6b, with the aim start known, before the aim snap and the laser ray
 *             (rayHit, hit, target, dist2, fire, mode are not known yet: zero)
 *   mid():    .text 0x97498..0x975f4, after the flamethrower effects, before the shot-recording part
 *   shot():   .text 0x97d7b..0x97ebd, inside the recorded-shot part after Impact FX (shotFlag only)
 *   run():    .text 0x97ebd..0x98a94, the Gun mode switch and what follows it, for a recorded shot or a Gun mode fire
 * Every hook is optional (0). The hooks are only evaluated when installed, so a build without them behaves as before. */
typedef struct GunmodeAimExtra {
	int (*active)(void);
	void (*early)(const GunmodeAimFrame* frame);
	void (*mid)(const GunmodeAimFrame* frame);
	void (*shot)(const GunmodeAimFrame* frame);
	void (*run)(const GunmodeAimFrame* frame);
} GunmodeAimExtra;
void gunmode_aim_set_extra(const GunmodeAimExtra* extra);

/* FUN_0019cba9 (.text 0x9cba9): the flags byte of a weapon hash in the v0.6 weapon list, 0x10 when not listed. */
uint32_t gunmode_aim_weapon_flags(uint32_t hash);
/* FUN_0019cc13 (.text 0x9cc13): the best aligned living ped. animals 0: humans (the Aim snap and Triggerbot call),
 * 1: peds the state table marks as animal (the Revive call). minDot is the least alignment, *point the aim point. */
uintptr_t gunmode_aim_find(FxVec3 cam, FxVec3 dir, FxEntity ped, uint32_t animals, float minDot, FxVec3* point);
/* The pure helpers of the block, shared with the sibling modules (same v0.6 functions, same results): */
uintptr_t gunmode_aim_resolve(FxEntity e);                  /* FUN_0015bae8 */
int gunmode_aim_pointer_ok(uint64_t p);                     /* FUN_0015b09c's acceptance test */
int gunmode_aim_living_ped(uintptr_t obj);                  /* FUN_0015c049 */
int gunmode_aim_living_vehicle(uintptr_t obj);              /* FUN_00165cc8 */
int gunmode_aim_same_ped(uintptr_t obj, FxEntity ped);      /* FUN_0016b1a8 */
float gunmode_aim_sqrt(float x);

/* Install the draw hooks (0 for "not available"). Without project and line the laser ray still runs but nothing
 * is drawn; without head the aim snap aims at the chest. */
void gunmode_aim_set_draw(const GunmodeAimDraw* draw);

/* Once per script tick, in the v0.6 block order: trigger state, flamethrower gate, aim snap, laser, muzzle,
 * flamethrower effects, Impact FX. frame: g_frame. blocked: menu or keyboard open (v0.6 0x128734).
 * dispatcherFlag: the gun-mode flags of the "Gun mode" dispatcher that v0.6 ORs into the laser latch and the
 * Impact FX gate (.text 0x96753..0x96759 and 0x97bad); pass 0 until that module exists. */
void gunmode_aim_tick(uint32_t frame, int blocked, int dispatcherFlag);

/* v0.6 0x49550..0x4957d: the buttons the pad hook hides from the game while the flamethrower owns R2. */
uint32_t gunmode_aim_pad_mask(uint32_t frame, int blocked);

/* v0.6 .text 0x96f2e..0x96f59: colour index of the "Laser colour" row: palette .rodata 0xd4708, values above 7
 * fall back to 0. The index is the one of kEspRgb. */
int gunmode_aim_laser_colour(int32_t choice);
/* RGB of that index as v0.6 stores it at 0xea730 (three bytes per entry), for a line renderer that takes RGB. */
void gunmode_aim_laser_rgb(int colour, uint8_t rgb[3]);
#define GUNMODE_LASER_ALPHA 0xdcu /* FUN_0019cf9b passes 0xdc to FUN_0015b4d7 */

#ifdef GUNMODE_AIM_TEST
void gunmode_aim_reset(void); /* host tests only: forgets latch, trigger, shot and weapon object state */
/* Flags of the last tick, for tests and a status row: bit 0 L2 window, bit 1 laser latch, bit 2 ray hit,
 * bit 3 flamethrower firing, bit 4 shot flag, bit 5 trigger edge. */
int gunmode_aim_last(void);
FxVec3 gunmode_aim_last_muzzle(void);
FxVec3 gunmode_aim_last_end(void);
#endif

#endif
