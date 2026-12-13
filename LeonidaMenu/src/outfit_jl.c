/* "Load this slot on Jason" and "Load this slot on Lucia": claim, gate, ped choice and the model-first
 * state machine. See outfit_jl.h for what is ported and what still blocks the effect.
 *
 * Every step below cites the v0.6 menu-ELF instruction it was read from. The v0.6 dispatcher gets game
 * addresses 0x400000 lower than this port (tools/v06_port.py --verify reckons with that), the handle
 * resolver 0xaccc70 is a naked call there and carries no bias (.text 0x5baf5). */
#include "outfit_jl.h"
#include "offsets.h"
#include "tables.h"
#include "globals.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"

#define H_ALT_PED 0x707c390u /* hash _0xDA47D31E9BE29968, tsv 5682; v0.6 0x26122; 0 slots -> Entity */

/* Object fields read by FUN_001604de (.text 0x604f1 and 0x6051d) and FUN_0015cdff (.text 0x5ce11). */
#define JL_INFO 0x20u       /* entity object -> ped info pointer */
#define JL_NAME_HASH 0x68u  /* ped info -> u32 name hash of the model the ped plays */
#define JL_RAW_MODEL 0x60u  /* ped info -> u64 model id */

_Static_assert(sizeof kModels / sizeof kModels[0] == JL_MODEL_ROWS, "v0.6 model table has 0x680 rows");
_Static_assert(sizeof(PmSlotRecord) == 16, "v0.6 slot record is 16 bytes");
_Static_assert(offsetof(PmSlotRecord, count) == 0xa, "v0.6 tests the word at record + 0xa for an empty slot");

JlState g_jl;

static JlWear jl_wear_hook;
static JlUndo jl_undo_hook;
static JlAvailable jl_available_hook;

void jl_bind(JlWear wear, JlUndo undo, JlAvailable available)
{
	jl_wear_hook = wear;
	jl_undo_hook = undo;
	jl_available_hook = available;
}

/* ---- pure transcription ------------------------------------------------------------------------------- */

/* .text 0xab926: edi = arg - 20; below 2 -> FUN_001ac907(edi) picks 12 (true) or 2; arg 40 sets the
 * favorite flag (0xabf36); every other argument is the request itself (0xabf4a). */
int32_t jl_claim(int32_t arg, int alt_is_row)
{
	if (arg == JL_ARG_JASON || arg == JL_ARG_LUCIA) return alt_is_row ? JL_REQ_ALT : JL_REQ_LOAD;
	if (arg == 40) return JL_FLAG_ROW;
	return arg;
}

/* FUN_001ac907 (.text 0xac907): the latched word 0x1289c4 is nonzero and equals the dword at
 * model row + 8 (0xea750 + row * 0xc + 8). */
int jl_latched_is(uint32_t latched, uint32_t row_hash)
{
	return latched != 0 && latched == row_hash;
}

/* .text 0x260e7 / 0x260f2 / 0x260ff: pages 0x3e, 0xc4 and 0xc5. */
int jl_page_samples(int32_t page)
{
	return page == OL_PM_PRESETS_PAGE || page == OL_PM_JASON_PAGE || page == OL_PM_LUCIA_PAGE;
}

/* .text 0x1a35..0x1a4f: rbx enters as 0x14 (.text 0x198d). Request 5 keeps it (the undo slot 20);
 * request & ~3 == 0x10 (16..19) makes it 0x15; everything else is the Slot slider (.data 0x1186a8) - 1. */
int32_t jl_slot_of(int32_t request, int32_t slider)
{
	if (request == 5) return JL_UNDO_SLOT;
	if ((request & ~3) == 0x10) return JL_SLOT_BOTH;
	return slider - 1;
}

/* .text 0x1a71..0x1aa8: r15 starts as 12, becomes 2 for request 0x10, and is overwritten by the request
 * itself unless the slot is 0x15. */
int32_t jl_code_of(int32_t request, int32_t slot)
{
	if (slot != JL_SLOT_BOTH) return request;
	return request == 0x10 ? JL_REQ_LOAD : JL_REQ_ALT;
}

/* .text 0x1abf..0x1ae1: .bss 0x1288e8 (model state), 0x128918 (wear state), 0x128978 (model request)
 * and 0x128d60 (take-off request) all have to be zero before the engine starts. */
int jl_busy(int32_t model_state, int32_t wear_state, int32_t mdl_req, int32_t strip_req)
{
	return (model_state | wear_state | mdl_req | strip_req) != 0;
}

