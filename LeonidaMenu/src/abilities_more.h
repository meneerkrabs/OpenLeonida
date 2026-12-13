#ifndef OL_ABILITIES_MORE_H
#define OL_ABILITIES_MORE_H
/* Abilities rows that loose_rows.c leaves open, transcribed from leonida06-menu.elf (decomp in
 * parity/v06/rea/leonida06-menu-decompiled.zip, Ghidra address = menu .text + 0x100000).
 *
 *   Ghost rider  colour tint FUN_0019b9ca (.text 0x9b9ca), vehicle validity FUN_00165cc8 (0x65cc8),
 *                ped's vehicle lookup at the head of FUN_00199239, tint after each looped effect start (0x9b8f3)
 *   Superman     pose state machine FUN_0019a193 (0x9a193): words 0x1823a4 state, 0x1823a8 frames, 0x1823ac clip;
 *                clip lookup FUN_00172a60 / FUN_00172bee / FUN_00175470 (registry reads)
 *   Hulk punch   the two melee consumers in FUN_0013831f: vehicle acquire + impulse (0x3a439..0x3b31f) and the
 *                ped-hit consumer (0x3b31f..0x3b5e2); impulses come from weapon_funguns.c
 *
 * Nothing is wired into a tick or a table; existing files are untouched. Script thread only. Handlers are runtime
 * addresses (dispatcher immediate + 0x400000). The module holds no state except what the caller passes in. */
#include <stdint.h>
#include "fx.h"
#include "loose_rows.h"

/* ---- Ghost rider ---- */
#define AM_N_TINT 0x6f4f140u           /* v0.6 0x9bacb: 5 slots {effect handle, R, G, B, 0}, channels as float / 255 */
#define AM_F_VEH_LAYOUT 0x422430u      /* plain function, site .text 0x65cc8: vehicle id (+0x9c) -> layout */
#define AM_TINT_WORD_RAINBOW 6         /* menu word 0x184274 == 6 cycles the hue (FUN_0019bb39, .text 0x9bb39) */
#define AM_TINT_RAINBOW_HANDLES 28u    /* loop of 0x1c calls at .text 0x99888..0x998c3 */
extern const uint8_t am_tint_table[5][3]; /* rodata 0x10224c, word 1..5 */
/* 1 when word > 0; rgb = the three channel bytes (rainbow: three phases 60 apart of the 180-tick triangle) */
int am_tint_rgb(int word, uint32_t tick, int double_rate, uint32_t rgb[3]);
/* Fills the 5 slots. Returns 0 (nothing to send) unless handle > 0 and word > 0. */
int am_tint_args(int32_t handle, int word, uint32_t tick, int double_rate, uint64_t a[5]);
int am_tint_apply(int32_t handle, int word, uint32_t tick, int double_rate);
/* .text 0x99880..0x998c3: every 3rd (6th at double rate) tick, only for word 6, over the 28 effect handles: handles[0..19] =
 * the five LrFxGroup tables at 0x182c70 (4 each, stride 0x18, handles at +8), handles[20..27] = the 8 words at 0x182d38 */
int am_tint_rainbow_tick(const int32_t handles[AM_TINT_RAINBOW_HANDLES], int word, uint32_t tick, int double_rate);

int am_vehicle_valid(uintptr_t obj); /* FUN_00165cc8 */
/* Head of FUN_00199239: GET_VEHICLE_PED_IS_IN {ped, 0, 0} (3 slots), kept only when the object is a valid vehicle. */
int am_ghost_vehicle(FxEntity ped, FxEntity *veh);
/* lr_ghost_tick with the vehicle lookup in front and the colour tint behind: every effect handle that lr_ghost_tick
 * started this tick (looped groups only) gets the tint, like FUN_0019b7db does at 0x9b8f3. */
void am_ghost_tick(LrGhost *st, FxEntity ped, int ghost, int body_choice, int wheel_choice, int scale_word,
                   int tint_word, uint32_t tick, int double_rate);

