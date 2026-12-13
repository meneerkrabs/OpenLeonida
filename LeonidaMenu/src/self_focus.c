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
 *   0xa0cc   obj = game 0xb0cc70 (v0.6 image 0xaccc70, called DIRECTLY with the
 *            C ABI, not through the dispatcher) with rdi = &{ped}; 0 on failure.
 *   0xa0fe   id  = *(uint32_t*)(obj + 0x9c)
 *   0xa104   list = game 0x9c56f0 (v0.6 image 0x9856f0, direct C ABI) (id)
 *   0xa11a   for i in 0..1: c = *(void**)(list + 0x70 + i*8); skip when c is 0
 *            or *(int32_t*)(c + 0x78) != 2 or *(float*)(c + 0x54) <= 0;
 *            the first hit gives idx = i and meterMax = *(float*)(c + 0x50)
 *            (0x9fbe..0xa146, the found path jumps in at 0xa660). No hit:
 *            idx = -1, meterMax = 0.0f (0xa0e8..0xa0ef, 0xa50e).
 *   0xa535   first tick with the toggle on (idx >= 0, flag bit 0 clear):
 *            savedVal = float bits of meter read; savedIdx = idx; flag = 1.
 *   0xa599   while the toggle is on and idx >= 0: read the meter
 *            (0x7087590 {ped, idx} 3 slots); when meterMax - 0.01f > meter,
 *            write the meter full-open: 0x7087cb0 {ped, idx, meterMax / 0.0f}
 *            4 slots. The division is the v0.6 one (0xa5ca divides by the
 *            zeroed 0x60(%rsp) slot): meterMax > 0, so the value is +inf.
 *   0xa5f2   toggle off with the flag set: when idx still equals savedIdx,
 *            write back (saved < 0 ? saved / 0.0f : 1.0f) via 0x7087cb0
 *            (0xa60f..0xa64f: the blend of the saved value against 1.0f);
 *            the flag clears either way (0xa654).
 *
 * The natives and the two direct game calls are proven by the instruction
 * operands; nothing below is guessed. The row keeps "needs only a console run"
 * until the console confirms the meter read/write pair live (the component
 * glue is game-struct access, the one part a disassembly cannot prove safe).
 *
 * Focus on any model is deliberately not implemented here: see self_focus.h.
 * Its proven constants are pinned below (OL_FOCUS_ANY_*) so a later wiring
 * cannot drift from the disassembly.
 */
#include "self_focus.h"
#include "fx.h"
#include "self_menu.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_FOCUS_GET 0x7087590u /* v0.6 0xa559/0xa599: {ped, componentIdx} 3 slots -> float meter */
#define H_FOCUS_SET 0x7087cb0u /* v0.6 0xa5e8/0xa64f: {ped, componentIdx, value} 4 slots */

/* ---- direct game functions (C ABI, not the native dispatcher; fx_call) ---- */
#define F_METER_OBJ 0xb0cc70u  /* v0.6 image 0xaccc70 @ 0xa0e6: ({ped}) -> meter object */
#define F_METER_COMP 0x9c56f0u /* v0.6 image 0x9856f0 @ 0xa104: (uint32_t id) -> component list */

/* ---- Focus on any model: proven constants, not wired yet (self_focus.h) ---- */
#define OL_FOCUS_ANY_APPLY 0x70826a0u  /* v0.6 0x9c69: {selector.xy, index, 1} 4 slots */
#define OL_FOCUS_ANY_TYPES 0x70b7d150u /* v0.6 0x9ee5: {ped, list[i] + 0x78, i} 4 slots, i = 0, 1 */
#define OL_FOCUS_ANY_OBJ_ID 0x9c       /* 0x9bc8/0xa0fe: object -> uint32 id for F_METER_COMP */
#define OL_FOCUS_ANY_LIST 0x70         /* 0xa124/0x9c22: component list array of 2 pointers */
#define OL_FOCUS_ANY_KIND 0x78         /* 0xa12e: component kind, must be 2 (focus meter) */
#define OL_FOCUS_ANY_MAX 0x50          /* 0xa660: the meter maximum of the component */
#define OL_FOCUS_ANY_GATE 0x54         /* 0xa134: the component gate, must be > 0 */

