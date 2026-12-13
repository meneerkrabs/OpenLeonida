#ifndef OL_BODYGUARD_VEH_H
#define OL_BODYGUARD_VEH_H
/* Bodyguard vehicle building blocks of leonida06-menu.elf: the vehicle creation of "Vehicle attackers"
 * (kBodyguardAttackers, group 8 case 10) and the chauffeur row (kBodyguardOtherPeds, "Chauffeur to waypoint",
 * group 8 case 0xe). Decomp in parity/v06/rea/leonida06-menu-decompiled.zip (Ghidra address = menu .text + 0x100000).
 *
 *   FUN_0015cca6 (.text 0x5cca6)  waypoint reader            bv_waypoint
 *   FUN_0019b396 (.text 0x9b396)  waypoint + ground z        bv_waypoint_z
 *   FUN_0015e9d9 (.text 0x5e9d9)  ground probe, native 0x71739e0   bv_ground
 *   FUN_0015b90e (.text 0x5b90e)  heading = atan2(a, b)      bv_atan2
 *   FUN_0019bc68 (.text 0x9bc68)  queue a vehicle request    bv_queue_request
 *   FUN_0013e60e (.text 0x44195..0x44b9b)  request poll + pool match + handle   bv_queue_tick
 *   FUN_0019b27c / FUN_0016395b   release a vehicle slot     bv_slot_release
 *   FUN_0015d082 (.text 0x5d082)  model hash -> model id     bv_model_id
 *   FUN_0015d11c (.text 0x5d11c)  ped create block + game 0x57a8970   bv_ped_create
 *   FUN_0019bec5 (.text 0x9bec5)  chauffeur drive task, already built as bm_chauffeur_task
 *
 * Nothing is wired: the table rows still point at the existing inert actions (this module may not touch them).
 * Script thread only. Handlers are runtime addresses (dispatcher immediate + 0x400000); plain functions and game
 * words are absolute. State is held in the caller's structs. */
#include <stdint.h>
#include "fx.h"

/* ---- addresses ---- */
#define BV_A_WAYPOINT_CTX 0x0b392958u  /* site .text 0x5ccaf: pointer; byte +0x14a != 0 = no waypoint, floats +0xd0 / +0xd4 */
#define BV_N_GROUND 0x71739e0u         /* v0.6 0x5ea13: 4 slots {xy, z, 1, &out_z}, status int in out[0]; 2 = ground found */
#define BV_A_LOCAL_PED 0x0e0dbcb0u     /* site .text 0x9bc7d */
#define BV_F_PED_CREATE 0x057a8970u    /* plain function, .text 0x5d1bc: (&request 0x400 bytes) -> ped object or 0 */
#define BV_F_PED_INIT 0x023cd9a0u      /* plain function, .text 0x5d223: (obj, 0, 0) */
#define BV_F_RELEASE_A 0x01c32910u     /* plain function, .text 0x5d244: (request +0x130, &request +0x130) */
#define BV_F_VEH_REQUEST 0x071dd370u   /* plain function, .text 0x44b5d: (&request, &result, &status) -> int */
#define BV_F_DELETE_VEHICLE 0x02cca6b0u /* plain function, .text 0x639c3 */
#define BV_N_VEHICLE_OF 0x6eeeb50u     /* v0.6 0x9b386 / 0x9b44d: {ped, 0, 0} 3 slots */
#define BV_N_MODEL_REQUEST 0x70d1e10u  /* v0.6 0x9bbee: via 0x69ff0 {model, 0} 2 slots, REQUEST_MODEL */
#define BV_N_MODEL_LOADED 0x70d0cd0u   /* v0.6 0x4429d */
#define BV_N_MODEL_RELEASE 0x70d6590u  /* v0.6 0x9efeb via FUN_0015d01a */
#define BV_N_WARP 0x6eed140u           /* v0.6 0x9f029: {ped, veh, seat} 5 slots */
#define BV_A_REG_COUNT 0x0e961804u     /* site .text 0x5d082: model registry, stride 0x58 */
#define BV_REG_STRIDE 0x58u
#define BV_REQ_SIZE 0x400u             /* the ped create request is 0x400 zeroed bytes */
#define BV_VEH_SNAP_MAX 0x400u         /* pool snapshot buffer 0x282e28 */
#define BV_VEH_SLOTS 4                 /* vehicle handles 0x284140..0x28417f */
#define BV_VEH_POOL 0x0dc27180u        /* vehicle pool, site .text 0x44195 */

/* ---- constants (rodata) ---- */
#define BV_PROBE_Z 1500.0f             /* 0xd37fc: z the ground probe starts from */
#define BV_Z_BASE (-0.9f)              /* 0xd39e4 */
#define BV_Z_PROBE (30.0f)             /* 0xd3798: z + 30 is the probe height of the spawn spot */
#define BV_Z_GROUND 0.3f               /* 0xd39bc */
#define BV_MATCH_R2 900.0f             /* 0xd399c: the created vehicle must appear within 30 m (squared) */
#define BV_POS_SCALE 32.0f             /* 0xd3a74 */
#define BV_REQ_GIVEUP_TICKS 0x4b0u     /* state timers: 0x4b0 ticks, 600 when word 0x24ea28 == 0 */
#define BV_REQ_GIVEUP_TICKS_SLOW 600u

