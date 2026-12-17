#ifndef LEONIDA_SPOONER_MORE_H
#define LEONIDA_SPOONER_MORE_H
/* Spooner + Teleport-move rows that were still open: Saved maps (XML), Saved vehicles (XML), Peds & animals,
 * Type ped / animal name, Drop stash bag, Spawn animal, Reveal map (fog of war).
 *
 * Faithful transcription of leonida06-menu.elf. "v0.6 0x.." comments carry the .text offset of the
 * instruction that holds the constant, so tools/v06_port.py --verify can check them (BIAS 0x400000).
 * Plain game functions (`movl $imm,%eax; callq *%rax`) are NOT shifted and are only quoted as ".text 0x..".
 *
 * Rows whose consumer is missing stay inert: the public entry returns a SPOONER_MORE_BLOCKED_* code and
 * touches no game state. See spooner_more_blocker_name(). */
#include <stdint.h>
#include "fx.h"

/* Host fixtures may supply a target and collect handles. No console capability
 * until scratch, placement, handle ownership and seat results are measured. */
#ifndef OL_HOST_PED_JOB
#define OL_HOST_PED_JOB 0
#endif
#define SPOONER_MORE_PED_CAPABLE (__STDC_HOSTED__ && OL_HOST_PED_JOB)

/* ---- natives (menu-ELF dispatcher 0x5b9cf adds 0x400000) ---- */
#define SPOONER_MORE_NAT_REVEAL        0x7115a90 /* v0.6 0x7845: 3 slots {xy, 0, 0}, out 32 B zeroed (tsv _0xA99134918CCB7BFD) */
#define SPOONER_MORE_NAT_IS_PED        0x70d2250 /* v0.6 0x9147: 2 slots {model, 0}, out[0] & 1 (tsv IS_MODEL_A_PED) */
#define SPOONER_MORE_NAT_REQUEST_MODEL 0x70d1e10 /* v0.6 0x65d4c: 2 slots {model, 0} */
#define SPOONER_MORE_NAT_MODEL_LOADED  0x70d0cd0 /* v0.6 0x6591f: 2 slots {model, 0}, out[0] & 1 */
#define SPOONER_MORE_NAT_RELEASE_MODEL 0x70d6590 /* v0.6 0x65f07: 2 slots {model, 0} */
#define SPOONER_MORE_NAT_PED_POLL      0x6fadd30 /* v0.6 0x659be: 2 slots {pedinfo, aux}, out[0] & 1 (state 2 of the animal machine) */
/* Plain functions, absolute (unshifted), `callq *%rax`. Not callable yet: see SPOONER_MORE_BLOCKED_PED_CREATE. */
#define SPOONER_MORE_FN_PED_PREPARE    0x02ec0430 /* .text 0x65938: (rdi=model, esi=0) -> rax + edx (12-byte result) */
#define SPOONER_MORE_FN_PED_CREATE     0x01d07e80 /* .text 0x65968: (rdi=&result12, esi=0, rdx=0x14cd60) + 0x40 outgoing zero bytes */
#define SPOONER_MORE_FN_BAG_NAME       0x0004c15a /* ELF .text 0x4c15a: string localiser used for "Stash bag" (menu-internal) */

/* ---- menu globals (v0.6 .data/.bss, menu-internal, not game memory) ---- */
#define SPOONER_MORE_G_CASH            0x11902c  /* .text 0x886d: Cash in bag, default 10000, rows min 1000 max 1000000 step 1000 */
#define SPOONER_MORE_G_ANIMAL          0x147b30  /* .text 0x87a7: Animal choice 0..6 (kSpoonerAnimals) */
#define SPOONER_MORE_G_REVEAL_COUNT    0x147b34  /* .text 0x88ad: cell counter */
#define SPOONER_MORE_G_REVEAL_ACTIVE   0x147b38  /* .text 0x88bb: 1 while revealing */
#define SPOONER_MORE_G_RNG_SEED        0x118ff0  /* .text 0x64185: xorshift32 state, initial 0x9e3779b9 */
#define SPOONER_MORE_RNG_SEED0         0x9e3779b9u
#define SPOONER_MORE_CASH_DEFAULT      10000
#define SPOONER_MORE_CASH_MIN          1000
#define SPOONER_MORE_CASH_MAX          1000000
#define SPOONER_MORE_CASH_STEP         1000

/* ---- action 55 (Spooner extras/spawn) args. Jump table ELF 0xd4f2c, index = arg - 2 (.text 0x862b) ---- */
#define SPOONER_MORE_ARG_DROP_BAG      3  /* -> .text 0x8837 */
#define SPOONER_MORE_ARG_SPAWN_ANIMAL  4  /* -> .text 0x879d */
#define SPOONER_MORE_ARG_REVEAL_MAP    8  /* -> .text 0x88ad (kTpMove row 5, action 55 arg 8) */
#define SPOONER_MORE_ARG_TYPE_PED      33 /* row 0x2100370000 in page 74 (action 0x37 arg 0x21) */
#define SPOONER_MORE_ARG_PED_ROW_BASE  0x200000 /* .text 0x8f35: arg - 0x200000 < 0x680 selects a table row */

