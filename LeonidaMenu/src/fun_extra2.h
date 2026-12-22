#ifndef LEONIDA_FUN_EXTRA2_H
#define LEONIDA_FUN_EXTRA2_H

#include <stdint.h>
#include "fx.h"

/* Seven rows that stayed blocked: kFunWorld No gravity / Black hole / Black hole strength / Black hole follows aim,
 * kFunInsanity Pinball mode / Blood & gore, kFunAlien Fly UFO. Transcribed from leonida06-menu.elf (v0.6).
 * Handler = v0.6 dispatcher constant + 0x400000 (tools/v06_port.py --verify); plain game functions (0x4113b0, ...)
 * are called with their ELF immediate unchanged. fx2_hole_tick integrates the three Black hole rows; no console run yet.
 * Game state of the menu (the v0.6 .bss tables) lives in the structs below, game memory only through fx.h. */

/* ---- natives, runtime = v0.6 constant + 0x400000 (comment: .text site of the `movl $imm,%edi`) ---- */
#define FX2_N_WAKE 0x708f5f0u         /* v0.6 0x6c598, 2 slots {handle}: wake before a velocity write */
#define FX2_N_VELOCITY 0x6f61490u     /* v0.6 0x6c5de, 4 slots {handle, xy, z} */
#define FX2_N_BH_EFFECT 0x6f55d00u    /* v0.6 0x6b195, 8 slots: ring effect of FUN_0016b112 */
#define FX2_N_IN_VEHICLE 0x6eeeb50u   /* v0.6 0x6e821, 3 slots {ped, 0, 0}: FUN_0016e7f8 */
#define FX2_N_PED_FLAG 0x70374d0u     /* v0.6 0x3962b, 2 slots {handle}: bit 0 = 1 keeps the ped out of the pull */
#define FX2_N_COORDS 0x6f5d2e0u       /* v0.6 0x6af5c, 3 slots {handle, 1}: FUN_0016af25 */
#define FX2_N_CAMERA 0x6f1b410u       /* v0.6 0x67dac, 0 slots: camera position, FUN_00167d8f */
#define FX2_N_DECAL_A 0x7043c40u      /* v0.6 0x34b87, 2 slots {handle} */
#define FX2_N_DECAL_B 0x7055e90u      /* v0.6 0x34bbc, 4 slots {handle, 0x11, 0} */
#define FX2_N_BLOOD_BONE 0x703d8f0u   /* v0.6 0x350c8, 3 slots {handle, bone}: read a bone flag */
#define FX2_N_BLOOD_SET 0x703ee80u    /* v0.6 0x6cb7f, 4 slots {handle, bone, on}: FUN_0016cb0b */
#define FX2_N_BLOOD_WIPE 0x6f4f920u   /* v0.6 0x35057, 2 slots {handle}: mode 2 */
#define FX2_N_UFO_DETACH 0x6f5b310u   /* v0.6 0x6486e, 4 slots {handle, 1, 1} */

/* ---- plain game functions (no bias) ---- */
#define FX2_F_PED_PHYS 0x4113b0u      /* v0.6 .text 0x6c63a (eax): id -> ped physics object */
#define FX2_F_VEH_PHYS 0x574910u      /* v0.6 .text 0x6c691 (eax): id -> vehicle physics object */
#define FX2_F_VEH_OK 0x422430u        /* FUN_00165cc8 */
#define FX2_F_PED_OK_A 0x4226d0u      /* FUN_0015c049 */
#define FX2_F_PED_OK_B 0x897140u      /* FUN_0015c049 */
#define FX2_F_OBJ_HANDLE 0xc962f0u    /* FUN_0015c0bb: (obj, out16, flag) -> handle */
#define FX2_F_PED_CLASS 0x8d3e50u     /* FUN_00169adc: id -> class record */
#define FX2_F_DELETE_OBJECT 0x20748c0u /* FUN_0015e85c tail, 0x5e882 (eax) */
#define FX2_F_DELETE_VEHICLE 0x2cca6b0u /* FUN_0016395b, 0x639c3 (eax) */