/* ---- Superman pose ---- */
#define AM_N_ANIM_PLAYING 0x6f63630u   /* v0.6 0x9a22c: IS_ENTITY_PLAYING_ANIM {ped, dict, clip, 1} 5 slots */
#define AM_N_VEHICLE_OF 0x6eeeb50u     /* v0.6 0x9a28b: {ped, 0, 0} 3 slots via 0x9a0df */
#define AM_N_CLEAR_TASKS 0x711db30u    /* v0.6 0x9a2a5: {ped, 0, 0} 4 slots via 0x9a0df, only when no vehicle */
#define AM_N_ANIM_RELEASE 0x70d0d30u   /* v0.6 0x9a2c0: {dict, 0} 2 slots via 0x5d01a */
#define AM_N_ANIM_REQUEST 0x70d1830u   /* v0.6 0x9a2f8: {dict, 0} 2 slots via 0x5d01a */
#define AM_N_ANIM_REQUEST2 0x70d12e0u  /* v0.6 0x9a30e: {dict, 0} 2 slots, tail call after the request answered 1 */
#define AM_N_ANIM_LOADED 0x70d1940u    /* v0.6 0x9a1d8: {dict, 0} 2 slots via 0x5d01a */
#define AM_N_TASK_PLAY 0x713e140u      /* v0.6 0x6b027: TASK_PLAY_ANIM {ped, &block} 3 slots, block 0x98 bytes */
#define AM_SUPERMAN_DICT 0x7acdb4fau   /* dictionary joaat at .text 0x9a1dd */
#define AM_SUPERMAN_CLIP_PREF 0x44e21c90u /* preferred clip, .text 0x9a34f */
#define AM_SUPERMAN_PERIOD 15u         /* frames % 15 == 2 starts the clip, .text 0x9a1c8 */
#define AM_REG_ALIAS_COUNT 0x0ea3df00u /* site .text 0x72a60: absolute game words, not natives */
#define AM_REG_ALIAS_TABLE 0x0ea3df08u
#define AM_REG_MAP_COUNT 0x0eab7a18u
#define AM_REG_MAP_KEYS 0x0eab7a10u
#define AM_REG_MAP_VALS 0x0eab7a00u
#define AM_REG_OBJ_PTRS 0x0eab79c0u
#define AM_REG_OBJ_STRIDE 0x0eab79c8u
#define AM_REG_OBJ_COUNT 0x0eab79ccu
#define AM_REG_OBJ_BITS 0x0eab79e0u
#define AM_F_CTX_ROOM_POOL 0x0dc27100u /* FUN_00161d96: pool word, room when +0x10 + 400 < +0xc */
typedef struct AmSuper { int32_t state, frames, clip; } AmSuper; /* 0x1823a4 / 0x1823a8 / 0x1823ac */
uint64_t am_registry_lookup(uint32_t id);                         /* FUN_00172a60: 0 when absent */
int am_registry_collect(uint64_t obj, uint32_t *out, unsigned max); /* FUN_00172bee: total entries, first max copied */
int am_registry_has(uint64_t obj, uint32_t value);                 /* FUN_00175470 */
int am_ctx_room(void);                                             /* FUN_00161d96 */
/* FUN_0019a193(ped, on). frames is incremented by the flight code (0x400ed) and zeroed at 0x400a6, not here.
 * Returns the new state. */
int am_superman_pose(AmSuper *st, FxEntity ped, int on);
void am_superman_play(FxEntity ped, uint32_t dict, uint32_t clip); /* FUN_0016af9d: the 0x98 byte block + TASK_PLAY_ANIM */