/* ---- reveal map (.text 0x77f3..0x78d4) ---- */
#define SPOONER_MORE_REVEAL_COLS       0x42      /* .text 0x7809: idiv 0x42 */
#define SPOONER_MORE_REVEAL_CELLS      0x1104    /* .text 0x7827/0x78b4: 66*66 */
#define SPOONER_MORE_REVEAL_PER_TICK   0x30      /* .text 0x7821: cmpl $0x2f, ja */
#define SPOONER_MORE_REVEAL_ORIGIN     (-6500.0f) /* rodata 0xd3830 = 0xc5cb2000 */
#define SPOONER_MORE_REVEAL_STEP       200.0f    /* rodata 0xd38d4 = 0x43480000 */
#define SPOONER_MORE_MSG_REVEALING     "Revealing map fog ..." /* rodata 0xe638f */
#define SPOONER_MORE_MSG_REVEALED      "Map fog revealed"      /* rodata 0xd90c3 */

/* ---- stash bag (.text 0x8837..0x91f9, 0x7a1a..0x7a60) ---- */
#define SPOONER_MORE_BAG_MODELS        3         /* .text 0x8843: cmpq $2 */
#define SPOONER_MORE_BAG_DISTANCE      4.0f      /* rodata 0xd3824 */
#define SPOONER_MORE_BAG_Z_OFFSET      (-0.9f)   /* rodata 0xd39e4 */
#define SPOONER_MORE_BAG_NAME          "Stash bag" /* rodata 0xe0ef9 */
#define SPOONER_MORE_FORWARD_MIN       0.01f     /* rodata 0xd3858: 0x5c6b0 rejects shorter vectors */

/* ---- model / animal tables ---- */
#define SPOONER_MORE_MODEL_ROWS        0x680     /* ELF 0xea750, stride 12: {u64 model, u32 joaat(name)} */
#define SPOONER_MORE_ANIMAL_GROUPS     7         /* ELF 0xfb5fc, stride 12: {u16 start, u16 count} */
#define SPOONER_MORE_ROWS_ELF_VADDR    0xea750
#define SPOONER_MORE_GROUPS_ELF_VADDR  0xfb5fc
#define SPOONER_MORE_REGISTRY_COUNT    0x0e961804 /* .text 0x5d082: movl 0xe961804,%ecx (absolute) */
#define SPOONER_MORE_REGISTRY_SLOT     0x0e961810 /* + slot*0x58: +0 keys u64*, +0x10 vals u32*, +0x1c u32, +0x20 u64*, -4 u32 n */
#define SPOONER_MORE_REGISTRY_STRIDE   0x58
#define SPOONER_MORE_ID_MASK           0x3fffffu /* .text 0x5d102 */
/* ped spawn state (.text 0x65d1c): state=1, aux=-1 (0xffffffff00000001), retries 0, 0x12d poll limit, re-request every 0x1e */
#define SPOONER_MORE_PED_RETRY_MAX     0x12d
#define SPOONER_MORE_PED_REREQUEST     0x1e

/* ---- Saved maps / Saved vehicles (dynamic pages, ELF 0xd1300 group table) ---- */
#define SPOONER_MORE_PAGE_SAVED_MAPS     186 /* .text 0x9fa3f cmpl $0xba -> group 3 "Save all spawned as a map" */
#define SPOONER_MORE_PAGE_SAVED_VEHICLES 187 /* .text 0x9fa4c cmpl $0xbb -> group 4 "Save my car + attachments" */
#define SPOONER_MORE_SAVED_ACTION        0x43 /* rows act 0x43; arg hi nibble = group (4 maps, 5 builds), lo: 1 save, 0 reload */
#define SPOONER_MORE_SAVED_OPEN_BASE     0x100 /* .text 0x9fbfd: file i opens with arg 0x100 + i, action 0x43 */
#define SPOONER_MORE_SAVED_MAPS_SAVE_ARG 0x41
#define SPOONER_MORE_SAVED_MAPS_RELOAD_ARG 0x40
#define SPOONER_MORE_SAVED_VEH_SAVE_ARG  0x51
#define SPOONER_MORE_SAVED_VEH_RELOAD_ARG 0x50

typedef struct SpoonerMoreModel { uint64_t model; uint32_t name_hash; } SpoonerMoreModel;

typedef enum SpoonerMoreRow {
	SPOONER_MORE_ROW_SAVED_MAPS = 0,
	SPOONER_MORE_ROW_SAVED_VEHICLES,
	SPOONER_MORE_ROW_PEDS_ANIMALS,
	SPOONER_MORE_ROW_TYPE_PED,
	SPOONER_MORE_ROW_DROP_STASH,
	SPOONER_MORE_ROW_SPAWN_ANIMAL,
	SPOONER_MORE_ROW_REVEAL_MAP,
	SPOONER_MORE_ROW_COUNT
} SpoonerMoreRow;