/* ---- game memory (absolute) ---- */
#define FX2_G_PED_POOL 0xe0ece80u     /* pointer to the ped pool, FUN_0015b322 */
#define FX2_G_LOCAL_PED 0xe0dbcb0u    /* pointer to the player ped object */
#define FX2_G_CAM_DIR 0xdc26980u      /* 3 floats: camera direction, FUN_00167d8f */
#define FX2_G_BLOOD_CLASS 0xb4f6398u  /* pointer to the 0x1ffff-entry class byte table, mode 2 */
#define FX2_G_POOL_ROOM_A 0xeb58108u  /* FUN_0015c1d8 */
#define FX2_G_POOL_ROOM_B 0xea3a6c0u
#define FX2_G_PED_CLASS_TAB 0xc54ef60u /* byte, FUN_00169adc */

/* ---- constants (rodata address in the comment, floats read back from the ELF by the test) ---- */
#define FX2_GRAV_MAX 96            /* cmp 0x60 in FUN_0016c748 */
#define FX2_GRAV_EVICT_PAD 20.0f   /* rodata 0xd3810: radius + 20 for the eviction test */
#define FX2_GRAV_PERIOD 10u        /* eviction runs when frame % 10 == 0 */
#define FX2_GRAV_PED_BIT 0x10000000u /* ped object +0x228 */
#define FX2_GRAV_OBJ_BIT 0x40u     /* physics object +0x18 */
#define FX2_BH_SLOTS 48            /* cache of entity handles, 0x30 */
#define FX2_BH_MAXD2 4900.0f       /* rodata 0xd3a60: 70 m squared */
#define FX2_BH_BUDGET 16           /* pulls per frame */
#define FX2_BH_MIN_DIST 3.0f       /* rodata 0xd39c0 */
#define FX2_BH_NEAR_STEP 1.5f      /* rodata 0xd36e4 */
#define FX2_BH_RING_D2 64.0f       /* rodata 0xd3608 */
#define FX2_BH_EPS 0.01f           /* rodata 0xd3858 */
#define FX2_BH_STEP_DEFAULT 6.0f   /* rodata 0xd3700: strength <= 0 */
#define FX2_BH_STEP_MAX 33.0f      /* rodata 0xd37a4: strength > 10 */
#define FX2_BH_STEP_MUL 3.0f       /* rodata 0xd39c0: strength * 3 + 3 */
#define FX2_BH_AIM_NEAR 0.5f       /* rodata 0xd3790 */
#define FX2_BH_AIM_FAR 80.0f       /* rodata 0xd39dc */
#define FX2_BH_AIM_MIN 12.0f       /* rodata 0xd3a80 */
#define FX2_BH_AIM_Z 2.0f          /* rodata 0xd37bc */
#define FX2_BH_AIM_RAY 0x1fu       /* pushq 0x1f: ray flags */
#define FX2_BH_AIM_SNAP 1.0f       /* rodata 0xd3650: smoothing when the aim key is held */
#define FX2_BH_AIM_SOFT 0.2f       /* rodata 0xd3808: smoothing of the follows-aim row */
#define FX2_BH_INIT_AHEAD 25.0f    /* rodata 0xd36f4 */
#define FX2_BH_INIT_UP 10.0f       /* rodata 0xd3654 */
#define FX2_BLOOD_SLOTS 32         /* cmp 0x20 */
#define FX2_BLOOD_EXPIRE_D2 2025.0f /* rodata 0xd3688: 45 m squared */
#define FX2_BLOOD_BUDGET 4         /* pushq 4 at 0x34ac7 */
#define FX2_BLOOD_SCAN 0x259       /* local ped plus 600 pool entries */
#define FX2_BLOOD_RANGE_M1 900.0f  /* rodata 0xd4d98[1] */
#define FX2_BLOOD_RANGE_M2 1600.0f /* rodata 0xd4d98[0] */
#define FX2_BLOOD_RING 0x40        /* mode 2 memory of ids, 0x255ccc */
#define FX2_BLOOD_DECAL_SLOT 0x11  /* slot 2 of FX2_N_DECAL_B */
#define FX2_UFO_TABLE 16           /* handle table 0x146848 */

typedef struct Fx2Vec3 { float x, y, z; } Fx2Vec3;

/* ===== No gravity: v0.6 0x33033 (toggle 0x1559c0), table 0x1550b0 of FUN_0016c748 / FUN_0016c5ee ===== */
typedef struct Fx2GravEntry {
	uint64_t obj; /* entity object pointer, +0 */
	int32_t id;   /* object +0x9c, +8 */
	uint8_t type; /* object +0x30, +0xc */
	float saved;  /* saved +0x438 of the vehicle physics object, +0x10 */
	uint32_t stamp; /* +0x14, used by the force loop (not ported) */
} Fx2GravEntry;
typedef struct Fx2Grav {
	int32_t count;        /* 0x1550b0 */
	uint32_t obj_cursor;  /* 0x1559c4: rotating index over the object pool */
	uint64_t own_vehicle; /* the player's vehicle object (excluded from the vehicle scan) */
	Fx2GravEntry e[FX2_GRAV_MAX];
} Fx2Grav;

