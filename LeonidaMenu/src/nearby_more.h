#ifndef LEONIDA_NEARBY_MORE_H
#define LEONIDA_NEARBY_MORE_H

#include <stdint.h>
#include "fx.h"

/* Nine rows that spawn_nearby.c / fun_world2.c left inert: kFunNearby[8..10] (Strip nearest / nearby / loop),
 * kVehsubFunny[0..2] (Disguise, Height, Disguise my car) and kVehsubSpawnOptions[1/3/4] (Aircraft in the air,
 * Random style, Spawn customized). Everything is transcribed from leonida06-menu.elf (v0.6); natives are the v0.6
 * dispatcher constant + 0x400000 (tools/v06_port.py --verify). Game access only through fx.h and a NmOps table so
 * the same code runs in host tests. Only the Funny car rows are live (nearby_more_funny_tick, round 4);
 * nearby_more_blocker(row) names what each row still lacks. */

typedef enum {
	NM_FUNNY_DISGUISE, NM_FUNNY_HEIGHT, NM_FUNNY_ON,
	NM_STRIP_NEAREST, NM_STRIP_NEARBY, NM_STRIP_LOOP,
	NM_AIRCRAFT_AIR, NM_RANDOM_STYLE, NM_SPAWN_CUSTOM,
	NM_ROWS
} NmRow;

/* Named remaining blocker (what is NOT ported) per row; never null. */
const char* nearby_more_blocker(int row);

/* ---- natives (v0.6 dispatcher constant + 0x400000) ---- */
#define NM_N_GET_PED_VEHICLE 0x6eeeb50u   /* v0.6 0x43dc2, 3 slots {ped0, ped1, 3}: car the player is in */
#define NM_N_CHECK 0x6f5e3a0u             /* v0.6 0x43e21, 2 slots, bool result (al); on false the row releases and plays the fail sound */
#define NM_N_CAR_FLAG 0x6f60110u          /* v0.6 0x440fc, 3 slots {car0, car1, on}: set at start, cleared (0x9af15) on release */
#define NM_N_DETACH 0x6f5b310u            /* v0.6 0x9ee12, 4 slots {prop0, prop1, 1, 1} */
#define NM_N_ATTACH_PREP 0x6f62a10u       /* v0.6 0x9ee2b, 5 slots {prop0, prop1, 0, 1, 0} */
#define NM_N_ATTACH 0x6f63bb0u            /* v0.6 0x9ee40, 14 slots */
#define NM_N_STRIP_STEP 0x705c570u        /* v0.6 0x265b, 2 slots {ped0, ped1}; result word compared with NM_STRIP_STEP_DONE */

/* ---- Funny car constants ---- */
#define NM_FUNNY_COUNT 12u                /* Disguise choices 0..11, index map .rodata 0x1024bc -> table .rodata 0xfb260 */
#define NM_FUNNY_ENTRY_BYTES 16u          /* {u64 hash, u16 name offset into .rodata 0xfafe0} */
#define NM_FUNNY_SPAWN_DZ (-0.9f)         /* .rodata 0xd39e4 added to the z of the spawn base, .text 0x44f18 */
#define NM_FUNNY_SPAWN_K (-6.0f)          /* .rodata 0xd3638 broadcast multiplier of the xy offset, .text 0x44f02 */
#define NM_FUNNY_HEIGHT_DIV 100.0f        /* .rodata 0xd3a7c: slider cm -> m, .text 0x9ed99 */
#define NM_FUNNY_WAIT_ON 300u             /* .text 0x44f4a: creation wait frames when .bss 0x14ea28 == 0 (else 600) */
#define NM_FUNNY_LIFE 900u                /* .text 0x44170 0x384: owned-prop life frames when .bss 0x14ea28 == 0 (else 0x708) */
#define NM_FUNNY_CAR_DELAY 15             /* .text 0x440e9: addl $0xf, ticks until the car flag may be cleared */
#define NM_FUNNY_REPLY_STATE 4            /* .text 0x451d2: state 4 = prop request is in the queue */