/* .text 0x21f56..0x23381 after FUN_0016055d(0x14): request 4 starts with -1, 15 with -6, 14 with -5,
 * 6 with r14 (the -2 of .text 0x1989, the random outfit), every other request with the slot in ebx. */
int32_t jl_wear_arg(int32_t code, int32_t slot, int32_t r14)
{
	switch (code) {
	case 4: return -1;
	case 15: return -6;
	case 14: return -5;
	case 6: return r14;
	default: return slot;
	}
}

/* .text 0x2614f..0x26172 and FUN_001604de (.text 0x604f9..0x6051b): (p + 0xffff800000000000) below
 * 0xffff800000010000, or p & 7, means unreadable. That is p < 0x10000 or p >= 0x800000000000. */
int jl_pointer_ok(uint64_t p)
{
	return p >= 0x10000u && p < 0x800000000000ull && !(p & 7);
}

/* ---- the ped objects ---------------------------------------------------------------------------------- */

/* FUN_0015bae8 (.text 0x5bae8): both handle words zero -> 0, else the game resolves the object
 * (naked call to 0xaccc70 on .text 0x5baf5, the same resolver runtime.c and fx.c use). */
static uintptr_t jl_entity(FxEntity ped)
{
	if (!(ped.slot[0] | ped.slot[1])) return 0;
	uint64_t args[] = {(uintptr_t)ped.slot};
	return (uintptr_t)fx_call(GAME_ENTITY_FROM_HANDLE, args, 1);
}

/* object + 0x20 (.text 0x2614b). v0.6 reads it without a test in FUN_0015cdff and FUN_001604de; this port
 * reads through a pointer only when it passes the test the sampler applies to it. */
static uintptr_t jl_info(FxEntity ped)
{
	uintptr_t entity = jl_entity(ped);
	uint64_t info = entity ? fx_read64(entity + JL_INFO) : 0;
	return jl_pointer_ok(info) ? (uintptr_t)info : 0;
}

/* FUN_0015cdff (.text 0x5cdff): *(*(object + 0x20) + 0x60). */
uint64_t jl_raw_model(FxEntity ped)
{
	uintptr_t info = jl_info(ped);
	return info ? fx_read64(info + JL_RAW_MODEL) : 0;
}

static uint64_t jl_model_id(int32_t row)
{
	return (uint64_t)kModels[row].u_10 | ((uint64_t)kModels[row].u_14 << 32);
}

/* FUN_001604de (.text 0x604de): a nonzero name hash at info + 0x68 selects the model row with that hash
 * (0x6053b: row + 8), which is the model a soft-swapped ped plays; anything else is the raw model. */
uint64_t jl_effective_model(FxEntity ped)
{
	uintptr_t info = jl_info(ped);
	if (info) {
		uint32_t hash = fx_read32(info + JL_NAME_HASH);
		if (hash != 0)
			for (int32_t i = 0; i < JL_MODEL_ROWS; ++i)
				if (kModels[i].u_08 == hash) return jl_model_id(i);
	}
	return jl_raw_model(ped);
}

/* FUN_0015f20f (.text 0x5f20f): model 0 never matches; the effective model or the raw model equals it. */
int jl_model_matches(FxEntity ped, uint64_t model)
{
	return model != 0 && (model == jl_effective_model(ped) || model == jl_raw_model(ped));
}

/* .text 0x233a5..0x233c9: walk the 0x680 rows of 12 bytes for the slot's model id. */
int32_t jl_model_index(uint64_t model)
{
	for (int32_t i = 0; i < JL_MODEL_ROWS; ++i)
		if (jl_model_id(i) == model) return i;
	return -1;
}

/* v0.6 slot store .bss 0x136d98: 16-byte records from +0x10, slots 0..19 and the undo slot 20, the same
 * records playermodel_effects.c keeps in g_pmSlots. Record 21 (.bss 0x136590, the "both" record of
 * requests 5-less and 16..19) is not ported and reads as "no record". */
static const PmSlotRecord* jl_record(int32_t slot)
{
	return slot >= 0 && slot <= PM_UNDO_SLOT ? &g_pmSlots[slot] : 0;
}

/* .text 0x21f37 and 0x22370: cmpw $0, 0xa(%rdx). A slot without a record, or whose record has item count 0,
 * is empty and both requests refuse it before anything else. */
int jl_slot_empty(int32_t slot)
{
	const PmSlotRecord* rec = jl_record(slot);
	return !rec || rec->count == 0;
}

/* ---- the frame ---------------------------------------------------------------------------------------- */

/* .text 0x1b16: state 0 and sound 6. */
static void jl_fail(int32_t status)
{
	g_jl.state = 0;
	g_jl.status = status;
	fx_sound_fail();
}

