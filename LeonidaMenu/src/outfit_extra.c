/* Outfit presets + Soft swap rows, game side. Faithful transcription of leonida06-menu.elf.
 *
 * EVIDENCE. Native dispatcher is menu 0x5b9cf (edi = handler, rsi = args, edx = slots, rcx = out)
 * and adds 0x400000 itself, so runtime = immediate + 0x400000. Plain game functions are called with
 * `movl $addr,%eax; callq *%rax` and carry NO bias. tools/v06_port.py --verify checks every
 * "v0.6 0x<site>" define below. Menu 0x5c160 (the scanner's dispatcher) is not used by these rows,
 * the sites go through 0x5b9cf or the wrappers 0x5d01a / 0x62365 (args {rdx,rcx,r8,r9,stack}).
 *
 * Wardrobe engine FUN_0015f39c(rdi = &2-lane ped handle, esi = request), returns non-zero on success:
 *   -1 naked (row site .text 0x221e8), -2 random (0x221e4), -5 remove tattoos (0x221ec),
 *   -3 (0x61911), -4 (0x807f7), -6 (cmp at 0x5f44f), 0..0x13 preset slots, 0x14 undo slot,
 *   0x15 = slot 21 copy at 0x136590/0x1365a0. Nearest-ped block .text 0x15334: ebx = -1 (r15 != 0xd),
 *   -5 (r15 == 0xd), r14d when r15 == 7 (r14d = -2 is read at 0x198b in the sibling path, not proven here),
 *   then jmp 0x18d8 -> 0x5f39c(&0x4a0(rsp) handle from 0x5ce1b, ebx).
 * Per-item work inside the engine (all 2 slots, args {id = u32 at 0x136558, value}):
 *   apply  0x5f937 / 0x6003c / 0x5ff15  0x6faf1d0 {id, (u64)b << 32 | a}, out bit0 = applied
 *   remove 0x5ff52 / 0x601e7 / 0x5d838  0x6fb1940 {id, value}
 *   sync   0x5f380                       0x6fadd30 {lane0 = *(0x129250+idx*0x60+0x50), lane1 = u32 +0x58}
 *   done   0x5fccf / 0x60760             0x6faeea0 {id}  (1 slot)
 * Plain functions: 0x6034f60 / 0x6034dc0 (0x5fbb2, cmov on bit 8), 0x6048470 (0x5fc4c: edi = id, esi = 6,
 * rest zero), 0x82deb0 (registry lookup {pool 0xe95fb08.., hash}), 0x985520, 0x2ec0430 (arg = 0x604de()).
 *
 * Row map (v0.6 order):
 *   Save current outfit here          .text 0x15334 region is the nearest-ped request block, NOT the save.
 *                                     The save is 0x6055d(slot) (called 0x21f51 with 0x14, 0x2b093 with 0x15,
 *                                     0x41418 with 0x14). BLOCKED: 0x6055d copies 0x13b340 items + 0x619be.
 *   Load (model, then outfit)         .text 0x664e: request 9/10 gate -> REQUEST_MODEL 0x70d1e10 at 0x1164
 *                                     {hash, 0}; completion is checked by menu code. BLOCKED: engine + resolver.
 *   Naked / Random / Remove tattoos   engine requests -1 / -2 / -5, BLOCKED: engine.
 *   Undo last change                  slot 0x14: saved by 0x6055d(0x14); restore through engine request 0x14
 *                                     (read at 0x9a00b, row binding not proven). BLOCKED: snapshot engine.
 *   ... nearest ped                   same requests on the 0x5ce1b handle (0x15334 block). BLOCKED: engine.
 *   Lucia / Jason plays as this model .text 0x664e: request 9 / 10, selector u32 at 0x139634; per-frame loop
 *                                     0x10e2 over 2 records at 0x136450 (stride 0x48); owner write
 *                                     *(info + 0x60) = ped handle at 0x1132. BLOCKED: 0x5ef7e/0x5efe7.
 *   Keep walk & voice                 0x61017(idx, flag 0x1399b4) every frame (0x1145) and on stop (0x6025a, 1).
 *                                     BUILT: the copy (oe_walkvoice_copy). BLOCKED: info address resolver.
 */
#include "outfit_extra.h"
#include <stddef.h>

