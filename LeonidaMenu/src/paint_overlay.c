/* Paint undo list + Overlay Menu lines, see paint_overlay.h.
 *
 * EVIDENCE (leonida06-menu.elf):
 *  .text 0x6d572  find: if handle != 0x156ce8 -> store handle, count = 0; then scan ids at +0x10 (count entries).
 *  .text 0x6d40c  push(list, id, prev): find; when < 0 and count < 0x18 -> ids[count] = id, prev[count] = value (+0x70), count++.
 *  .text 0x14141  replace: cur == want -> skip; arg <= 0x6e -> push(handle, category hash, cur); cur != 0 ->
 *                 native 0x6da0790 (3 slots {veh, cur}); native 0x6d93a60 (3 slots {veh, want}).
 *  .text 0x50788  words 0x184fa0 FPS, 0x184fa8 CPU, 0x184fac GPU, 0x184fb0 Fan counted by cmp $1 / sbb.
 *  .text 0x51e3c  frame time word 0x184fa4; text "  " + t/10 + '.' + t%10 + " " + "ms" (.rodata 0xe3913, 0xd722b, 0xe1931).
 *  .text 0x51e1c  colour: 0x5ce07a; fps < 0x1c 0xffc83c; signed fps < 0x14 0xff4b4b. */
#include "paint_overlay.h"
#include "bullets_paint.h"

#define H_ITEM_REMOVE 0x71a0790u /* v0.6 0x14182: 0x6da0790, 3 slots */
#define H_ITEM_ADD 0x7193a60u    /* v0.6 0x141a3: 0x6d93a60, 3 slots */

int po_undo_find(PoUndo *u, const uint64_t h[2], uint32_t cat)
{
	if (u->handle[0] != h[0] || u->handle[1] != h[1]) { u->handle[0] = h[0]; u->handle[1] = h[1]; u->count = 0; }
	for (int i = 0; i < u->count; i++) if ((uint32_t)u->cat[i] == cat) return i;
	return -1;
}

int po_undo_push(PoUndo *u, const uint64_t h[2], uint32_t cat, uint32_t prev)
{
	const int idx = po_undo_find(u, h, cat);
	if (idx < 0 && u->count < PO_UNDO_MAX) {
		u->cat[u->count] = (int32_t)cat; u->prev[u->count] = (int32_t)prev; u->count++;
		return 1;
	}
	return 0;
}

int po_paint_replace(PoUndo *u, FxEntity veh, int arg, uint32_t want)
{
	const BpCat *c = bp_paint_cat(arg);
	if (!c || !fx_valid(veh)) return -1;
	const uint64_t eh[2] = {veh.slot[0], veh.slot[1]};
	const uint64_t ea[1] = {(uint64_t)(uintptr_t)&veh};
	const uint64_t o = fx_call(0xaccc70u, ea, 1); /* FUN_0015bae8 takes the handle by pointer */
	if (!o) return -1;
	const uint64_t id[1] = {fx_read32((uintptr_t)o + 0x9c)};
	const uintptr_t data = (uintptr_t)fx_call(0xa9cb50u, id, 1);
	if (!data) return -1;
	const uint32_t cur = bp_paint_token(data, c->hash);
	if (cur == want) return 0;
	if (arg <= 0x6e) po_undo_push(u, eh, c->hash, cur);
	int n = 0;
	if (cur) { const uint64_t r[3] = {veh.slot[0], veh.slot[1], cur}; fx_native(H_ITEM_REMOVE, r, 3, 0); n++; }
	const uint64_t a[3] = {veh.slot[0], veh.slot[1], want};
	fx_native(H_ITEM_ADD, a, 3, 0); n++;
	return n;
}

const PoOvl g_poOvl[PO_OVL_ROWS] = {
	{"FPS", 0x184fa0, 0x50788, "text sink + independent render counter/clock (so_fps_step is the arithmetic)"},
	{"Frame time (ms)", 0x184fa4, 0x51e3c, "text sink + render counter; po_frame_text is the line"},
	{"CPU temperature", 0x184fa8, 0x50797, "no sensor read found in v0.6; only the line counter reads the word"},
	{"GPU temperature", 0x184fac, 0x507a4, "no sensor read found in v0.6; only the line counter reads the word"},
	{"Fan speed", 0x184fb0, 0x507b1, "no sensor read found in v0.6; only the line counter reads the word"},
};

int po_ovl_active(uint32_t fps, uint32_t cpu, uint32_t gpu, uint32_t fan)
{
	return (fps != 0) + (cpu != 0) + (gpu != 0) + (fan != 0);
}

uint32_t po_ovl_colour(uint32_t fps)
{
	uint32_t c = 0x5ce07a;
	if (fps < 0x1c) c = 0xffc83c;
	if ((int32_t)fps < 0x14) c = 0xff4b4b;
	return c;
}

static char *put_u(char *p, uint32_t v)
{
	char t[12]; int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
	while (n) *p++ = t[--n];
	return p;
}

int po_frame_text(char *buf, uint32_t on, uint32_t tenths)
{
	char *p = buf;
	if (!on) { buf[0] = 0; return 0; }
	*p++ = ' '; *p++ = ' ';
	p = put_u(p, tenths / 10); *p++ = '.'; p = put_u(p, tenths % 10);
	*p++ = ' '; *p++ = 'm'; *p++ = 's'; *p = 0;
	return (int)(p - buf);
}

const char *po_blocker(int row)
{
	if (row >= 0 && row < PO_OVL_ROWS) return g_poOvl[row].blocker;
	return row >= 5 && row < 9 ? "page-41 list/select UI (pad.c, scan.c) not ported" : "";
}
