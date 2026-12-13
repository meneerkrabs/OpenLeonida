/* Player Model effects: the rows whose v0.6 behaviour is menu state plus an existing open-menu
 * mechanism. Every claim below cites the v0.6 code it was read from (Ghidra addresses = .text
 * vaddr + 0x100000); see playermodel_effects.h for what is deliberately not ported. */
#include "playermodel_effects.h"
#include "playermodel_menu.h"
#include "fun_menu.h"
#include "types.h"
#include "tables.h"
#include "globals.h"
#include "runtime.h"
#include "osk.h"
#include "offsets.h"
#include "self_menu.h"

#define PM_PED_STATE 0x70406b0u /* TSV 0x7B4746AD264EF619; v0.6 0x13e60e.c @ 0x40b86, 2 slots */

PmSlotRecord g_pmSlots[PM_SLOT_COUNT + 1];
PmFxState g_pmFx = {.typed_index = -1, .cleared_slot = -1};

/* v0.6 .rodata 0xd36d0, indexed by the choice value of "Random outfit every (saved!)" */
const int32_t kPmRandomSeconds[PM_RANDOM_SECONDS_MAX + 1] = {0, 5, 10, 30};

static char pm_typed[160]; /* v0.6 copies at most 0x9f bytes of the keyboard result (.text 0x11d22e) */

/* v0.6 FUN_001669bf(0, text): lower-case joaat with *0x401; the per-frame code then applies
 * .text 0x11d65c: h = ((h * 9) >> 11 ^ h * 9) * 0x8001. */
uint32_t pm_name_hash(const char* text)
{
	uint32_t h = 0;
	for (; *text; ++text) {
		uint8_t b = (uint8_t)*text;
		uint32_t v = (uint8_t)(b + 0xbf) > 0x19 ? b : (uint32_t)b + 0x20; /* 'A'..'Z' -> lower case */
		h = (h + v) * 0x401;
		h ^= h >> 6;
	}
	uint32_t h9 = h * 9;
	return ((h9 >> 11) ^ h9) * 0x8001;
}

/* v0.6 .text 0x11d6f0..: walk the 1664 rows of the model table at 0xea750 (12 bytes: u64 model id,
 * u32 name hash) and compare the hash at row + 8. The open kModels row is 24 bytes with the same
 * hash as its third word (ModelRow.u_08): "cs_tal_kb" -> 0xbfb47f6e = kModels[350].u_08. */
int pm_model_by_hash(uint32_t hash)
{
	for (int i = 0; i < 1664; ++i)
		if (kModels[i].u_08 == hash) return i;
	return -1;
}

static void pm_text_set(char* out, const char* text)
{
	while (*text) *out++ = *text++;
	*out = 0;
}

static int pm_ped_same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

/* v0.6 dispatcher case 53 -> DAT_0025b5e8 = 1 -> .text 0x1cc27..: FUN_0016662a(title at 0xe1b52,
 * no default text) opens the keyboard; the result is handled at .text 0x11d65c (see the tick). */
static int pm_type_model_name(void)
{
	if (!ol_osk_open("Model name (e.g. cs_tal_kb)", 0)) {
		g_pmFx.status = PM_FX_REQUEST; /* refused: a dialog is already open or the game blocks the keyboard */
		return 0;
	}
	g_pmFx.status = PM_FX_TYPING;
	g_pmFx.typing = 1;
	return 1;
}

/* v0.6 outfits request 3: FUN_00160814(slot, 0, 0) at .text 0x22178 removes the slot's items,
 * zeroes its model and count, then FUN_0015f163 writes /data/leonida/config/outfits.cfg and sound 3
 * plays. The file write is not ported (no presets file in the open menu); the record and the
 * "In this slot" text are. */
