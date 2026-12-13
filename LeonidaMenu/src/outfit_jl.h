#ifndef OUTFIT_JL_H
#define OUTFIT_JL_H
/* "Load this slot on Jason" (v0.6 p196 row 1, action 52 arg 20) and its Lucia twin (p197 row 1, arg 21):
 * the claim, the request gate, the choice of the ped to dress and the model-first state machine.
 *
 * Read from the v0.6 menu-ELF (leonida06-menu.elf), per-frame function FUN_00100050:
 *   .text 0xab926   action 52 claim: arg 20/21 -> request 12 when FUN_001ac907(arg - 20) holds, else 2
 *   .text 0xac907   FUN_001ac907: the latched word 0x1289c4 is nonzero and equals model row + 8
 *   .text 0x260c1   sampler (called from .text 0x466): on pages 62/196/197, every 16th frame and, while
 *                   the word is zero, every other frame too: native 0x6c7c390 () -> ped, object + 0x20,
 *                   + 0x68 = name hash
 *   .text 0x1a21    request gate: slot from the request and the Slot slider, refuse while busy
 *   .text 0x21f14   request 2: slot not empty, undo snapshot into slot 20, state machine
 *   .text 0x2334b   machine start: wear state 2, or Model Changer first (state 1) when the model differs
 *   .text 0x184b    state 2: 10 frames, wait for the slot items, then FUN_0015f39c(player, arg)
 *   .text 0x18ea    state 1: wait for the Model Changer until the player wears the slot's model (900 frames)
 *   .text 0x22197   request 12: native 0x6c7c390 () is the ped to dress; slot not empty, object found and
 *                   the ped's model must equal the slot's model, then FUN_0015f39c(that ped, slot)
 *
 * NOT ported, and the reason this row has no effect yet: FUN_0015f39c (.text 0x5f39c, the wardrobe engine
 * that puts a saved slot on a ped), FUN_0016055d (.text 0x6055d, the undo snapshot) and FUN_0015f24b
 * (.text 0x5f24b, "the slot's items are ready on this ped"). They arrive through jl_bind(); with no wear
 * hook every request ends in the refusal sound and nothing is written to the game. The slot store
 * itself is only filled by "Save current outfit here" and outfits.cfg, which are not ported either.
 * The size of that gap, read from the ELF: FUN_0015f39c is .text 0x5f39c..0x60212 (3703 bytes; natives
 * 0x6faf1d0 with 2 slots, 0x6faeea0 with 1 and 0x6fb1940 with 2, all three nameless in the handler table; naked
 * game calls 0x82deb0, 0x6034dc0, 0x6034f60 and 0x6048470; menu helpers FUN_0015d784, 0x5d926, 0x5d967,
 * 0x5dbfb, 0x5df33, 0x5dfbd, 0x5e79c, 0x61cab, 0x61cda and 0x619be), FUN_0015f24b is 337 bytes (native
 * 0x6fadd30 with 2 slots, naked game call 0x2ec0430, FUN_0015dcbf and FUN_0015de49), FUN_0016055d is 695
 * bytes (FUN_001619be, FUN_001604de and the store FUN_00160814), and FUN_0015f39c ends in state 3, driven
 * from .text 0x17e5..0x184a by native 0x6fadd30 with a 300-frame limit.
 *
 * Not wired into the menu yet: the integration calls jl_action() from playermodel_effects_action() for
 * (OL_PM_JASON_PAGE, 52, 20) and jl_tick() once per frame from playermodel_effects_tick().
 *
 * The ped of native 0x707c390 is called the "alt ped" here. Its hash is unnamed in every database; other
 * modules call it the second or alternate playable character. Which protagonist it is has not been
 * measured on the console; this module follows the v0.6 code whatever it is. The names of model rows 0
 * and 1 (Lucia, Jason) rest on the 7-byte name table at .rodata 0xf8de0 and the index function .text 0x5f0bf
 * (name hash 0xe472b687 is 0, 0xae2449ef is 1); they are not console-measured either. */
#include <stdint.h>
#include "fx.h"

/* v0.6 action-52 arguments (p196 row 1 and p197 row 1) */
#define JL_ARG_JASON 20
#define JL_ARG_LUCIA 21
#define JL_FLAG_ROW (-2)     /* arg 40 "Favorite current model": sets .bss 0x188e40, no request */
/* v0.6 outfits request ids, the mailbox is .bss 0x139630 */
#define JL_REQ_LOAD 2        /* model first, then the slot's outfit, on the player */
#define JL_REQ_ALT 12        /* the slot's outfit on the alt ped, its model has to fit */
#define JL_SLOT_BOTH 21      /* record .bss 0x136590 of requests 5-less/16..19, not ported */
#define JL_UNDO_SLOT 20      /* FUN_0016055d(0x14) stores the pre-change outfit in slot 20 */
#define JL_MODEL_ROWS 1664   /* model table 0xea750 rows (.text 0x233b1: 0x680) */
#define JL_WEAR_DELAY 10     /* .text 0x1859: the wear state starts after 10 frames */
#define JL_WEAR_WAIT_MAX 299 /* .text 0x1862: at most 300 frames waiting for the slot items */
#define JL_MODEL_WAIT_MAX 900 /* .text 0x18f8: the Model Changer gets 900 frames */