typedef enum SpoonerMoreResult {
	SPOONER_MORE_OK = 0,
	SPOONER_MORE_BLOCKED_SAVED_FILES = -1, /* directory lister (state 0x15d6cc/0x15d6f0, 0x58-byte entries), XML writer, action 0x43 consumer */
	SPOONER_MORE_BLOCKED_PED_CREATE = -2,  /* console capability unavailable */
	SPOONER_MORE_BLOCKED_BAG_CONSUMER = -3,/* spoon-tick cash branch .text 0x651ba..0x65258 + 4-slot queue 0x649b1/0x64d83 */
	SPOONER_MORE_NO_MODEL = -4,            /* no stash model known to the registry / name not in table */
	SPOONER_MORE_BAD_ARG = -5,
	SPOONER_MORE_BUSY = -6,
	SPOONER_MORE_PED_FAILED = -7
} SpoonerMoreResult;

const char* spooner_more_blocker_name(SpoonerMoreRow row); /* 0 for a row with no blocker */

/* Pure helpers ------------------------------------------------------------------------------------------------ */
const SpoonerMoreModel* spooner_more_models(void);
const uint16_t (*spooner_more_groups(void))[2];
uint32_t spooner_more_joaat(const char* s);              /* .text 0x669bf + finalisation 0x8f9c..0x8fad (lower-cases A-Z) */
int spooner_more_find_ped_row(const char* name);         /* .text 0x8f8f..0x8fd0: row 0..0x67f or -1 */
uint32_t spooner_more_rng(uint32_t* state, uint32_t n);  /* .text 0x64185: xorshift32 13/17/5, n==0 -> 0 else value % n */
/* Animal pick as .text 0x65c5d does it: two INDEPENDENT rolls. model comes from roll 1, row (variant) from roll 2. */
int spooner_more_animal_pick(int group, uint32_t* rng_state, uint64_t* model, int* row);
/* .text 0x7a1a..0x7a60: out.xy = dir*4 + ped.xy, out.z = ped.z - 0.9 */
void spooner_more_front_target(const float ped[3], const float dir[2], float out[3]);
/* .text 0x5d082: model registry lookup through fx_read32/64; returns the 22-bit id or 0 */
uint32_t spooner_more_registry_lookup(uint64_t hash);
int spooner_more_model_is_ped(uint64_t model);           /* native 0x70d2250 */
/* Stash plan as the row builds it before queueing: first of the 3 table hashes the registry knows, cash clamped to >= 1. */
typedef struct SpoonerMoreStashPlan { uint64_t model; int cash; float pos[3]; } SpoonerMoreStashPlan;
extern const uint64_t spooner_more_bag_hashes[SPOONER_MORE_BAG_MODELS]; /* ELF 0xfb230 */
int spooner_more_stash_plan(int cash, const float ped[3], const float dir[2], SpoonerMoreStashPlan* out);

/* Rows ------------------------------------------------------------------------------------------------------- */
int spooner_more_saved_maps(void);       /* inert: BLOCKED_SAVED_FILES */
int spooner_more_saved_vehicles(void);   /* inert: BLOCKED_SAVED_FILES */
int spooner_more_peds_animals(int row_arg); /* arg = 0x200000 + row; script thread only */
int spooner_more_type_ped(const char* name);  /* resolves via the table */
int spooner_more_drop_stash(int cash);        /* plans from live state; then BLOCKED_BAG_CONSUMER (no game call besides registry reads) */
int spooner_more_spawn_animal(int group);     /* model from first roll, variant from second */
int spooner_more_chauffeur(int speed_choice);
#if SPOONER_MORE_PED_CAPABLE
/* Serialized host fixture: row_arg and name stand in for the catalogue and keyboard. */
int spooner_more_ped_menu_tick(int row_arg, const char* name, const float target[3], FxEntity* out);
int spooner_more_chauffeur_tick(void);
int spooner_more_chauffeur_dismiss(void);
#endif
/* Host only: OK on submission is not completion. Tick returns 0 idle/waiting,
 * 1 with the new handle (caller owns non-animals), negative on failure.
 * Supply a target for standalone peds; the chauffeur uses the car position. */
int spooner_more_ped_tick(const float target[3], FxEntity* out);
/* Reveal map: connected. begin() = .text 0x88ad; tick() = .text 0x77f3, call once per script tick. */
void spooner_more_reveal_begin(void);
int spooner_more_reveal_tick(void);      /* cells sent this tick; 0 when idle */
int spooner_more_reveal_active(void);
int spooner_more_reveal_counter(void);
int spooner_more_reveal_done_pending(void); /* 1 once after the last cell: show SPOONER_MORE_MSG_REVEALED */

#endif