static int pm_clear_slot(void)
{
	int slot = g_pmSlot - 1; /* .text 0x1a49: slot index = slider - 1 */
	if (slot < 0 || slot >= PM_SLOT_COUNT) return 0;
	g_pmSlots[slot] = (PmSlotRecord){0, 0, 0, 0};
	pm_text_set(g_pmSlotText, "empty"); /* .text 0xc5d: a slot without items reads "empty" */
	g_pmFx.status = PM_FX_SLOT_CLEARED;
	g_pmFx.cleared_slot = slot;
	sound_hash(0x45021b6f); /* v0.6 sound 3 (.rodata 0xf8ab0) */
	return 1;
}

static int (*pm_perform_return)(void);
static int pm_return_pending;

void playermodel_effects_bind_return(int (*perform)(void))
{
	__atomic_store_n(&pm_perform_return, perform, __ATOMIC_RELEASE);
}

int playermodel_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	/* v0.6 0x16a328.c @ 0x6a614..0x6a635: both menu rows request the
	 * same saved-ped restore (arg 2). Keep other action-50 pages separate. */
	if ((page == OL_PM_OPTIONS_PAGE || page == FUN_MENU_ALIEN_PAGE) && action == 50 && arg == 2 &&
	    __atomic_load_n(&pm_perform_return, __ATOMIC_ACQUIRE)) {
		__atomic_store_n(&pm_return_pending, 1, __ATOMIC_RELEASE);
		return 1;
	}
	if (page == OL_PM_OPTIONS_PAGE && action == 53 && arg == 1) return pm_type_model_name();
	if (page == OL_PM_PRESETS_PAGE && action == 52 && arg == 3) return pm_clear_slot();
	/* Everything else is the outfit engine (FUN_0015f39c) or a per-frame machine this port cannot
	 * reach through fx.h: leave the published request for diagnostics and report "not performed". */
	g_pmFx.status = PM_FX_REQUEST;
	return 0;
}

/* .text 0x11d65c: the keyboard result is hashed and looked up in the model table; a match queues
 * the model change (DAT_0022897c = index, DAT_00228978 = 2 = pad.c action 16's g_mdlIdx/g_mdlReq),
 * no match plays sound 6 (.rodata 0xf8ab0 = 0xc9206cac). */
static void pm_typing_tick(void)
{
	int r = ol_osk_poll(pm_typed, sizeof pm_typed);
	if (r == 0) return; /* still open */
	g_pmFx.typing = 0;
	if (r == 1) {
		int index = pm_model_by_hash(pm_name_hash(pm_typed));
		g_pmFx.typed_index = index;
		if (index >= 0) {
			g_mdlIdx = index;
			g_mdlReq = 2;
			g_pmFx.status = PM_FX_TYPED_MATCH;
		} else {
			sound_hash(0xc9206cac);
			g_pmFx.status = PM_FX_TYPED_NOMATCH;
		}
	} else if (r == 2) {
		g_pmFx.status = PM_FX_TYPED_EMPTY;
	} else {
		g_pmFx.status = PM_FX_TYPED_CANCELLED;
	}
}

/* v0.6 FUN_0013e60e .text 0x40c30..0x41559: with a choice of 1..3 the player gets a random outfit
 * at once and then every {5, 10, 30} seconds (60 frames per second); when the player ped changes
 * the choice is switched back to Off (DAT_00282374 = 0). Each change here is only counted: the
 * random outfit itself (FUN_0015f39c(ped, -2)) is not ported. */
