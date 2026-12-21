/* Health & body > Infinite focus, game side. See self_focus.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF disassembly (leonida06-menu.elf,
 * the focus block 0x9fbe..0xa654 of the giant self tick). The toggle gate at
 * 0x9fbe/0x9fcb reads the row state (v0.6 0x14ea18 = g_selfInfFocus, flag byte
 * v0.6 0x14ea0c). The saved component index and meter value live in v0.6
 * 0x14ea10 / 0x14ea14; the constants -0.01f (0xd36b0) and 1.0f (0xd3650) are
 * the rodata the block loads.
 *
 * Per tick, in v0.6 order:
 *   gate     run when the toggle is on OR the flag byte has bit 0 set (0x9fbe,
 *            0x9fcb): the flag keeps the undo path alive for one tick after off.
 *   0xa0cc   obj = game 0xaccc70 (called DIRECTLY with the
 *            C ABI, not through the dispatcher) with rdi = &{ped}; 0 on failure.
 *   0xa0fe   id  = *(uint32_t*)(obj + 0x9c)
 *   0xa104   list = game 0x9856f0 (direct C ABI) (id)
 *   0xa11a   for i in 0..1: c = *(void**)(list + 0x70 + i*8); skip when c is 0
 *            or *(int32_t*)(c + 0x78) != 2 or *(float*)(c + 0x54) <= 0;
 *            the first hit gives idx = i and meterMax = *(float*)(c + 0x50)
 *            (0x9fbe..0xa146, the found path jumps in at 0xa660). No hit:
 *            idx = -1, meterMax = 0.0f (0xa0e8..0xa0ef, 0xa50e).
 *   0xa535   first tick with the toggle on (idx >= 0, flag bit 0 clear):
 *            savedVal = float bits of meter read; savedIdx = idx; flag = 1.
 *   0xa599   while the toggle is on and idx >= 0: read the meter
 *            (0x7087590 {ped, idx} 3 slots); when meterMax - 0.01f > meter,
 *            write meterMax / capacity (0xa5ca). The success edge 0xa66d
 *            jumps over 0xa50e: xmm1 still holds +0x54 at the store to
 *            rsp+0x60 (0xa51e). Only the no-component path stores zero.
 *   0xa5f2   on release, write saved / capacity if saved < capacity, else
 *            1.0f (0xa617..0xa64f). Clear the flag even if the index changed.
 *
 * Focus on any model is deliberately not implemented here: see self_focus.h.
 * Its proven constants are pinned below (OL_FOCUS_ANY_*) so a later wiring
 * cannot drift from the disassembly.
 */
#include "self_focus.h"
#include "fx.h"
#include "self_menu.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_FOCUS_GET 0x7087590u /* v0.6 0xa564/0xa5a4: {ped, componentIdx} 3 slots -> float meter */
#define H_FOCUS_SET 0x7087cb0u /* v0.6 0xa5e3/0xa64a: {ped, componentIdx, value} 4 slots */

/* ---- direct game functions (C ABI, not the native dispatcher; fx_call) ---- */
#define F_METER_OBJ 0xaccc70u  /* v0.6 .text 0xa0dd, direct: ({ped}) -> meter object */
#define F_METER_COMP 0x9856f0u /* v0.6 .text 0xa104, direct: (uint32_t id) -> component list */

/* ---- Focus on any model: proven constants, not wired yet (self_focus.h) ---- */
#define OL_FOCUS_ANY_APPLY 0x70826a0u  /* v0.6 0x9c3f: {selector.xy, index, 1} 4 slots */
#define OL_FOCUS_ANY_TYPES 0x707d150u  /* v0.6 0x9ec1: {ped, list[i] + 0x78, i} 4 slots, i = 0, 1 */
#define OL_FOCUS_ANY_OBJ_ID 0x9c       /* 0x9bc8/0xa0fe: object -> uint32 id for F_METER_COMP */
#define OL_FOCUS_ANY_LIST 0x70         /* 0xa124/0x9c22: component list array of 2 pointers */
#define OL_FOCUS_ANY_KIND 0x78         /* 0xa12e: component kind, must be 2 (focus meter) */
#define OL_FOCUS_ANY_MAX 0x50          /* 0xa660: the meter maximum of the component */
#define OL_FOCUS_ANY_GATE 0x54         /* 0xa134: the component gate, must be > 0 */

/* ---- v0.6 constants (menu rodata) ---- */
#define K_METER_EPS 0.01f /* 0xd36b0: the meter counts as full at max - 0.01f */
#define K_METER_FULL 1.0f /* 0xd3650: undo when the saved meter was >= capacity */