typedef struct JlState {
	int32_t request;      /* .bss 0x139630: 0 = nothing pending */
	uint32_t latched;     /* .bss 0x1289c4: name hash of the alt ped, asked every frame until it answers and
	                       * refreshed every 16 frames afterwards (.text 0x260c1) */
	int32_t state;        /* .bss 0x136550: 0 idle, 1 model first, 2 wear */
	int32_t arg;          /* .bss 0x136554: the slot the wear state hands to FUN_0015f39c */
	uint32_t wait;        /* .bss 0x13655c */
	int32_t presets_busy; /* .bss 0x136534: outfits.cfg job running; requests wait in the mailbox */
	int32_t status;       /* JL_ST_* of the last request */
	FxEntity alt;         /* the ped request 12 selected (diagnostics) */
} JlState;
extern JlState g_jl;

enum {
	JL_ST_IDLE = 0,
	JL_ST_CLAIMED,       /* jl_action() posted a request */
	JL_ST_REFUSED_BUSY,  /* a model or outfit change is running */
	JL_ST_REFUSED_PLAYER, /* no player ped at the engine entry */
	JL_ST_UNBOUND,       /* no wear hook: the wardrobe engine is not ported */
	JL_ST_EMPTY_SLOT,
	JL_ST_NO_ALT,        /* request 12: the alt ped has no object */
	JL_ST_MODEL_MISMATCH, /* request 12: the alt ped does not wear the slot's model */
	JL_ST_WEAR_ALT,      /* request 12 handed to the wear hook */
	JL_ST_NO_MODEL,      /* the slot's model is not in the model table */
	JL_ST_WEAR,          /* state 2: waiting, then the wear hook */
	JL_ST_MODEL,         /* state 1: the Model Changer is running */
	JL_ST_TIMEOUT,       /* state 1 ran out of frames */
	JL_ST_WRONG_MODEL,   /* state 1: the change ended on another model */
	JL_ST_NO_PLAYER,     /* the player ped disappeared inside the machine */
	JL_ST_DONE,
	JL_ST_WEAR_REFUSED,  /* the wear hook returned 0 */
};

/* FUN_0015f39c (.text 0x5f39c): put outfit `arg` (a slot, or a negative mode) on `ped`; 0 = refused.
 * FUN_0016055d (.text 0x6055d): snapshot the player's outfit into slot `slot`.
 * FUN_0015f24b (.text 0x5f24b): 1 when the slot's items are on the ped (state 2 keeps waiting on 0). */
typedef int (*JlWear)(FxEntity ped, int32_t arg);
typedef int (*JlUndo)(int32_t slot);
typedef int (*JlAvailable)(int32_t slot, FxEntity ped);
void jl_bind(JlWear wear, JlUndo undo, JlAvailable available);

/* v0.6 .text 0xab926. The request the mailbox gets for an action-52 row: 12 or 2 for the Jason and Lucia
 * rows (arg - 20 is the model row FUN_001ac907 tests), JL_FLAG_ROW for arg 40, `arg` for every other row. */
int32_t jl_claim(int32_t arg, int alt_is_row);
/* FUN_001ac907 (.text 0xac907): latched != 0 && latched == the name hash of the model row. */
int jl_latched_is(uint32_t latched, uint32_t row_hash);
/* The menu row: posts jl_claim() for arg 20/21. Returns 1 when the row is claimed, 0 for every other
 * argument (those rows keep their own handler). */
int jl_action(int32_t arg);
/* One frame: sampler, then the state machine, then the pending request. */
void jl_tick(void);

/* Pure pieces of the transcription, exported for the host test. */
/* v0.6 pages 62, 196 and 197 (Outfit presets, Jason, Lucia), as port page ids. */
int jl_page_samples(int32_t page);
/* .text 0x1a35..0x1a4f: request 5 -> slot 20, 16..19 -> 21, otherwise the Slot slider minus one. */
int32_t jl_slot_of(int32_t request, int32_t slider);
/* .text 0x1a71..0x1aa8: slot 21 turns request 16 into 2 and 17..19 into 12; other slots keep the request. */
int32_t jl_code_of(int32_t request, int32_t slot);
/* .text 0x1abf..0x1ae1: the four words that must all be zero (model state, wear state, model request,
 * take-off request .bss 0x128d60). */
int jl_busy(int32_t model_state, int32_t wear_state, int32_t mdl_req, int32_t strip_req);
/* .text 0x21f4e..0x23349: the argument the machine starts with. Code 4 -> -1, 15 -> -6, 14 -> -5,
 * 6 -> r14 (the -2 of .text 0x1989), every other code -> the slot. */
int32_t jl_wear_arg(int32_t code, int32_t slot, int32_t r14);
/* .text 0x21f37 and 0x22370: 1 for a slot without a record or with item count 0 (.text 0x1aba keeps the slot
 * at 0..21; 21 has no port and 20 is the undo slot). */
int jl_slot_empty(int32_t slot);
/* The pointer test of .text 0x2614f and FUN_001604de: at least 0x10000, below 0x800000000000, 8-byte aligned. */
int jl_pointer_ok(uint64_t p);
/* FUN_0015f20f (.text 0x5f20f): model != 0 and equal to the ped's effective or raw model. */
int jl_model_matches(FxEntity ped, uint64_t model);
/* FUN_001604de (.text 0x604de): the model of the row whose name hash the ped carries (object + 0x20,
 * + 0x68), else its raw model (object + 0x20, + 0x60, FUN_0015cdff). */
uint64_t jl_effective_model(FxEntity ped);
uint64_t jl_raw_model(FxEntity ped);
/* .text 0x233a5..0x233c9: the first model row with this model id, -1 when there is none. */
int32_t jl_model_index(uint64_t model);
#endif