/* .text 0x260c1..0x26178, called from .text 0x466. On the three pages a 16th frame always samples (0x26106
 * testl $0xf, then 0x26110 je straight on), and any other frame samples while the word is zero (0x26112
 * cmpl, 0x26119 jne past the sample). The two jumps are two ways in, not two conditions: the word follows
 * the alt ped and is refreshed every 16 frames, so after a protagonist switch the Jason and Lucia rows
 * claim the other request within those frames. The sample: native 0x6c7c390 with no arguments into a wiped
 * buffer, the object behind the handle, its + 0x20, and only for a readable pointer the dword at + 0x68;
 * r14d stays 0 otherwise and 0x26178 stores it either way. */
static void jl_sample(void)
{
	if (!jl_page_samples(g_page)) return;
	if (((uint32_t)g_frame & 0xf) != 0 && g_jl.latched != 0) return;
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_ALT_PED, 0, 0, out);
	FxEntity alt = {{out[0], out[1]}};
	uintptr_t info = jl_info(alt);
	g_jl.latched = info ? fx_read32(info + JL_NAME_HASH) : 0;
}

/* .text 0x18ea, state 1: at most 900 frames; wait for the model state and the model request to clear
 * (0x1903); the player has to exist and to wear the slot's model now (0x1966), then the wear state. */
static void jl_tick_model(void)
{
	FxEntity player;
	const PmSlotRecord* rec;
	if (++g_jl.wait > JL_MODEL_WAIT_MAX) {
		jl_fail(JL_ST_TIMEOUT);
		return;
	}
	if ((g_mdl.state | g_mdlReq) != 0) return;
	if (!fx_player(&player)) {
		jl_fail(JL_ST_NO_PLAYER);
		return;
	}
	rec = jl_record(g_jl.arg);
	if (!rec || !jl_model_matches(player, rec->model)) {
		jl_fail(JL_ST_WRONG_MODEL);
		return;
	}
	g_jl.state = 2;
	g_jl.wait = 0;
	g_jl.status = JL_ST_WEAR;
}

/* .text 0x184b, state 2: ten frames first; up to frame 299 a slot (arg >= 0) keeps waiting while
 * FUN_0015f24b reports 0; then state 0, the player again, and FUN_0015f39c(player, arg). v0.6 asks the
 * player native up to three times here; one read per frame gives the same branches. */
static void jl_tick_wear(void)
{
	FxEntity player;
	int have = fx_player(&player);
	uint32_t wait = ++g_jl.wait;
	if (wait < JL_WEAR_DELAY) return;
	if (wait <= JL_WEAR_WAIT_MAX && g_jl.arg >= 0 && have && jl_available_hook &&
	    !jl_available_hook(g_jl.arg, player)) return;
	g_jl.state = 0;
	if (!have) {
		jl_fail(JL_ST_NO_PLAYER);
		return;
	}
	if (!jl_wear_hook(player, g_jl.arg)) {
		jl_fail(JL_ST_WEAR_REFUSED);
		return;
	}
	g_jl.status = JL_ST_DONE;
}

/* .text 0x2334b: arg, wait 0 and state 2; a negative arg is left to the wear state; a player that already
 * wears the slot's model goes straight to it (0x23398); otherwise the row of the slot's model feeds the
 * Model Changer (g_mdlIdx / g_mdlReq = 2, pad.c action 16) and the state becomes 1. */
static void jl_begin(FxEntity player, int32_t slot, int32_t arg)
{
	const PmSlotRecord* rec = jl_record(slot);
	int32_t index;
	g_jl.arg = arg;
	g_jl.wait = 0;
	g_jl.state = 2;
	if (arg < 0) {
		g_jl.status = JL_ST_WEAR;
		return;
	}
	if (rec && jl_model_matches(player, rec->model)) {
		g_jl.status = JL_ST_WEAR;
		return;
	}
	index = rec ? jl_model_index(rec->model) : -1;
	if (index < 0) {
		jl_fail(JL_ST_NO_MODEL);
		return;
	}
	g_mdlIdx = index;
	g_mdlReq = 2;
	g_jl.state = 1;
	g_jl.status = JL_ST_MODEL;
}

/* .text 0x21f14 (jump table 0xd4eb4, entry 1): the slot's record needs a nonzero count at + 0xa
 * (0x21f37); then FUN_0016055d(0x14) snapshots the current outfit into slot 20 (0x21f4e, result ignored);
 * request 2 is not one of the four special codes, so the machine starts with the slot (0x23349). */
