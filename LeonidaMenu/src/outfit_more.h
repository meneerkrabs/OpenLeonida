#ifndef OL_OUTFIT_MORE_H
#define OL_OUTFIT_MORE_H
#include <stdint.h>
#include "fx.h"

/* Outfit presets (8 rows) and Soft swap (3 rows), second pass over leonida06-menu.elf. outfit_extra.c holds
 * the natives and the walk/voice copy; this file adds the previously missing menu-side resolvers and
 * helpers, each transcribed 1:1 (addresses in outfit_more.c). The rows themselves stay inert: the
 * wardrobe engine 0x5f39c still needs 0x5d533/0x5d967/0x5cdff/0x5df33/0x5de49 (snapshot appearance copy),
 * and the swap start path needs the code at .text 0x230ea. See om_row_status(). */

/* ---- 0x5ef7e / 0x5efe7: model-info resolvers (game pools 0xe961804, 0xeb58078/58/60) ---- */
uintptr_t om_model_index(uint64_t hash);           /* 0x5ef7e: address of the u32 model index, 0 = none */
uintptr_t om_info_of(uint32_t id, int flag);       /* 0x5efe7: ped-info object, 0 = none; flag = bitmap test */
int om_info_class(uintptr_t info);                 /* 0x5f096: 1 / 0 / -1 (info +0x68 against two classes) */
uintptr_t om_info_of_hash(uint64_t hash);          /* 0x5ef7e followed by 0x5efe7(*p, 0), as at .text 0x5ee..0x606 */

/* ---- 0x5e79c: item table (rodata 0xf3a20, 516 x 5 u32, stride 0x14) ---- */
#define OM_ITEM_COUNT 516
const uint32_t* om_item_find(uint32_t id);         /* 0 for id 0 or unknown */
uint32_t om_item_type(const uint32_t* e);          /* byte +0x12 */
uint32_t om_item_flags(const uint32_t* e);         /* byte +0x13 */

/* ---- 0x5e09d / 0x5dbfb: pair list of a snapshot pool object (count +0x4c, cap +0x48, ptr +0x50) ---- */
int om_list_contains(uintptr_t obj, uint32_t key); /* 0x5e09d */
int om_list_append(uintptr_t obj, uint32_t a, uint32_t b); /* 0x5dbfb (alloc 0x9d0100, free 0x7a4ca0) */

/* ---- 0x5dfbd: registry collect into the 0x129340 table (16 bytes per entry) ---- */
typedef struct OmReg { uint32_t a, b, c, d; } OmReg; /* +0 key, +4, +8 (u32 at entry->0x54), +0xc value */
#define OM_REG_CAP 0x100
extern OmReg g_omReg[OM_REG_CAP];                  /* menu 0x129340 */
int om_registry_collect(const uint64_t handle[2]); /* returns the entry count */

/* ---- 0x5d784: remove one registry item from a snapshot (request -5 inner call) ---- */
int om_tattoo_remove(const uint64_t handle[2], uint32_t id, uint32_t hash); /* returns items re-added */

/* ---- 0x619be tail: snapshot open + fill + count check (0x5d533 stays a callback) ---- */
typedef int (*OmAppearanceCopy)(const uint64_t handle[2], uint32_t id); /* 0x5d533, menu code, not ported */
#define OM_ITEM_BUF_CAP 0x100
extern uint64_t g_omItems[OM_ITEM_BUF_CAP];        /* menu 0x13b340 */
extern uint32_t g_omSnapId;                        /* menu 0x136558 */
extern uintptr_t g_omSnapPool;                     /* menu 0x136560 */
/* Returns the item count (1..0xff), or -1. copy == 0: the fill result is kept but 0x5d533 is not run. */
int om_snapshot_open(const uint64_t handle[2], OmAppearanceCopy copy);

/* ---- 0x61cab xorshift32 and the slot-0..1 swap records (menu 0x136450, stride 0x48) ---- */
uint32_t om_xorshift(uint32_t* state, uint32_t mod); /* 0x61cab: 13, 17, 5; mod 0 -> 0 */
typedef struct OmSwapRec {
	uint32_t active;     /* +0x00 */
	uint32_t pad0;
	uint64_t hash;       /* +0x08 model hash that owns the info (written to info +0x60) */
	uint64_t restore;    /* +0x10 value restored into info +0x60 on stop (also the REQUEST_MODEL hash) */
	uint32_t pad1[2];
	uint32_t index_save; /* +0x20 model index restored by 0x60c5e */
	uint32_t index_want; /* +0x24 model index kept by the tick */
	uint32_t request_t;  /* +0x28 tick of the last REQUEST_MODEL */
	uint8_t pad2[0x10];
	uintptr_t info;      /* +0x40 target ped info */
} OmSwapRec;
_Static_assert(sizeof(OmSwapRec) == 0x48, "stride 0x48");
void om_swap_publish(int idx, const OmSwapRec* r, uint8_t wv_byte); /* 0x620d7: writes 0x92000008d0 + idx*16 */
int om_swap_restore(const OmSwapRec* r);           /* 0x60c5e: returns 1 when info +0x60 was handed back */
int om_swap_stop(OmSwapRec* r, int idx, const void* wv_table, uint64_t* active_out); /* 0x60235 */
/* .text 0x10e2..0x1190, one record: model-index repair, owner write, walk/voice copy, 150-tick request.
 * Returns the flags: bit0 index repaired, bit1 owner written, bit2 REQUEST_MODEL issued. */
int om_swap_tick_head(OmSwapRec* r, int idx, uint32_t now, const void* wv_table, int keep);

/* ---- 0x61093 / 0x61262: lookups used by the swap tick tail ---- */
uint64_t om_id_table_lookup(uint32_t id, uint32_t* out_c); /* 0x61093: open-addressed table at game 0xb50c730 (count u32, ptr +8, stride 0x18) */
uint32_t om_reg_find_378(const uint64_t handle[2]);        /* 0x61262: first registry value whose item type word +0x54 == 0x378ad10c */

/* ---- row status ---- */
enum { OM_ROW_SAVE, OM_ROW_LOAD, OM_ROW_NAKED, OM_ROW_RANDOM, OM_ROW_TATTOOS, OM_ROW_UNDO,
       OM_ROW_RANDOM_NEAREST, OM_ROW_TATTOOS_NEAREST, OM_ROW_SWAP_LUCIA, OM_ROW_SWAP_JASON, OM_ROW_WALKVOICE,
       OM_ROW_COUNT };
/* Menu code still missing for a row; "" when nothing. Rows stay inert while it is non-empty. */
const char* om_row_status(int row);
#endif