/* ---- Strip rows constants ---- */
#define NM_STRIP_STEP_DONE 0x6f0783f5u    /* .text 0x2676: step result meaning nothing to do */
#define NM_STRIP_RING 256u                /* .text 0x61e47: ring .bss 0x13cf20 of 256 u32 ids, cursor .bss 0x13d320 */
#define NM_STRIP_STEP_FRAMES 4u           /* .text 0x24fa */
#define NM_STRIP_MODEL_MARK 0xf6a70676u   /* .text 0x61dfb: model-info word at +0x264 of the ped info */
#define NM_STRIP_POOL_TYPE_MAX 0x12cu     /* .text 0x61e96: ped-info pool cap 300 entries at 0xb570508 */
#define NM_STRIP_RESULT_PED 0x14u         /* .text 0x61efb: type byte read from table at +0x14 */

/* ---- Aircraft in the air ---- */
#define NM_AIR_DZ 400.0f                  /* .rodata 0xd3704, .text 0x6a90 */

/* ---------------- Funny car ---------------- */
uint64_t nm_funny_hash(unsigned choice);        /* table 0xfb260 via index map 0x1024bc; 0 when choice >= 12 */
const char* nm_funny_name(unsigned choice);     /* names at 0xfafe0 + offset; 0 when choice >= 12 */
unsigned nm_funny_table_index(unsigned choice); /* the index map byte */

/* Spawn base for the prop: base.xy = a.xy + b.xy * -6, z = a.z - 0.9 (.text 0x44ef2..0x44f30) where a is the
 * vector at rbp-0x120 and b at rbp-0x100 of the v0.6 tick (car position and its forward vector from 0x9af4f). */
void nm_funny_spawn_pos(const float a[3], const float b[3], float out[3]);

/* Machine state, v0.6 .bss 0x182d68.. (names are ours). */
typedef struct NmFunny {
	int state;          /* 0x182d68: 0 idle, 4 queued/owned */
	uint64_t prop[2];   /* 0x182d88 owned prop handle */
	uint64_t car[2];    /* 0x182d98 car it is attached to */
	uint32_t life;      /* 0x182d70 frames since creation */
	uint32_t wait;      /* 0x182db8 frames waiting for the queued prop */
	int car_flag;       /* 0x182db0 car-flag set by us */
	uint32_t car_due;   /* 0x182db4 earliest tick the car flag may clear (0 = none) */
	int height_cached;  /* 0x182dac height used for the last attach */
	uint32_t token;     /* 0x182da8 tick token of the last owned-prop check */
	int toggle;         /* 0x182dc0 Disguise my car mirror */
} NmFunny;

typedef struct NmFunnyOps {
	int (*find_prop)(void* ctx, uint64_t hash, const float pos[3], uint64_t out[2]); /* 0x43f8e..0x44063 scan of the 16-entry reply ring .bss 0x146640 */
	int (*prop_valid)(void* ctx, const uint64_t prop[2]);           /* FUN_0015bae8 of the handle + pool lookup */
	int (*enqueue)(void* ctx, uint64_t hash, const float pos[3], const char* name); /* FUN_001649b1: 1 queued, 0 queue full */
	int (*attach)(void* ctx, const uint64_t prop[2], const uint64_t car[2], int height_cm); /* 0x9ed27 */
	void (*release)(void* ctx);                                     /* 0x9aee5 */
	void (*notify)(void* ctx, int sound);                           /* 0x5c645(6) fail sound */
	void* ctx;
} NmFunnyOps;

/* One v0.6 tick of the Disguise my car row, .text 0x43dc2..0x44f8a. cur_car is the car the player is in (0 =
 * none), choice the Disguise value, height the Height slider (cm), tick the v0.6 clock .data 0x11a348, base the spawn
 * position. Returns the number of ops called. */
int nm_funny_tick(NmFunny* s, const NmFunnyOps* ops, const uint64_t cur_car[2], int toggle, unsigned choice,
		  int height, uint32_t tick, const float base[3], int long_mode);