/* FUN_0016c6f5: xy distance of the object to (cx, cy) within r. */
int fx2_grav_in_range(float r, uint64_t obj, const float c[3]);
/* FUN_0016c748: mark and remember one entity. Returns 1 when it was added. */
int fx2_grav_add(Fx2Grav* g, uint64_t obj);
/* FUN_0016c5ee: restore and forget entry idx (swap with the last one). */
void fx2_grav_remove(Fx2Grav* g, int idx);
/* 0x130dca.c:1366-1416. on = toggle, radius = menu float 0x1186ac... (v0.6 global 0x2186ac), centre = xy of the scan,
 * centre = player position xyz, skip = 32 blocklist entries of 0x18 bytes at 0x254db0 (handle in the first 16, may be 0).
 * Off: restore everything. On: evict stale entries every 10th frame, then add peds, vehicles and objects of the pools
 * (1394-1477). The random force loop (1478-1535) is not in here. */
void fx2_grav_tick(Fx2Grav* g, int on, uint32_t frame, float radius, const float centre[3], const uint64_t (*skip)[3]);

/* ===== Black hole: toggle 0x1585f8, FUN_0013831f tail 0x39b85 ===== */
typedef struct Fx2Hole {
	int32_t active;            /* 0x258600 */
	float target[3];           /* 0x258608: the pull point */
	uint32_t cursor;           /* 0x258618: round robin over the cache */
	uint64_t cache[FX2_BH_SLOTS][2]; /* 0x258620: entity handles */
} Fx2Hole;

/* The step the pull uses (0x13831f.c:948-952; strength = menu global 0x119404). */
float fx2_bh_step(int32_t strength);
/* 0x13831f.c:879-896: first activation: initial pull point from camera direction. */
void fx2_hole_tick(void);
void fx2_nearby_gravity(void);
void fx2_bh_off(Fx2Hole* h);   /* 0x13831f.c:880-884: toggle off clears the 800 byte block */
void fx2_bh_init(Fx2Hole* h, const float player[3], const float cam_dir[3]);
/* 0x13831f.c:913-946: smoothing of the pull point towards the aim. hit/hit_pos from the ray (hit = 0: miss, 80 m).
 * t = 1.0 (aim key held) or 0.2 (follows aim row), i.e. the row picks which one; the caller gates on 0x228734 == 0. */
void fx2_bh_aim_target(float target[3], const float cam_pos[3], const float cam_dir[3], float t, int hit,
		       const float hit_pos[3]);
/* Runs the ray (fx_ray from 0.5 m to 80 m along the view, ignore = player) and the smoothing. Returns 1 on a hit. */
int fx2_bh_aim(Fx2Hole* h, const uint64_t player[2], float t);
/* FUN_001624a5 distance squared of the object to the pull point, writes the object position. */
float fx2_bh_d2(uint64_t obj, const float target[3], float pos[3]);
/* 0x13831f.c:962-974: is this entity allowed in the cache (type 2/3/4, not one of the four excluded objects,
 * within 70 m, vehicle FUN_00165cc8 / ped FUN_0015c049). Returns 1 when it may stay. */
int fx2_bh_eligible(uint64_t obj, const float target[3], const uint64_t excl[3]);
/* FUN_0016e844 + FUN_0016c56f: velocity towards the pull point. wake = 1 for non-peds and for peds that got the
 * flag. Returns the velocity that was sent (for tests). */
Fx2Vec3 fx2_bh_force(const Fx2Hole* h, float step, const uint64_t handle[2], const float pos[3], int wake);
/* One frame of 0x13831f.c:962-1010: drop ineligible cache entries (excl = the three excluded objects), then pull up to
 * 16 entries round robin: ped in a vehicle is dropped, ped with FX2_N_PED_FLAG bit 0 is pulled without wake, other
 * peds get the ring effect once per frame when farther than 8 m from origin, vehicles/objects are pulled with wake.
 * Returns the number of velocity writes. */
int fx2_bh_frame(Fx2Hole* h, float step, const float origin[2], const uint64_t excl[3]);

