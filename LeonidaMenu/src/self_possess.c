/* Self > "Possess, clone, forcefield" (v0.6 p208), game side. See self_possess.h.
 *
 * EVIDENCE. The v0.6 rows of the page (parity/v06/row-metadata.json, page 208, structs
 * 0xcdfe0..0xce1e0) and the leonida06-menu.elf disassembly. The menu side of the page
 * already exists in tables/menu_self.c with its "effect: ..." markers; this module is
 * the game side. Runtime addresses = v0.6 image offset + 0x400000, the convention of
 * tools/game/native_handlers.tsv ("tsv").
 *
 * Row facts, row by row:
 *
 * 1. Forcefield (choice, v0.6 word 0x14f0d0 .bss, Off/Push/Destroy/Push + Destroy):
 *    INERT here. The v0.6 effect body is the state machine from .text 0xed0b in the
 *    menu tick: it latches the crosshair ray target (menu ray helper 0x5c598 at
 *    0xed51, the same packed-ray helper the consumer at 0x2c124 uses) and the
 *    destroy flag (choice >= 2, 0xed6b setge) into the words 0x14f0d8/0x14f0dc/
 *    0x14f0e0/0x14f0e8/0x14f0f0/0x14f0f8/0x14f0fc, then walks the raw game entity
 *    pool from 0xf48e onward (0x1ffff handle masks, +0xe8 type bits, the vtable call
 *    at 0x4029d0, per-target arrays 0x14f100/0x14fa60/0x150550 and the roster at
 *    0x152600 with the 0x3a per-entry flag and the 60-tick retrigger at 0xf0a2).
 *    Missing stones: no port helper for the menu-internal crosshair ray (fx.h has
 *    only world-space rays) and no game entity pool iterator (fx_nearby_peds is
 *    ped-pool only), so the Push/Destroy branches cannot be reproduced faithfully.
 *    What IS proven and kept: the ragdoll exclusion reads 0x14f0d0 at 0x3e7a1 and
 *    self_effects.c act_ragdoll already honours it; this module touches no game
 *    call for the row.
 *
 * 2. Possess radius (m) (slider, v0.6 word 0x1192f0 .data, min 10, max 500, step 10):
 *    BUILT. The only read site of the word in the ELF is 0x6a46f/0x6a47d: two
 *    vcvtsi2ssl loads converted to float and multiplied (radius squared) for a
 *    distance^2 comparison. This port applies the slider as the metres radius of the
 *    nearest-ped query of row 3, clamped to the v0.6 slider bounds 10..500.
 *
 * 3. Possess nearest ped (action 50, arg 1): BUILT from proven stones only.
 *    v0.6 facts: the case block at .text 0xabd47 stores the row arg in the pending
 *    word 0x1510c4; its single reader is 0x2c112 (cleared at 0x2c131). Per
 *    parity/v06/actions/self-weapon.md blocker B5 that word doubles as a repeat
 *    interval, so the v0.6 per-row consumer, candidate filters and ownership cannot
 *    be separated statically - the row's own port is the composition below, every
 *    call proven elsewhere:
 *      - fx_nearby_peds(radius): the proven ped pool scan (fx.h, also used by
 *        self_stealth.c 0x2c732), nearest first, player excluded;
 *      - H_PED_STATE 0x70406b0, 2 slots: the dead test, v0.6 0x9a4b/0x9a55
 *        (cmp $5); this port skips candidates with state >= 5 (the bodyguard
 *        BG_N_PED_STATE reading of the same handler);
 *      - H_CHANGE_PED 0x707c7a0 (tsv: CHANGE_PLAYER_PED), 6 slots {player, ped,
 *        0, 0, 0}, bool result (v0.6 0x3f2ec, testb $1 at 0x3f2f9): the same call
 *        runtime.c become() makes as NATIVE_CHANGE_PLAYER_PED.
 *    Ownership of the original character handle (the runtime.c become() pattern):
 *    the player ped before the first swap is latched and only a successful Return
 *    or reset clears it, so chained possessions return to the real character.
 *
 * 4. Return to my character (action 50, arg 2): BUILT, same stones as row 3. The
 *    v0.6 restore path is blocked by B5 (and is not the Player Model reset with the
 *    same action/arg pair); this port swaps back to the latched original with the
 *    proven CHANGE_PLAYER_PED call and clears the latch only on its bool success.
 *
 * 5. Hold Square to possess (toggle, v0.6 word 0x1510dc .bss): use the existing nearest-ped action. The word
 *    is read once in the ELF at 0x2d6da, gating the possession prompt path inside
 *    FUN_0012c0fe; the surrounding hold timer (0x151838 versus the frame counter,
 *    the 0xf0 = 240 window at 0x2d68d/0x2d693) is menu-internal prompt state. The
 *    game-side Square hold threshold the worklist asks for is not identified, so
 *    the port uses its own release-gated threshold below.
 *
 * 6. Clone yourself (action 50, arg 3): INERT here. No proven clone creation ABI:
 *    CLONE_PED (tsv 0x7056230) has no call site anywhere in the v0.6 .text (the
 *    self_effects.c evidence rule), the action-50 consumer attribution is blocked
 *    by B5, and the menu's own ped creation state machine (teleport_model.inc
 *    model_tick, driven by bodyguard_effects.c) is a model-swap producer, not a
 *    proven clone producer. Tracking of the returned clone cannot start without it.
 *
 * 7. Delete clones (action 50, arg 4): INERT here. The v0.6 cleanup is "the
 *    still-valid handles owned by the clone action"; row 6 cannot produce that
 *    roster, so there is nothing this row may delete (ped_delete() of runtime.c
 *    stays reserved for the row that can own handles).
 */