/* ---- pure ---- */
float bv_atan2(float a, float b);                       /* FUN_0015b90e: a = xmm0, b = xmm1; 0 when both are 0 */
int bv_waypoint(float out[2]);                          /* FUN_0015cca6: 1 = waypoint set */
/* FUN_0019b396: p = {x, y, z} (in), the z is replaced by the ground z (or kept as param_2[2] = fallback when the
 * probe did not find ground). 0 = no waypoint (v0.6 toasts "Set a waypoint first"; *toast set to 1). */
int bv_waypoint_z(float p[3], const float fallback[3], int *toast);
int bv_ground(float x, float y, float probe_z, float *out_z); /* FUN_0015e9d9: returns the status (2 = ground found) */

/* ---- vehicle request (FUN_0019bc68) ---- */
typedef struct BvQueue {
	int32_t state;                 /* 0x282e00: 0 idle, 1 request issued, 2 wait for the vehicle to appear */
	int32_t slot;                  /* 0x282e04 */
	uint64_t model;                /* 0x282e10 */
	int32_t delete_after;          /* 0x282e08: 1 = remove the vehicle as soon as it exists */
	int32_t timer;                 /* 0x282e0c */
	float pos[3];                  /* 0x282e18..20 */
	float heading;                 /* 0x282e24 */
	uint32_t snap[BV_VEH_SNAP_MAX];/* 0x282e28 */
	uint32_t slot_mask;            /* 0x1842a0: bit n set when slot n holds the helicopter */
	uint64_t slot_h[BV_VEH_SLOTS][2]; /* 0x284140: handles */
	uint32_t release_mask;         /* 0x284180: slots whose car could not be removed yet */
} BvQueue;
#define BV_HELI_HASH 0x7261f9eaa39b720eull
void bv_queue_reset(BvQueue *q);
/* FUN_0019bc68(dist, z_off, model, slot, player, pos): 1 = queued. fwd = the local ped's +0x50/+0x54 vector read from
 * game memory by the caller via bv_local_forward. Fails (0) when a request is already pending or the slot release
 * (FUN_0019b27c) did not succeed. */
int bv_local_forward(float fwd[2]);
int bv_queue_request(BvQueue *q, float dist, float z_off, uint64_t model, int slot, FxEntity player, const float pos[3],
                     const float fwd[2]);
/* The pure part of the above: fills pos/heading/slot_mask for given inputs (probe_found / ground_z from the probe). */
void bv_queue_place(BvQueue *q, float dist, float z_off, const float fwd[2], const float pos[3], int ground_found,
                    float ground_z);
int bv_slot_release(BvQueue *q, int slot, FxEntity player); /* FUN_0019b27c: 1 = released */
/* Request building: the 0xb0-byte request 0x2848f0 (model +0, i32 -1 at +0x1c, xy +0x20, z +0x28, heading +0x30,
 * bytes +0x3a and +0x45 = 1, float 3.0 at +0x54). */
void bv_veh_request_block(const BvQueue *q, uint8_t block[0xb0]);
typedef struct BvTick { int created; FxEntity handle; int giveup; } BvTick;
/* One state step of .text 0x4426e..0x44b9b. pool_snapshot_ok: the vehicle pool has a slot array and <= 0x400 entries. */
BvTick bv_queue_tick(BvQueue *q, int slow_timers);

/* ---- ped creation (FUN_0015d11c) ---- */
uint32_t bv_model_id(uint64_t model_hash);              /* FUN_0015d082: registry lookup, 0 when absent */
void bv_ped_request_block(uint8_t req[BV_REQ_SIZE], uint32_t model_id, const float pos[3], uintptr_t local_ped,
                          const uint32_t heading_tail[3]); /* layout of 0x233b80 */
/* Returns the new ped object (0 when the game refuses). Releases the request resources like the ELF does. */
uintptr_t bv_ped_create(uint32_t model_id, const float pos[3], uintptr_t local_ped, const uint32_t tail[3]);

int bv_ped_prepare(uint64_t model, uint64_t result[2]); /* 0x2ec0430 via fx_call_pair; 1 = accepted */
void bv_ped_start(uint64_t result[2], void *scratch);   /* 0x1d07e80 via fx_call_tail60 */
/* The 12-byte result of bv_ped_prepare (rax, edx) is the `tail` argument of bv_ped_create (FUN_0015d11c param_4). */

/* ---- chauffeur placement (kind 5 of the creation machine, .text 0x44737..0x44edd) ---- */
#define BV_CHAUFFEUR_SEAT (-1)         /* local_48 = -1 for kinds 5 and 6; kind 6 seat = made - 1 */
typedef struct BvChauffeur { int state; int ticks; FxEntity veh, ped; } BvChauffeur;
/* Warps the created ped into the driver seat of the queued car and issues the drive task (bm_chauffeur_task data).
 * Returns the number of natives issued. */
int bv_chauffeur_seat(FxEntity ped, FxEntity veh);

#endif