/* ---- natives (runtime = v0.6 immediate + 0x400000) ---- */
#define H_ITEM_APPLY 0x6faf1d0u   /* v0.6 0x5f937: 2 slots {id, b<<32|a}, out bit 0 */
#define H_ITEM_REMOVE 0x6fb1940u  /* v0.6 0x5ff52: 2 slots {id, value} (also 0x5d838, 0x601e7) */
#define H_SNAP_SYNC 0x6fadd30u    /* v0.6 0x5f380: 2 slots {lane0, lane1} */
#define H_SNAP_RELEASE 0x6faeea0u /* v0.6 0x5fccf: 1 slot {id} (also 0x60760) */
#define H_REQUEST_MODEL 0x70d1e10u /* v0.6 0x1164: 2 slots {hash, 0}; tsv REQUEST_MODEL */
#define H_MODEL_DONE 0x70d1ff0u   /* v0.6 0x68f2: 1 slot via wrapper 0x62365 {entity} */
#define H_SWAP_ACTIVE 0x70d6590u  /* v0.6 0x60283: 2 slots {handle0, 0} via wrapper 0x5d01a (pushq $2 at 0x5d03b), out bit 0 */
#define H_SAVE_A 0x71a0790u       /* v0.6 0x15391: 3 slots (block 0x1537e, unbound to a row) */
#define H_SAVE_B 0x7193a60u       /* v0.6 0x153b7: 3 slots {a, b, value} */

/* ---- plain game functions (no bias) and menu data (site .text, no bias) ---- */
#define D_FN_ITEM_A 0x6034f60u    /* site .text 0x5fbb2 (bit 8 clear) */
#define D_FN_ITEM_B 0x6034dc0u    /* site .text 0x5fbb7 */
#define D_FN_STATE 0x6048470u     /* site .text 0x5fc4c: edi = id, esi = 6 */
#define D_FN_REGISTRY 0x82deb0u   /* site .text 0x5f8c1: rdi = pool, esi = hash */
#define D_FN_PED_INFO 0x985520u   /* site .text 0x5dfd6 / 0x6112c: edi = entity +0x9c */
#define A_POOL_FIRST 0xe95fb08u   /* site .text 0x5f8a1: 3 pools, stride 0x30, end 0xe95fb98 */
#define A_POOL_END 0xe95fb98u     /* site .text 0x5f8b2 */
#define A_ID_STATE 0x136558u      /* menu u32: request id, read at 0x5f929 */
#define A_CUR_PED 0x136560u       /* menu ptr: current outfit record */
#define A_SLOT_TABLE 0x136d98u    /* menu: slot records, stride 0x10, slot 0x15 at 0x136590 */
#define A_SLOT21 0x136590u        /* site .text 0x5f27b */
#define A_SLOT21_ITEMS 0x1365a0u  /* site .text 0x5f65d */
#define A_ITEM_BUF 0x13b340u      /* menu: 8-byte item pairs, cap 0x40 */
#define A_REG_TABLE 0x129340u     /* site .text 0x5dff7: registry, stride 0x10, key u32 +0, value +0xc */
#define A_REG_INDEX 0x129310u     /* site .text 0x5df3e */
#define A_REG_BASE 0x129250u      /* site .text 0x5df44: stride 0x60 */
#define A_ITEM_TABLE 0xf3a20u     /* site .text 0x5e7a2: rodata, stride 0x14, end 0x2850 (516 entries) */
#define A_RAND_STATE 0x13ce8cu    /* site .text 0x61cab: xorshift32 (13, 17, 5) */
#define A_SWAP_TABLE 0x136450u    /* site .text 0x61020: 2 records, stride 0x48, info ptr at +0x40 */
#define A_WV_TABLE 0x1399d0u      /* site .text 0x61019: stride 0xa8 */
#define A_WV_FLAG 0x1399b4u       /* site .text 0x113c: keep walk & voice flag */
#define A_SWAP_SELECT 0x139634u   /* site .text 0x6678: request 9/10 selector */

/* ---- constants ---- */
#define K_REQ_NAKED (-1)          /* site .text 0x221e8 */
#define K_REQ_RANDOM (-2)         /* site .text 0x221e4 */
#define K_REQ_TATTOO (-5)         /* site .text 0x221ec */
#define K_REQ_UNDO 0x14           /* site .text 0x9a008 (engine), 0x21f50 (0x6055d) */
#define K_REQ_SLOT21 0x15         /* site .text 0x5f653 */
#define K_MAX_ITEMS 0x40          /* site .text 0x5f490 */
#define K_DEFAULT_ITEM 0x44e21c90u /* site .text 0x5f89c: drawable used when the value is 0 */
#define K_SENTINEL 0xf0f10201u    /* site .text 0x5fb21 */
#define K_SENTINEL_MASK 0xf0f10000u /* site .text 0x5f87f */
#define K_FALLBACK_HASH 0x917311a8u /* site .text 0x5f712 */
#define K_TATTOO_TYPE 7           /* site .text 0x5f4a4: item +0x12 */
#define K_SLOTS_MAX 0x15          /* 21 preset slots */

