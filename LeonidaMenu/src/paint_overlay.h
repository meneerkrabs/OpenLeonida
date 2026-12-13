#ifndef LEONIDA_PAINT_OVERLAY_H
#define LEONIDA_PAINT_OVERLAY_H
/* Paint (4 rows, page 41) undo list and Overlay Menu (5 rows) text/line logic, transcribed from the v0.6
 * menu-ELF (.text 0x6d40c, 0x6d572, 0x14141..0x141a8, 0x50788..0x507ce, 0x50eef..0x50f5e, 0x51e1c..0x51e7d).
 * NOT WIRED; own file set, uses bullets_paint.h read-only. Not ported: the page-41 list UI and the
 * overlay text sink / sensor source (see po_blocker()). */
#include <stdint.h>
#include "fx.h"

#define PO_UNDO_MAX 0x18 /* .text 0x6d428 cmpl $0x18 */
typedef struct PoUndo { /* v0.6 .bss 0x156ce8..0x156dbc */
	uint64_t handle[2]; /* 0x156ce8 vehicle handle the list belongs to */
	int32_t cat[PO_UNDO_MAX];  /* 0x156cf8 category hash */
	int32_t prev[PO_UNDO_MAX]; /* 0x156d58 token installed before the replace */
	int32_t count;      /* 0x156db8 */
} PoUndo;
int po_undo_find(PoUndo *u, const uint64_t handle[2], uint32_t cat); /* FUN_0016d572: index or -1; a new handle clears the list */
int po_undo_push(PoUndo *u, const uint64_t handle[2], uint32_t cat, uint32_t prev); /* FUN_0016d40c: 1 = stored */
/* .text 0x14141..0x141a8: no-op when cur == want; records cur for arg <= 0x6e; remove (when cur) + add.
 * Returns natives issued, -1 for an unknown arg or no vehicle data. */
int po_paint_replace(PoUndo *u, FxEntity veh, int arg, uint32_t want);

/* Overlay Menu */
#define PO_OVL_ROWS 5
typedef struct PoOvl { const char *row; uint32_t word; uint32_t site; const char *blocker; } PoOvl;
extern const PoOvl g_poOvl[PO_OVL_ROWS];
int po_ovl_active(uint32_t fps, uint32_t cpu, uint32_t gpu, uint32_t fan); /* .text 0x50788..0x507d6: how many of the 4 words are set */
uint32_t po_ovl_colour(uint32_t fps);                                      /* .text 0x51e1c..0x51e38 */
/* .text 0x51e3c..0x51ea6: "  <t/10>.<t%10> ms" into buf (>= 24 bytes); 0 chars when the frame-time word is off. */
int po_frame_text(char *buf, uint32_t on, uint32_t tenths);
const char *po_blocker(int row);
#endif