/* v0.6 state: 0x14ea0c flag byte, 0x14ea10 saved component index, 0x14ea14 saved
 * meter value as float bits. */
static uint8_t s_flag;
static int32_t s_savedIdx;
static uint32_t s_savedVal;
static FxEntity s_owner;
static uint64_t s_component;

static float slot_float(uint64_t slot)
{
	union { uint32_t u; float f; } v = {(uint32_t)slot};
	return v.f;
}

void self_focus_tick(void)
{
	FxEntity ped;
	if (!g_selfInfFocus && !(s_flag & 1)) return; /* 0x9fbe/0x9fcb */
	if (!fx_player(&ped)) {
		s_flag = 0;
		return;
	}

	/* 0xa0cc..0xa146: the component walk. */
	_Alignas(16) FxEntity pedCopy = ped;
	uint64_t obj = fx_call(F_METER_OBJ, (uint64_t[]){(uint64_t)(uintptr_t)&pedCopy}, 1);
	int32_t idx = -1;
	uint64_t component = 0;
	float meterMax = 0.0f, capacity = 0.0f;
	if (obj) {
		uint32_t id = fx_read32(obj + OL_FOCUS_ANY_OBJ_ID);
		uint64_t list = fx_call(F_METER_COMP, (uint64_t[]){id}, 1);
		if (list) {
			for (int32_t i = 0; i < 2; ++i) {
				uint64_t c = fx_read64(list + OL_FOCUS_ANY_LIST + (uint64_t)i * 8u);
				if (!c) continue;                                     /* 0xa129 */
				if ((int32_t)fx_read32(c + OL_FOCUS_ANY_KIND) != 2) continue; /* 0xa12e */
				capacity = slot_float(fx_read32(c + OL_FOCUS_ANY_GATE)); /* 0xa134 */
				if (!(capacity > 0.0f)) continue;
				idx = i; /* 0xa665 */
				component = c;
				meterMax = slot_float(fx_read32(c + OL_FOCUS_ANY_MAX)); /* 0xa660 */
				break;
			}
		}
	}

	/* Port guard: a component index is not an owner. Never restore the old
	 * snapshot into a replacement ped or a reused slot. */
	if (idx != s_savedIdx || component != s_component ||
	    ped.slot[0] != s_owner.slot[0] || ped.slot[1] != s_owner.slot[1]) s_flag = 0;
	if (idx < 0) return;

	uint64_t read[3] = {ped.slot[0], ped.slot[1], (uint64_t)(int64_t)idx};
	uint64_t out[4] = {0, 0, 0, 0};

	/* 0xa535..0xa57c: remember the meter as we found it, once. */
	if (g_selfInfFocus && !(s_flag & 1)) {
		s_owner = ped;
		s_component = component;
		fx_native(H_FOCUS_GET, read, 3, out);
		s_savedVal = (uint32_t)out[0]; /* 0xa56e */
		s_savedIdx = idx;              /* 0xa576 */
		s_flag = 1;                    /* 0xa57c */
	}

	/* 0xa583..0xa5ed: keep the meter above max - 0.01f while the row is on. */
	if (g_selfInfFocus) {
		fx_native(H_FOCUS_GET, read, 3, out);
		float meter = slot_float(out[0]);
		if (meterMax - K_METER_EPS > meter) { /* 0xa5b8..0xa5c4 */
			float value = meterMax / capacity; /* 0xa5ca */
			uint64_t write[4] = {ped.slot[0], ped.slot[1], (uint64_t)(int64_t)idx, fx_float(value)};
			fx_native(H_FOCUS_SET, write, 4, 0);
		}
		return; /* 0xa5ed */
	}

	/* 0xa5f2..0xa65b: the toggle went off, undo exactly what we changed. */
	if (!g_selfInfFocus && (s_flag & 1)) {
		if (idx == s_savedIdx) { /* 0xa607 */
			float saved = slot_float(s_savedVal);
			float value = (saved < capacity) ? (saved / capacity) : K_METER_FULL; /* 0xa625..0xa637 */
			uint64_t write[4] = {ped.slot[0], ped.slot[1], (uint64_t)(int64_t)idx, fx_float(value)};
			fx_native(H_FOCUS_SET, write, 4, 0);
		}
		s_flag = 0; /* 0xa654 */
	}
}

#ifdef SELF_FOCUS_TEST
void self_focus_reset(void)
{
	s_flag = 0;
	s_savedIdx = 0;
	s_savedVal = 0;
}
#endif
