#ifndef LEONIDA_SPOONER_REMOVE2_H
#define LEONIDA_SPOONER_REMOVE2_H
/* Spooner > Remove Entities, v0.6 transcription (kSpoonerRemove rows 3..5).
 * Pure logic from v0.6 0x164b40 / 0x165ab8 / 0x165b04 / 0x6395b / 0x8efc..0x8f33, driven through an ops
 * table. Nothing here calls the game: the ops are not wired, so every row stays inert (see blockers). */
#include <stdint.h>

/* Bias: v0.6 dispatcher address + 0x400000 = fx_native address (tools/v06_port.py --verify). */
#define SR2_V06_BIAS 0x400000u
#define SR2_GET_VEHICLE_PED_IS_IN 0x6eeeb50u /* v0.6 0x63995 (0x6395b; imm 0x6aeeb50 + bias) */
#define SR2_VEH_SLOTS 3u   /* rdx at 0x63992: handle lo, handle hi, includeLast=0 */
#define SR2_VEH_OUT_BYTES 32u /* rcx buffer zeroed with ymm at 0x6398e */
#define SR2_VEH_INCLUDE_LAST 0u /* slot 2 (ptr+0x10 cleared, 0x63985) */

/* ELF-internal constants (not dispatcher addresses: no bias, not checked by --verify). */
#define SR2_TYPE_VEHICLE 2u  /* entity +0x30 byte */
#define SR2_TYPE_PED 3u      /* 0x165ab8 retire type for animals */
#define SR2_TYPE_OBJECT 4u   /* 0x86a1 / 0x86c1 retire type for object roster */
#define SR2_ENTITY_TYPE_OFF 0x30u
#define SR2_ANIMAL_SLOTS 32u         /* 0x65ad3 cmp $0x20 */
#define SR2_ANIMAL_STRIDE 16u        /* 0x65aed */
#define SR2_ANIMAL_TABLE_ELF 0x120d30u
#define SR2_ANIMAL_STATE_ELF 0x146f20u /* mask cleared by ~param (0x65af5) */
#define SR2_VEHICLE_SLOTS 8u         /* 0x8f16 cmp $0x80, stride 0x10 */
#define SR2_VEHICLE_STRIDE 16u
#define SR2_VEHICLE_TABLE_ELF 0x146cc0u
#define SR2_EVERYTHING_ANIMAL_MASK 0xffffffffu /* 0x8efc pushq $-1 ; call 0x65ab8 */
#define SR2_LOCAL_PED_GLOBAL 0xe0dbcb0u /* 0x64b91: never retired */

/* Blip sweep 0x165b04 (row 4). */
#define SR2_SWEEP_RADIUS 50.0f
#define SR2_SWEEP_RADIUS_SQ 2500.0f   /* float at ELF 0xd3abc */
#define SR2_SWEEP_POOL_GLOBAL 0xeb69488u
#define SR2_SWEEP_POOL_MAX 0x2000u
#define SR2_BLIP_ALWAYS_TYPE 0x9a7fb0bfu /* +0x88 == -0x65804f41: swept everywhere */
#define SR2_BLIP_NEAR_TYPE 0x3ea0a440u   /* +0x88: swept only with an origin and inside 50 m */
#define SR2_BLIP_X_OFF 0xd0u
#define SR2_BLIP_Y_OFF 0xd4u
#define SR2_BLIP_ACTIVE_OFF 0x100u /* must be non-zero */
#define SR2_BLIP_TYPE_OFF 0x88u
#define SR2_BLIP_GEN_OFF 0x140u    /* handle; index == gen >> 8 */
#define SR2_BLIP_DEAD_OFF 0x14au   /* must be 0 */
#define SR2_PROTECT_ENTRIES 0x50u  /* active-handle exclusion table, stride 0x28, ELF 0x14a0f0 */
#define SR2_PROTECT_STRIDE 0x28u

typedef struct {
	uint32_t type;   /* +0x88 */
	uint32_t active; /* +0x100 */
	uint32_t gen;    /* +0x140 */
	uint8_t dead;    /* +0x14a */
	float x, y;      /* +0xd0, +0xd4 */
} Sr2Blip;

/* 1 if 0x165b04 would retire pool entry `index`. origin = NULL for "everywhere". protect = handles of
 * the exclusion table (n <= SR2_PROTECT_ENTRIES). */
int sr2_blip_swept(const Sr2Blip *b, uint32_t index, const float origin[2],
		   const uint32_t *protect, unsigned n);

typedef struct { uint64_t lo, hi; } Sr2Handle;

typedef struct {
	int (*entity_type)(void *ctx, Sr2Handle h); /* 0 = unresolved, else the +0x30 byte */
	int (*is_local_ped)(void *ctx, Sr2Handle h);
	int (*player_in)(void *ctx, Sr2Handle h);   /* GET_VEHICLE_PED_IS_IN(ped,0) == vehicle */
	void (*del)(void *ctx, Sr2Handle h);
	void *ctx;
} Sr2Ops;

/* 0x164b40: retire `h` when its type byte == type and it is not the local ped; always zero the slot. */
void sr2_retire_typed(const Sr2Ops *o, Sr2Handle *h, unsigned type);
/* 0x6395b: vehicle retire; returns 0 (slot kept) when the player is inside, else 1 and slot zeroed. */
int sr2_retire_vehicle(const Sr2Ops *o, Sr2Handle *h);
/* 0x165ab8: retire type 3 for each set bit over SR2_ANIMAL_SLOTS handles; returns the mask to clear. */
uint32_t sr2_retire_animals(const Sr2Ops *o, Sr2Handle slots[SR2_ANIMAL_SLOTS], uint32_t mask);
/* 0x8efc..0x8f33: animals(-1) then every vehicle slot. */
void sr2_delete_everything(const Sr2Ops *o, Sr2Handle animals[SR2_ANIMAL_SLOTS], Sr2Handle veh[SR2_VEHICLE_SLOTS]);

typedef struct { const char *row; const char *blocker; } Sr2Row;
/* Rows stay inert: wired == 0 until a producer exists. */
const Sr2Row *sr2_row(int index); /* 0..2, NULL beyond */
#endif