static void pm_random_tick(void)
{
	static int32_t prev_choice;
	FxEntity ped;
	int have = fx_player(&ped);
	int choice = g_pmRandomEvery;
	if (have && (!g_pmFx.have_ped || !pm_ped_same(ped, g_pmFx.last_ped))) {
		/* .text 0x40c8c: a ped other than the saved one ends the timer */
		if (g_pmFx.have_ped && choice) {
			g_pmRandomEvery = 0;
			choice = 0;
			++g_pmFx.random_resets;
		}
		g_pmFx.last_ped = ped;
		g_pmFx.have_ped = 1;
	}
	if (choice <= 0 || choice > PM_RANDOM_SECONDS_MAX) {
		g_pmFx.random_ticks = 0;
	} else if (prev_choice == 0) {
		/* .text 0x40fd5: the first change of a freshly switched-on timer is immediate */
		g_pmFx.random_ticks = 0;
		++g_pmFx.random_due;
	} else if (++g_pmFx.random_ticks >= PM_TICKS_PER_SECOND * kPmRandomSeconds[choice]) {
		g_pmFx.random_ticks = 0;
		++g_pmFx.random_due;
	}
	prev_choice = choice;
}

/* v0.6 0x15cdff.c @ 0x5cdff: the entity's 64-bit model ID is not the name hash
 * used by pm_model_by_hash. Resolver target from leonida06-menu.elf @ 0x5baf5. */
static int pm_model_readable(uintptr_t p)
{
	return p >= 0x10000 && p < UINT64_C(0x7fffffffff98) && !(p & 7);
}

static uint64_t pm_ped_model(FxEntity ped)
{
	uint64_t args[] = {(uintptr_t)ped.slot};
	uintptr_t entity = (uintptr_t)fx_call(GAME_ENTITY_FROM_HANDLE, args, 1);
	if (!pm_model_readable(entity)) return 0;
	uintptr_t info = (uintptr_t)fx_read64(entity + 0x20);
	return pm_model_readable(info) ? fx_read64(info + 0x60) : 0;
}

static uint64_t pm_model_id(int32_t index)
{
	return (uint64_t)kModels[index].u_10 | ((uint64_t)kModels[index].u_14 << 32);
}

/* v0.6 0x13e60e.c @ 0x40b76/0x41020: remember a custom model while alive; after
 * death wait for state zero, then use the existing Model Changer at most 10 times.
 * Use the 30 Hz constants, as in self_effects.c. Don't queue over a pending change. */
static void pm_keep_model_tick(void)
{
	static int32_t saved = -1;
	static uint32_t frame, last_request, attempts;
	static int after_death;
	++frame;
	if (!g_selfKeepModel) {
		saved = -1;
		after_death = 0;
		attempts = 0;
		return;
	}
	if (frame % 15 != 4) return;
	FxEntity ped;
	if (!fx_player(&ped)) return;
	uint64_t out[4] = {0};
	fx_native(PM_PED_STATE, ped.slot, 2, out);
	int32_t state = (int32_t)out[0];
	if (state >= 5) {
		if (saved >= 0 && !after_death) {
			after_death = 1;
			attempts = 0;
		}
		return;
	}
	uint64_t model = pm_ped_model(ped);
	if (!model) return; /* respawn/model transition has not produced a usable ped yet */
	if (after_death) {
		if (model == pm_model_id(saved) || attempts >= 10) {
			after_death = 0;
		} else {
			if (state == 0 && !g_mdlReq && !g_mdl.state && !g_mdl.outfit_active && frame - last_request >= 60) {
				g_mdlIdx = saved;
				g_mdlReq = 2;
				last_request = frame;
				++attempts;
			}
			return;
		}
	}
	if (saved >= 0 && model == pm_model_id(saved)) return;
	saved = -1;
	for (int32_t i = 2; i < (int32_t)(sizeof kModels / sizeof kModels[0]); ++i) {
		if (pm_model_id(i) == model) {
			saved = i;
			break;
		}
	}
}

void playermodel_effects_tick(void)
{
	if (__atomic_exchange_n(&pm_return_pending, 0, __ATOMIC_ACQ_REL)) {
		int (*perform)(void) = __atomic_load_n(&pm_perform_return, __ATOMIC_ACQUIRE);
		if (perform && perform()) fx_sound_ok();
		else fx_sound_fail();
	}
	if (g_pmFx.typing) pm_typing_tick();
	pm_keep_model_tick();
	pm_random_tick();
}