/* ---- Hulk punch consumers ---- */
#define AM_N_LAST_HIT 0x7046ca0u       /* v0.6 0x3b33e: {ped, 0}->entity the player's last hit, 2 slots */
#define AM_N_HEALTH 0x6f5d3f0u         /* v0.6 0x3b36f: {entity} 2 slots -> int (via 0x689ee) */
#define AM_N_HIT_BY 0x6f6fcf0u         /* v0.6 0x3b24b: {target, owner, 0, 0} 6 slots, bit 0 */
#define AM_N_MARK 0x6f6dc80u           /* v0.6 0x3b1cb: {target} 2 slots */
#define AM_N_KILL 0x6f5e690u           /* v0.6 0x3b498: {target, 0, owner, 0, 0} 7 slots */
#define AM_N_PED_FLAG 0x70374d0u       /* v0.6 0x3b70e: {target} 2 slots (via 0x689ee), bit 0; super punch kills when clear */
#define AM_N_LAST_VEHICLE 0x719f040u   /* v0.6 0x3af89: 0 slots -> the player's last vehicle, skipped by the scan */
#define AM_N_COORDS 0x6f5d2e0u         /* v0.6 0x5c60d: {entity, 1} 3 slots */
#define AM_N_WEAPON_ID 0x717d7e0u      /* v0.6 0x5c1c2: {ped, &id, 0, 0, 0} 5 slots (FUN_0015c18a) */
#define AM_A_LOCAL_PED 0x0e0dbcb0u     /* site .text 0x5c6c3: pointer to the local ped object */
#define AM_A_VEH_POOL 0x0dc27180u      /* site .text 0x3a503: vehicle pool */
#define AM_F_HANDLE_OF 0xc962f0u       /* plain function, site .text 0x5c0e2: object -> handle (obj, out, flag) */
#define AM_PUNCH_RADIUS2 20.25f        /* rodata 0xd36b8 */
#define AM_PUNCH_DZ2 9.0f              /* rodata 0xd385c */
#define AM_PUNCH_CONE 0.3f             /* rodata 0xd39bc */
#define AM_PUNCH_POS_SCALE 32.0f       /* rodata 0xd3a74: short at +0x7c / +0x7e times 32 added to the float at +0x70 / +0x74 */
#define AM_PUNCH_MIN_SPEED 0.01f       /* rodata 0xd3858 */
#define AM_PUNCH_WINDOW_CAR 0x15u      /* ticks a car target stays armed, .text 0x3b212 */
#define AM_PUNCH_WINDOW_PED 0x1fu      /* ticks a ped hit stays armed, .text 0x3b3da */
#define AM_PUNCH_PHASES_CAR 3
#define AM_PUNCH_PHASES_PED 4
#define AM_PUNCH_POOL_CAP 700u         /* .text 0x3afb5 */
#define AM_PUNCH_MODEL_TABLE_FIRST 318 /* FUN_00169c26 excludes models at indices 318..326 of the 16 byte table at 0xf1e30 */
extern const uint64_t am_punch_excluded_models[9];
extern const uint32_t am_melee_weapon_ids[34];          /* flagged entries of the weapon table 0xef550 (FUN_0016e906) */

typedef struct AmPunch {
	uint64_t car_h[2]; int32_t car_hp0; uint32_t car_stamp; int32_t car_edge, car_phase; float car_dir[2]; /* 0x2591e0.. */
	uint64_t ped_h[2]; int32_t ped_hp0; uint32_t ped_stamp; int32_t ped_phase; uint32_t ped_start;       /* 0x1591b0.. */
	float ped_dir[2];
} AmPunch;
typedef struct AmPunchIn {
	uint32_t tick;
	int super_punch, explosive, kill;  /* words 0x158920 / 0x158924 / 0x158928 */
	int slider;                        /* word 0x119408 */
	uint32_t buttons;                  /* word 0x128974 */
	int32_t pad_block;                 /* word 0x128734 */
	int wait_hit;                      /* word 0x218004 */
	FxEntity player;
	float me[3];                       /* player coordinates (local_d8) */
	int32_t *stats;                    /* optional counters 0x21a4dc[0..2] (hit, wait, timeout) */
	int in_vehicle;                    /* the player sits in a vehicle (v0.6 local_e0) */
	int forcefield, pinball, veh_flag; /* lr_swap_begin inputs: words 0x24f0d0 / 0x24f0d4, FUN_00169adc result */
	LrSwap *swap;
} AmPunchIn;
int am_weapon_is_melee(FxEntity ped);                      /* FUN_0016e906 + FUN_0015c18a */
int am_player_dir(float out[2]);                           /* FUN_0015c6b0: velocity direction, 0 when slower than 0.01 */
int am_punch_excluded(uintptr_t vehicle_obj);              /* FUN_00169c26 */
/* The vehicle scan of .text 0x3a508..0x3a9xx. Returns the object of the nearest valid vehicle in front, or 0. */
uintptr_t am_punch_scan(const float me[3], const float fwd[2], uintptr_t skip_obj);
FxEntity am_handle_of(uintptr_t obj);                      /* FUN_0015c0bb, flag 0 then 1 */
void am_punch_reset(AmPunch *st);
/* One tick of both consumers, in v0.6 order (FUN_0013831f 0x39f08..0x3b5e2). */
void am_punch_tick(AmPunch *st, const AmPunchIn *in);

#endif