/* ---- v0.6 constants (menu rodata) ---- */
#define K_METER_EPS 0.01f /* 0xd36b0: the meter counts as full at max - 0.01f */
#define K_METER_FULL 1.0f /* 0xd3650: the undo value when the saved meter was >= 0 */

/* v0.6 state: 0x14ea0c flag byte, 0x14ea10 saved component index, 0x14ea14 saved
 * meter value as float bits. */
static uint8_t s_flag;
static int32_t s_savedIdx;
static uint32_t s_savedVal;

static float slot_float(uint64_t slot)
{
	union { uint32_t u; float f; } v = {(uint32_t)slot};
	return v.f;
}

void self_focus_tick(void)
{
	FxEntity ped;
	if (!fx_player(&ped)) return;
	if (!g_selfInfFocus && !(s_flag & 1)) return; /* 0x9fbe/0x9fcb */

	/* 0xa0cc..0xa146: the component walk. */
	FxEntity pedCopy = ped;
	uint64_t obj = fx_call(F_METER_OBJ, (uint64_t[]){(uint64_t)(uintptr_t)&pedCopy}, 1);
	int32_t idx = -1;
	float meterMax = 0.0f;
	if (obj) {
		uint32_t id = fx_read32(obj + OL_FOCUS_ANY_OBJ_ID);
		uint64_t list = fx_call(F_METER_COMP, (uint64_t[]){id}, 1);
		if (list) {
			for (int32_t i = 0; i < 2; ++i) {
				uint64_t c = fx_read64(list + OL_FOCUS_ANY_LIST + (uint64_t)i * 8u);
				if (!c) continue;                                     /* 0xa129 */
				if ((int32_t)fx_read32(c + OL_FOCUS_ANY_KIND) != 2) continue; /* 0xa12e */
				if (!(slot_float(fx_read32(c + OL_FOCUS_ANY_GATE)) > 0.0f)) continue; /* 0xa134 */
				idx = i;                                              /* 0xa665 */
				meterMax = slot_float(fx_read32(c + OL_FOCUS_ANY_MAX)); /* 0xa660 */
				break;
			}
		}
	}

	uint64_t read[3] = {ped.slot[0], ped.slot[1], (uint64_t)(int64_t)idx};
	uint64_t out[4] = {0, 0, 0, 0};

	/* 0xa535..0xa57c: remember the meter as we found it, once. */
	if (g_selfInfFocus && idx >= 0 && !(s_flag & 1)) {
		fx_native(H_FOCUS_GET, read, 3, out);
		s_savedVal = (uint32_t)out[0]; /* 0xa56e */
		s_savedIdx = idx;              /* 0xa576 */
		s_flag = 1;                    /* 0xa57c */
	}

	/* 0xa583..0xa5ed: keep the meter above max - 0.01f while the row is on. */
	if (idx >= 0 && g_selfInfFocus) {
		fx_native(H_FOCUS_GET, read, 3, out);
		float meter = slot_float(out[0]);
		if (meterMax - K_METER_EPS > meter) { /* 0xa5b8..0xa5c4 */
			float value = meterMax / 0.0f;    /* 0xa5ca: / the zeroed slot -> +inf */
			uint64_t write[4] = {ped.slot[0], ped.slot[1], (uint64_t)(int64_t)idx, fx_float(value)};
			fx_native(H_FOCUS_SET, write, 4, 0);
		}
		return; /* 0xa5ed */
	}

	/* 0xa5f2..0xa65b: the toggle went off, undo exactly what we changed. */
	if (!g_selfInfFocus && (s_flag & 1)) {
		if (idx == s_savedIdx) { /* 0xa607 */
			float saved = slot_float(s_savedVal);
			float value = (saved < 0.0f) ? (saved / 0.0f) : K_METER_FULL; /* 0xa625..0xa637 */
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