static void jl_load(FxEntity player, int32_t code, int32_t slot)
{
	if (jl_slot_empty(slot)) {
		jl_fail(JL_ST_EMPTY_SLOT);
		return;
	}
	if (jl_undo_hook) jl_undo_hook(JL_UNDO_SLOT);
	jl_begin(player, slot, jl_wear_arg(code, slot, -2));
}

/* .text 0x22197 (jump table entry 11) with request 12: none of its side conditions hold (the slot is not
 * 21 and the request is not 18), so 0x222cb asks native 0x6c7c390 for the ped. 0x22370: the slot's count
 * must be nonzero, 0x22385 the object behind the handle must exist, 0x2239f FUN_0015f20f must confirm the
 * ped wears the slot's model; 0x1536e then hands the slot to FUN_0015f39c with that ped. The message of
 * 0x2236b ("outfits: slot %d (model %x) on ped %x (model %x)") is not shown by this port. */
static void jl_wear_alt(int32_t slot)
{
	const PmSlotRecord* rec = jl_record(slot);
	uint64_t out[4] = {0, 0, 0, 0};
	FxEntity alt;
	fx_native(H_ALT_PED, 0, 0, out);
	alt.slot[0] = out[0];
	alt.slot[1] = out[1];
	g_jl.alt = alt;
	if (jl_slot_empty(slot)) {
		jl_fail(JL_ST_EMPTY_SLOT);
		return;
	}
	if (!jl_entity(alt)) {
		jl_fail(JL_ST_NO_ALT);
		return;
	}
	if (!jl_model_matches(alt, rec->model)) {
		jl_fail(JL_ST_MODEL_MISMATCH);
		return;
	}
	if (!jl_wear_hook(alt, slot)) {
		jl_fail(JL_ST_WEAR_REFUSED);
		return;
	}
	g_jl.status = JL_ST_WEAR_ALT;
}

/* .text 0x1a21: nothing pending -> done; the presets file busy (.bss 0x136534) -> the request waits;
 * then it is consumed and split into slot and code. .text 0x1aba: slot above 21 or any busy word refuses
 * it (0x1ae7 message, 0x1b16 sound 6). .text 0x664e: no player ped refuses it too. Requests 12 and 2
 * reach 0x21ba9 and the jump table; .text 0x664e..0x14dc2 only routes, nothing is read on the way.
 * The slot test is unsigned (cmpl $0x15, %ebx; ja), so the -1 of a slider below its minimum of 1 is refused
 * there as well and never reaches a record. */
static void jl_dispatch(void)
{
	int32_t request = g_jl.request;
	int32_t slot, code;
	FxEntity player;
	if (request == 0) return;
	if (g_jl.presets_busy != 0) return;
	g_jl.request = 0;
	slot = jl_slot_of(request, g_pmSlot);
	code = jl_code_of(request, slot);
	if ((uint32_t)slot > JL_SLOT_BOTH || jl_busy(g_mdl.state, g_mdl.outfit_active, g_mdlReq, 0)) {
		jl_fail(JL_ST_REFUSED_BUSY); /* .bss 0x128d60 has no port yet and reads as 0 */
		return;
	}
	/* Port guard, not in v0.6: without the wardrobe engine a load must not change the player's model
	 * and then stop halfway. */
	if (!jl_wear_hook) {
		jl_fail(JL_ST_UNBOUND);
		return;
	}
	if (!fx_player(&player)) {
		jl_fail(JL_ST_REFUSED_PLAYER);
		return;
	}
	if (code == JL_REQ_ALT) jl_wear_alt(slot);
	else if (code == JL_REQ_LOAD) jl_load(player, code, slot);
}

/* The menu row. Only arg 20 and 21 are the rows of this module: the Jason row tests model row 0 and the
 * Lucia row row 1 (.text 0xab929, edi = arg - 20), which turns the claim into request 12 or 2. Every other
 * argument of action 52 belongs to another row and is left to its own handler. */
int jl_action(int32_t arg)
{
	int row = arg - JL_ARG_JASON;
	int alt_is_row;
	if (row != 0 && row != 1) return 0;
	alt_is_row = jl_latched_is(g_jl.latched, kModels[row].u_08);
	g_jl.request = jl_claim(arg, alt_is_row);
	g_jl.status = JL_ST_CLAIMED;
	return 1;
}

void jl_tick(void)
{
	jl_sample();
	if (g_jl.state == 1) {
		jl_tick_model();
		return;
	}
	if (g_jl.state == 2) {
		jl_tick_wear();
		return;
	}
	jl_dispatch();
}