#include "self_possess.h"
#include "fx.h"
#include "self_menu.h"

/* ---- handlers (runtime = v0.6 image offset + 0x400000) ---- */
#define H_CHANGE_PED 0x707c7a0u /* tsv: CHANGE_PLAYER_PED(Any, Entity, BOOL, BOOL, BOOL); 6 slots; v0.6 0x3f2ec */
#define H_PED_STATE 0x70406b0u  /* hash 0x7B4746AD264EF619; 2 slots, int result; v0.6 0x9a4b (cmp $5 at 0x9a55) */

/* ---- v0.6 row facts ---- */
#define V06_ACTION 50u         /* the page-50 action pair of rows 3, 4, 6 and 7; v0.6 case block 0xabd47 */
#define V06_ARG_POSSESS 1      /* "Possess nearest ped", pending word 0x1510c4, reader 0x2c112 */
#define V06_ARG_RETURN 2       /* "Return to my character", same pair, blocked by self-weapon.md B5 */
#define V06_ARG_CLONE 3        /* "Clone yourself", inert: no proven clone creation ABI */
#define V06_ARG_DELETE 4       /* "Delete clones", inert: no clone roster to clean up */
#define K_RADIUS_MIN 10        /* v0.6 slider 0x1192f0 min (row-metadata p208) */
#define K_RADIUS_MAX 500       /* v0.6 slider 0x1192f0 max (row-metadata p208) */
#define K_DEAD_STATE 5         /* the dead state of H_PED_STATE (v0.6 0x9a55 cmp $5; >= 5 per BG_N_PED_STATE) */
#define POSSESS_CANDIDATES 16  /* the scan window of fx_nearby_peds, the FX_SCAN_MAX of fx.h */

static const FxEntity s_none;
static FxEntity s_possessed; /* this port's latch, the place of the unattributable v0.6 0x1510c4 consumer */
static FxEntity s_original;  /* the original character handle, the runtime.c become() ownership pattern */

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

/* H_PED_STATE, 2 slots {ped}; the dead test. */
static int ped_state(FxEntity ped)
{
	uint64_t args[2] = {ped.slot[0], ped.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(H_PED_STATE, args, 2, out);
	return (int32_t)out[0];
}

/* H_CHANGE_PED, 6 slots {player, ped, 0, 0, 0}; bool result, the 0x3f2f9 testb $1. */
static int change_ped(FxEntity ped)
{
	uint64_t args[6] = {0, ped.slot[0], ped.slot[1], 0, 0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_CHANGE_PED, args, 6, out);
	return (int)(out[0] & 1u);
}

static float possess_radius(void)
{
	/* Row 2: the v0.6 slider word 0x1192f0, read only at 0x6a46f/0x6a47d as a
	 * float pair multiplied into a squared radius. Slider bounds 10..500. */
	int32_t r = g_selfPossessRadius;
	if (r < K_RADIUS_MIN) r = K_RADIUS_MIN;
	if (r > K_RADIUS_MAX) r = K_RADIUS_MAX;
	return (float)r;
}

/* Row 3, action 50/1. */
static int possess_nearest(void)
{
	FxEntity me;
	if (!fx_player(&me)) return 0;
	FxEntity found[POSSESS_CANDIDATES];
	int n = fx_nearby_peds(possess_radius(), found, POSSESS_CANDIDATES);
	for (int i = 0; i < n; ++i) {
		if (!fx_valid(found[i])) continue;           /* zero handle */
		if (same(found[i], me)) continue;            /* never possess the current ped */
		if (ped_state(found[i]) >= K_DEAD_STATE) continue; /* dead candidates fall through */
		if (!change_ped(found[i])) continue;         /* swap refused (0x3f2f9): next candidate */
		if (!s_possessed.slot[0] && !s_possessed.slot[1])
			s_original = me;                         /* the first swap owns the original handle */
		s_possessed = found[i];
		return 1;
	}
	return 0;
}

/* Row 5. Local policy, not the prompt timeout: one attempt after 30 uninterrupted
 * script samples. Require release even after an interrupted chord. */
void self_possess_hold_tick(uint32_t buttons, int blocked)
{
    static unsigned samples;
    if (!(buttons & 0x8000u)) samples = 0;
    else if (!g_selfHoldSquare || blocked || (buttons & 2u)) samples = 30;
    else if (samples < 30 && ++samples == 30) (void)possess_nearest();
}

/* Row 4, action 50/2. */
static int possess_return(void)
{
	if (!s_possessed.slot[0] && !s_possessed.slot[1]) return 0;
	if (!change_ped(s_original)) return 0;
	s_possessed = s_none;
	return 1;
}

int self_possess_action(int32_t page, uint8_t action, int32_t arg)
{
	if (page != OL_SELF_POSSESS_PAGE || (uint32_t)action != V06_ACTION) return 0;
	if (arg == V06_ARG_POSSESS) return possess_nearest();
	if (arg == V06_ARG_RETURN) return possess_return();
	/* Rows 1, 6 and 7 stay inert. Row 5 uses the script tick. */
	return 0;
}

int self_possess_latch(FxEntity* possessed, FxEntity* original)
{
	int owned = (s_possessed.slot[0] | s_possessed.slot[1]) != 0;
	if (owned && possessed) *possessed = s_possessed;
	if (original) *original = s_original;
	return owned;
}

#ifdef SELF_POSSESS_TEST
void self_possess_reset(void)
{
	s_possessed = s_none;
	s_original = s_none;
}
#endif
