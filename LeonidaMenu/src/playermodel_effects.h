#ifndef PLAYERMODEL_EFFECTS_H
#define PLAYERMODEL_EFFECTS_H
/* Game side of the Player Model rows that need no new game address (v0.6 p19, p62).
 *
 * Reconstructed from the v0.6 per-frame function FUN_00100050 (.text 0x1a21.. the outfits request
 * switch, .text 0x11d65c.. the typed model name), FUN_0013e60e (.text 0x40c30..0x41559, the "Random
 * outfit every" timer), FUN_00160814 (clear slot) and FUN_001669bf (the name hash).
 *
 * Everything here runs on menu state and on mechanisms the open menu already has: the on-screen
 * keyboard (osk.h), the Model Changer request (g_mdlIdx/g_mdlReq, pad.c action 16), the model table
 * (kModels) and the sound queue. The player ped is read through fx.h only. The outfit engine itself
 * (FUN_0015f39c: snapshot, random, strip, tattoos, load) walks game memory v0.6 reaches through
 * natives this port cannot name, so those rows stay requests; REPORT.md lists what is missing. */
#include <stdint.h>
#include "fx.h"

/* v0.6 slot store at 0x136d98: 0x10-byte records from +0x10, twenty slots plus the undo slot 20
 * (FUN_0015f39c and FUN_0016055d(0x14) use slot 20 for "Undo last change"). Record layout from
 * FUN_00160814, which stores them: +0x00 u64 model id, +0x08 u16 first item index
 * ((&DAT_00236db0)[slot * 8] = start in the item array 0x237628), +0x0a u16 item count
 * ((&DAT_00236db2)[slot * 8] = count; .text 0x21f37 and 0x22370 test this word for an empty slot), +0x0c u32. */
#define PM_SLOT_COUNT 20
#define PM_UNDO_SLOT 20
typedef struct PmSlotRecord {
	uint64_t model;
	uint16_t first;
	uint16_t count;
	uint32_t extra;
} PmSlotRecord;
extern PmSlotRecord g_pmSlots[PM_SLOT_COUNT + 1];

typedef struct PmFxState {
	int32_t status;       /* PM_FX_* of the last command */
	int32_t typing;       /* 1 while the keyboard is open */
	int32_t typed_index;  /* kModels index of the last match, -1 when the text matched nothing */
	uint32_t random_due;  /* expired "Random outfit every" intervals (each one is a random-outfit request) */
	int32_t random_ticks; /* ticks since the interval started */
	uint32_t random_resets; /* ped changes that switched the choice back to Off */
	int32_t cleared_slot; /* last cleared slot (0-based), -1 before the first clear */
	FxEntity last_ped;    /* player ped the random timer was started on */
	int32_t have_ped;
} PmFxState;
extern PmFxState g_pmFx;

enum {
	PM_FX_IDLE = 0,
	PM_FX_REQUEST,       /* accepted by the menu, no game-side port: the row stays a request */
	PM_FX_TYPING,        /* keyboard open */
	PM_FX_TYPED_MATCH,   /* typed name matched kModels: g_mdlIdx/g_mdlReq = index/2 */
	PM_FX_TYPED_NOMATCH, /* typed name matched nothing: error sound */
	PM_FX_TYPED_EMPTY,   /* keyboard closed with an empty text */
	PM_FX_TYPED_CANCELLED,
	PM_FX_SLOT_CLEARED,
};

/* v0.6 "Random outfit every" seconds per choice value (.rodata 0xd36d0: {0, 5, 10, 30}). */
#define PM_RANDOM_SECONDS_MAX 3
extern const int32_t kPmRandomSeconds[PM_RANDOM_SECONDS_MAX + 1];
/* v0.6 counts 60 frames per second (FUN_0013e60e .text 0x4142a: 0x3c, or 0x1e when DAT_0024ea28 is 0). */
#define PM_TICKS_PER_SECOND 60

struct ModelState;
/* Bind the script-thread action; older menu integrations can leave it unbound. */
void playermodel_effects_bind_return(int (*perform)(void));
int playermodel_return(struct ModelState* model);
int playermodel_effects_action(int32_t page, uint8_t action, int32_t arg); /* 1 = handled/queued */
void playermodel_effects_tick(void);
/* FUN_001669bf (lower-case joaat, *0x401) followed by the finalizer the per-frame code applies
 * (.text 0x11d65c: ((h * 9) >> 11 ^ h * 9) * 0x8001). */
uint32_t pm_name_hash(const char* text);
/* kModels index whose model-name hash (v0.6 table 0xea758 = ModelRow + 8) equals hash, else -1. */
int pm_model_by_hash(uint32_t hash);
#endif