/* The Height slider path alone, .text 0x43f01..0x43f39: reattach when the owned prop is valid and the cached height
 * differs from the slider. Returns 1 when 0x9ed27 was called. */
int nm_funny_height(NmFunny* s, const NmFunnyOps* ops, int height);

/* Real fx_* backed ops (native sequence of the proven attach helper). */
int nm_funny_attach_game(const uint64_t prop[2], const uint64_t car[2], int height_cm);
void nm_funny_attach_args(const uint64_t prop[2], const uint64_t car[2], int height_cm, uint64_t args[14]);

/* ---------------- Strip rows ---------------- */
typedef struct NmStrip {
	uint32_t ring[NM_STRIP_RING]; /* .bss 0x13cf20 ped ids already stripped */
	uint32_t cursor;              /* .bss 0x13d320 */
	uint32_t last_step;           /* .bss 0x139708 tick of the last step */
	uint32_t strip_count;         /* .bss 0x139704 */
	int oneshot;                  /* .bss 0x139700 (action 52/8, 52/11) */
	int loop;                     /* .bss 0x13cf10 (Strip everyone) */
} NmStrip;

/* Consumer gate, .text 0x24d8..0x2531: one ped per 4 frames, only when oneshot or loop is on and no blocker flag
 * (.bss 0x1288e8/0x128918/0x128978/0x128d60) is set. */
int nm_strip_gate(const NmStrip* s, uint32_t tick, int blocker_a, int blocker_b, int blocker_c, int blocker_d);
/* Ring check of FUN_00161dc2 (.text 0x61e3b..0x61e6c): 1 when the id is not yet in the ring. */
int nm_strip_fresh(const NmStrip* s, uint32_t id);
/* Ring push, .text 0x2670..0x2690: slot cursor & 255. */
void nm_strip_push(NmStrip* s, uint32_t id);
/* Result handling of the step, .text 0x2676..0x269e: 0 when the step word equals NM_STRIP_STEP_DONE or the
 * type byte (FUN_00161e7c result) is 1 or 2; otherwise 1 (ped gets the outfit strip). */
int nm_strip_apply(uint32_t step_word, unsigned type_byte);
/* Eligibility of FUN_00161dc2 info word (.text 0x61dfb): the +0x264 word must be NM_STRIP_MODEL_MARK. */
int nm_strip_model_ok(uint32_t info_word);
/* Nearest-ped scan radius is spawn_nearby_strip_radius_sq(); one-shot Nearest uses 30 m. Runs fx_nearby_peds and
 * counts the ones that pass the ring check through get_id; returns how many were fresh. */
int nm_strip_collect(const NmStrip* s, float radius_m, uint32_t (*get_id)(FxEntity), FxEntity* out, int max);

/* ---------------- Spawn options ---------------- */
typedef struct NmAirReq { float dz; int apply; } NmAirReq;
/* spawn position consumer: pos.z + dz written into the request (.bss 0x141118), apply = dz != 0. */
void nm_air_request(uint64_t model, int toggle, int busy, int guard, const float pos[3], float out[3], NmAirReq* r);
/* Style apply order: prep once per new token (0x63bb1) then apply (0x63bd2), args {veh0, veh1, token}. */
int nm_style_calls(uint32_t token, uint32_t saved, uint64_t veh0, uint64_t veh1, uint64_t args[2][3]);

/* ---------------- Disguise my car: the live row (kVehsubFunny, v0.6 p177) ----------------
 * Once per script tick, after spooner_spawn_tick(): the Disguise choice (the prop), Height (cm) and the
 * Disguise my car toggle of vehsub_menu.h through nm_funny_tick with the port's proven blocks (see
 * nearby_more.c). Reads g_vehsubDisguise, g_vehsubHeight and g_vehsubDisguiseOn and never writes them.
 * Without the toggle and nothing owned the tick makes no game call at all. */
void nearby_more_funny_tick(void);
#ifdef NEARBY_MORE_TEST
void nearby_more_funny_reset(void);
int nearby_more_funny_hidden(void); /* 1 while this module hid the player's car */
#endif
#endif