/* ---- row bookkeeping ---- */
static const int32_t kReq[OE_ROW_COUNT] = {
	OE_REQ_NONE, OE_REQ_NONE, K_REQ_NAKED, K_REQ_RANDOM, K_REQ_TATTOO, K_REQ_UNDO,
	K_REQ_RANDOM, K_REQ_TATTOO, OE_REQ_NONE, OE_REQ_NONE, OE_REQ_NONE};
static const uint8_t kBlock[OE_ROW_COUNT] = {
	OE_BLOCK_SNAPSHOT_ENGINE, OE_BLOCK_WARDROBE_ENGINE, OE_BLOCK_WARDROBE_ENGINE, OE_BLOCK_WARDROBE_ENGINE,
	OE_BLOCK_WARDROBE_ENGINE, OE_BLOCK_SNAPSHOT_ENGINE, OE_BLOCK_WARDROBE_ENGINE, OE_BLOCK_WARDROBE_ENGINE,
	OE_BLOCK_INFO_RESOLVER, OE_BLOCK_INFO_RESOLVER, OE_BLOCK_INFO_RESOLVER};

int32_t oe_row_request(int row) { return (row >= 0 && row < OE_ROW_COUNT) ? kReq[row] : OE_REQ_NONE; }
int oe_row_blocker(int row) { return (row >= 0 && row < OE_ROW_COUNT) ? kBlock[row] : OE_BLOCK_WARDROBE_ENGINE; }
int oe_row_run(int row) { return oe_row_blocker(row); }

/* ---- natives ---- */
int oe_item_apply(uint32_t id, uint32_t item_a, uint32_t item_b)
{
	uint64_t a[2] = {id, ((uint64_t)item_b << 32) | item_a}, out[4] = {0, 0, 0, 0};
	fx_native(H_ITEM_APPLY, a, 2, out);
	return (int)(out[0] & 1);
}

int oe_item_remove(uint32_t id, uint32_t value)
{
	uint64_t a[2] = {id, value}, out[4] = {0, 0, 0, 0};
	fx_native(H_ITEM_REMOVE, a, 2, out);
	return (int)(out[0] & 1);
}

int oe_snapshot_sync(uint64_t lane0, uint32_t lane1)
{
	uint64_t a[2] = {lane0, lane1}, out[4] = {0, 0, 0, 0};
	fx_native(H_SNAP_SYNC, a, 2, out);
	return (int)(out[0] & 1);
}

void oe_snapshot_release(uint32_t id)
{
	uint64_t a[1] = {id}, out[4] = {0, 0, 0, 0};
	fx_native(H_SNAP_RELEASE, a, 1, out);
}

void oe_request_model(uint64_t hash)
{
	uint64_t a[2] = {hash, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_REQUEST_MODEL, a, 2, out);
}

void oe_model_done(uint64_t arg)
{
	uint64_t a[1] = {arg}, out[4] = {0, 0, 0, 0};
	fx_native(H_MODEL_DONE, a, 1, out);
}

int oe_swap_active(uint64_t handle_lane0)
{
	uint64_t a[2] = {handle_lane0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_SWAP_ACTIVE, a, 2, out);
	return (int)(out[0] & 1);
}

/* ---- 0x61017 ---- */
_Static_assert(sizeof(OeWalkVoiceRec) == 0xa8, "record stride 0xa8");
_Static_assert(offsetof(OeWalkVoiceRec, off) == 4 && offsetof(OeWalkVoiceRec, type) == 0x14 &&
               offsetof(OeWalkVoiceRec, val) == 0x28, "record layout");

int oe_walkvoice_copy(const OeWalkVoiceRec* table, int idx, int keep, uintptr_t info)
{
	const OeWalkVoiceRec* r = table + idx;
	const uint64_t* src = r->val[keep == 0]; /* 0x61048: edx = (esi == 0) << 6 -> +0x68 when the flag is clear */
	int written = 0;
	for (int i = 0; i < r->count && i < 8; i++) {
		uintptr_t at = info + r->off[i];
		if (r->type[i] == 4) {
			if (fx_read32(at) != (uint32_t)src[i]) { fx_write32(at, (uint32_t)src[i]); written++; }
		} else if (r->type[i] == 8) {
			if (fx_read64(at) != src[i]) {
				fx_write32(at, (uint32_t)src[i]); fx_write32(at + 4, (uint32_t)(src[i] >> 32)); written++;
			}
		}
	}
	return written;
}
