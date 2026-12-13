#ifndef LEONIDA_PATCHES_EXTRA2_H
#define LEONIDA_PATCHES_EXTRA2_H
#include <stdint.h>

/* The 11 VI-Patches rows that stay blocked after patches_extra.c, ported from the v0.6 menu
   ELF and the v0.6 loader site tables (notes/v06-loader-vipatch-sites.txt) as pure data plus
   an inert gate.  Nothing here touches the game, the console or the loader block.
   Row index = kPatches[] index (same enum as patches_extra.h). */

typedef struct Px2Site { uint32_t addr; /* eboot runtime address */ uint32_t len; } Px2Site;

typedef struct Px2Row {
	int8_t   row;              /* kPatches index */
	const char* label;
	uint32_t slot;             /* menu-ELF address of the row's int32 state (record +16) */
	uint32_t slot_b;           /* second slot for rows with one (0 = none) */
	int8_t   bit0;             /* first boot-mask bit for value 1 (-1: see patches_extra_bit) */
	uint8_t  nvalues;          /* non-zero choice values (1 = plain toggle) */
	uint8_t  loader_consumes;  /* 1: the loader must still consume the bit / install the hooks */
	uint8_t  nsets;            /* number of site tables used by this row */
	const char* blocker;       /* named blocker; the row stays inert while loader_consumes */
} Px2Row;

#define PX2_ROWS 11
extern const Px2Row kPx2Rows[PX2_ROWS];

/* Site table of loader patch `set` for a row (set = value-1 for choice rows; weather: 0 fix,
   1 classic; Lucia: 0 mandy, 1 vicky). Returns the count, 0 for an unknown row/set. */
uint32_t px2_sites(int row, uint32_t set, const Px2Site** out);

/* Boot-mask bit for a row/value (delegates to the same encoding as patches_extra_bit). */
int32_t px2_bit(int row, int32_t value);
/* Mask bits a row may occupy (all values), e.g. Resolution = bits 14|15. */
uint32_t px2_bits_mask(int row);
/* Row descriptor, or 0 when the row is not one of the 11. */
const Px2Row* px2_row(int row);
/* 1 while the loader still has to consume the row's bit(s); the row must stay inert. */
int px2_loader_pending(int row);
/* Inert gate: 0 = nothing blocks (never the case for these rows), else the named blocker. */
const char* px2_blocker(int row);
#endif
