#ifndef OL_OUTFIT_EXTRA_H
#define OL_OUTFIT_EXTRA_H
#include <stdint.h>
#include "fx.h"

/* Outfit presets (8 rows) and Soft swap (3 rows), transcribed from leonida06-menu.elf. See
 * outfit_extra.c for every address, slot count and constant. The wardrobe engine (menu 0x5f39c) and the
 * soft-swap lifecycle depend on menu-internal resolvers that are not ported: those rows are INERT and
 * return a named blockage, no native is called for them. */

enum {
	OE_BLOCK_NONE = 0,
	OE_BLOCK_WARDROBE_ENGINE,  /* 0x5f39c + 0x5bae8/0x619be/0x5d967/0x5dfbd/0x5e79c/0x5d533 menu code */
	OE_BLOCK_SNAPSHOT_ENGINE,  /* 0x6055d slot save/restore (slots 0x14/0x15 at 0x1365a0) */
	OE_BLOCK_INFO_RESOLVER     /* 0x5ef7e/0x5efe7 ped-info resolver + 0x60235 swap lifecycle */
};

enum {
	OE_ROW_SAVE = 0, OE_ROW_LOAD, OE_ROW_NAKED, OE_ROW_RANDOM, OE_ROW_TATTOOS, OE_ROW_UNDO,
	OE_ROW_RANDOM_NEAREST, OE_ROW_TATTOOS_NEAREST,
	OE_ROW_SWAP_LUCIA, OE_ROW_SWAP_JASON, OE_ROW_KEEP_WALK_VOICE,
	OE_ROW_COUNT
};

/* Engine request (esi of 0x5f39c) for a row; OE_REQ_NONE where no request constant was read. */
#define OE_REQ_NONE 0x7fffffff
int32_t oe_row_request(int row);
/* Named blockage of a row (OE_BLOCK_*); every row is currently inert. */
int oe_row_blocker(int row);
/* Inert run: returns the blocker, calls nothing. */
int oe_row_run(int row);

/* ---- built natives (1:1 with the v0.6 call sites) ---- */
int oe_item_apply(uint32_t id, uint32_t item_a, uint32_t item_b); /* 0x6faf1d0, 2 slots, bit 0 of out */
int oe_item_remove(uint32_t id, uint32_t value);                  /* 0x6fb1940, 2 slots */
int oe_snapshot_sync(uint64_t lane0, uint32_t lane1);             /* 0x6fadd30, 2 slots */
void oe_snapshot_release(uint32_t id);                            /* 0x6faeea0, 1 slot  */
void oe_request_model(uint64_t hash);                             /* 0x70d1e10, 2 slots {hash, 0} */
void oe_model_done(uint64_t arg);                                 /* 0x70d1ff0 via 0x62365, 1 slot */
int oe_swap_active(uint64_t handle_lane0);                        /* 0x70d6590 via 0x5d01a, 2 slots, bit 0 */

/* ---- 0x61017: walk & voice copy table (menu 0x1399d0, stride 0xa8, 2 records) ---- */
typedef struct OeWalkVoiceRec {
	int32_t count;      /* +0x00 */
	uint16_t off[8];    /* +0x04 field offset in the ped info */
	uint16_t type[8];   /* +0x14 4 = u32, 8 = u64, other = skipped */
	uint32_t pad;       /* +0x24 */
	uint64_t val[2][8]; /* +0x28 set 0 (keep flag set), +0x68 set 1 (flag clear) */
} OeWalkVoiceRec;
/* idx = 0/1 record, keep = flag at 0x1399b4. info = target ped info address (0x136450+idx*0x48+0x40).
 * Returns the number of fields written (only differing values are written). */
int oe_walkvoice_copy(const OeWalkVoiceRec* table, int idx, int keep, uintptr_t info);
#endif