/* ===== Pinball: FUN_0016e954 (lr_swap_begin in loose_rows.c), hit source of 0x13831f ===== */
/* FUN_00169adc: ped object -> bit 1 of +0x5ac of its weapon slot record (0 when any link is missing). */
int fx2_ped_object_flag(uint64_t ped_obj);
struct LrSwap;
/* 0x13831f.c:1253-1255 / 1342: position of the hit entity (FUN_0016af25) and lr_swap_begin with the player's flag.
 * player = handle that gets the proof swap, hit = handle of the thing that was hit (position source). Returns 0 when the entity has no position. */
int fx2_pinball_hit(struct LrSwap* s, const uint64_t player[2], const uint64_t hit[2], int forcefield, int pinball,
		    uint32_t tick);

/* ===== Blood & gore: owned decal roster 0x155dd0 (32 x 0x28), FUN_0016cac7 / FUN_0016cb0b ===== */
typedef struct Fx2BloodEntry {
	uint64_t obj;       /* +0x00 */
	int32_t id;         /* +0x08 */
	uint64_t handle[2]; /* +0x10 */
	uint8_t bones;      /* +0x20: bit per bone, FX2_N_BLOOD_BONE result bit 0 */
} Fx2BloodEntry;
typedef struct Fx2Blood {
	uint32_t cursor;               /* 0x155cc8 */
	Fx2BloodEntry roster[FX2_BLOOD_SLOTS]; /* 0x155dd0 */
	uint32_t ring_pos;             /* 0x255dcc */
	int32_t ring[FX2_BLOOD_RING];  /* 0x255ccc */
} Fx2Blood;
extern const uint8_t fx2_blood_bones[3]; /* rodata 0xfbcf4 */
int fx2_decal_valid(const Fx2Blood* b, int i);              /* FUN_0016cac7 */
void fx2_decal_set(const Fx2Blood* b, int i, int clear);    /* FUN_0016cb0b: clear = 1 sets every bone to 1 */
void fx2_blood_release_all(Fx2Blood* b);                    /* 0x3498d..0x349c3, on a choice change */
/* 0x34ac9..0x34bd2 (mode 1): re-stamp or release up to 4 owned entries. player = xy. Returns entries still owned. */
int fx2_blood_expire(Fx2Blood* b, const float player[2]);
/* FUN_0015c0bb: handle of an object through 0xc962f0 (budget in/out). */
int fx2_obj_handle(uint64_t obj, uint64_t out[2], int* budget);
/* 0x34bdc..0x34e..: producer, every 4th frame. mode 1 = Extra gore (own roster), mode 2 = No gore (ring of ids).
 * Scans the local ped and the 600 pool entries for one ped inside 30 m (mode 1) / 40 m (mode 2). Returns 1 when one
 * ped was marked. frame & 3 must be 0, the caller gates. */
int fx2_blood_produce(Fx2Blood* b, int mode, const float centre[3]);

/* ===== Fly UFO: spawn and flight state machine 0x5900..0x6abc, teardown FUN_00164827 ===== */
typedef struct Fx2Ufo {
	int32_t active;        /* 0x1465d4 */
	int32_t state;         /* 0x1465f8: 0 idle, 1 spawning, 2 prop waiting, 3 .., 4 flying */
	int32_t state_frame;   /* 0x1465fc */
	uint64_t vehicle[2];   /* 0x146608: the heli being flown */
	uint64_t prop[2];      /* 0x146618: the UFO prop attached to it */
	uint64_t pair2[2];     /* 0x146628 */
	int32_t word_600;      /* 0x146600 */
	uint64_t saved_vehicle[2]; /* 0x141040: heli the player still sits in */
	int32_t latch;         /* 0x146638 */
	uint64_t table[FX2_UFO_TABLE][2]; /* 0x146848 */
} Fx2Ufo;
/* Reason the flight half stays inert. Never null. */
const char* fx2_ufo_blocker(void);
/* FUN_00164827 teardown of an Fx2Ufo, game side: detach the prop, forget and delete it, release/delete the heli.
 * player = handle of the player ped (FUN_0016395b keeps the vehicle the player sits in). Clears the struct. */
void fx2_ufo_teardown(Fx2Ufo* u, const uint64_t player[2]);

/* One line per row: blocker text or "" when the port is complete. */
typedef enum { FX2_NO_GRAVITY, FX2_BH, FX2_BH_STR, FX2_BH_AIM, FX2_PINBALL, FX2_BLOOD, FX2_UFO, FX2_ROWS } Fx2Row;
const char* fx2_row_blocker(int row);

#endif
