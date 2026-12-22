#ifndef LEONIDA_PATCHES_MENU_H
#define LEONIDA_PATCHES_MENU_H

#include "types.h"

/* Misc > VI-Patches Menu (v0.6 p192), Overlay Menu (v0.6 p227) and Mission Replay (v0.6 p215)
   in their v0.6 row order, types, actions, arguments and labels.  The rows live in
   tables/menu_patches.c; this module is the page registry the shared menu code asks for counts,
   rows, titles and actions (the same shape as self_menu.h).  Page ids are the block 104..107
   assigned to this area; like the Self pages they must be answered before kPages[page] is
   touched (items.c get_item, pad.c page_items, gfx_tick.c tick_title).
 *
 * v0.6 p215 "Mission Replay" has no static rows: FUN_001a55be returns 10 for page 0xd7 and the
   per-page row function FUN_001a09f705 (cases at 0xa0737..0xa1056) builds them.  They are
   recovered here as static rows.  Its first six rows open v0.6 p216 (the mission list of a
   chapter), which v0.6 fills at run time from a table of 111 hash-only entries (0xf9380, 0x18
   bytes each, no labels): that page is OL_PATCHES_MISSION_LIST_PAGE here, a read-only list
   of records with cache-backed titles and static locks, not live save status. */
#define OL_PATCHES_PAGE 104             /* v0.6 p192 VI-Patches Menu */
#define OL_PATCHES_OVERLAY_PAGE 105     /* v0.6 p227 Overlay Menu */
#define OL_PATCHES_MISSION_PAGE 106     /* v0.6 p215 Mission Replay */
#define OL_PATCHES_MISSION_LIST_PAGE 107 /* v0.6 p216 chapter list (dynamic in v0.6) */

/* v0.6 action ids used on these pages. */
#define PATCHES_ACTION_RESTORE 72 /* Mission Replay row 8: Restore (arg 2) */

typedef struct PatchesPageRow {
	uint8_t page;
	uint8_t count;
	const char* title;
	const MenuItem* items;
} PatchesPageRow;

extern const PatchesPageRow kPatchesPages[4];
extern const MenuItem kPatches[18], kPatchesOverlay[6], kPatchesMission[10];

int patches_menu_select_chapter(int32_t parent, int32_t chapter);
int patches_menu_page(int32_t page);
int32_t patches_menu_count(int32_t page);
int patches_menu_item(int32_t page, int32_t row, MenuItem* item, char* label);
const char* patches_menu_title(int32_t page);
extern uint32_t g_patchesReplayRequest; /* Restore requested; no save operation is implemented. */
/* Records Restore (action 72, arg 2) on p106; always returns false because it is not performed. */
bool patches_menu_action(int32_t page, uint8_t action, int32_t arg);
/* Called once per script tick: mirrors the VI-Patches rows into the v0.6 loader mask and runs
   the live code patches (patches_effects_tick). */
void patches_menu_tick(void);

/* The v0.6 persistence format of the VI-Patches rows: a 32-bit mask.  The v0.6 menu decodes it
   once from the loader block at 0x9200000810 +0x3c (0x4728d..0x473c5, when +0x2c is non-zero)
   and re-encodes it from the row globals every frame into +0x30 (0x47703..0x47871); the loader
   (helper_poll -> cf_set, g_vpSaved, /data/leonida/config/vipatch.cfg) applies and stores it.
   Bit per v0.6 patch index (loader table CF, 0x461200):
     0 no depth of field   1 no vignette      2 no dark edges    3 no lens flare
     4 no bloom            5 no motion blur   6 close game fix    7 uncensored
     8 freecam             9 Lucia->Mandy    10 Lucia->Vicky     11 weather fix
    12 weather fix classic 13 40 fps         14 1080p            15 720p
    16 PS5 preset with TAA 17 PS5 preset with PSSR             18 ultrawide 21:9  19 ultrawide 32:9
    20 skip intro logos   21 no clothing      24 first person     22..23 FPS row value (see below)
   `ctl24` is the loader word at block +0x24: with bit 1 set the 40 fps bit is written for
   FPS == 1 and the FPS value goes to bits 22..23; without it bit 13 stays clear and bits 22..23
   keep `fps_saved` (v0.6 reads them back from 0x18a1ac).  Bit 31 (0x18a1a8) depends on two
   v0.6 globals whose meaning is unknown and is never set here. */
uint32_t patches_menu_mask(uint32_t ctl24, uint32_t fps_saved);
void patches_menu_set_from_mask(uint32_t mask);
/* The v0.6 mask bits that this port cannot apply itself (rows that need the loader). */
#define PATCHES_MASK_LOADER_BITS \
	(UINT32_C(1) << 4 | UINT32_C(1) << 6 | UINT32_C(1) << 8 | UINT32_C(3) << 9 | UINT32_C(3) << 11 | \
	 UINT32_C(0xff) << 14 | UINT32_C(1) << 24)
extern uint32_t g_patchesMask; /* published every tick: patches_menu_mask(2, FPS value) */

/* Row globals (tables/menu_patches.c writes these through MenuItem.value).  No vignette, No
   dark edges, No depth of field and No lens flare share g_visVignette / g_visDarkEdges /
   g_visDof / g_visLensFlare with Misc > Post Effects (visual.c), as in v0.6 where both pages
   drive the same loader bit. */
extern int32_t g_patchesFps;           /* 0 Game, 1 40 FPS, 2 60 FPS, 3 Unlock FPS */
extern int32_t g_patchesResolution;    /* 0 Game, 1 1080p, 2 720p */
extern int32_t g_patchesProPreset;     /* 0 Game, 1 TAA, 2 PSSR */
extern int32_t g_patchesUltrawide;     /* 0 Off, 1 21:9, 2 32:9 */
extern int32_t g_patchesSkipLogos;
extern int32_t g_patchesWeatherFix;    /* 0 Weather fix, 1 Weather fix Classic, 2 Off */
extern int32_t g_patchesNoBloom;
extern int32_t g_patchesNoMotionBlur;
extern int32_t g_patchesFirstPerson;
extern int32_t g_patchesFreecam;
extern int32_t g_patchesLucia;         /* 0 Off, 1 Mandy, 2 Vicky */
extern int32_t g_patchesNoClothing;
extern int32_t g_patchesUncensored;
extern int32_t g_patchesCloseGameFix;
extern int32_t g_patchesOverlayFps, g_patchesOverlayFrameTime, g_patchesOverlayCpu, g_patchesOverlayGpu, g_patchesOverlayFan;
extern int32_t g_patchesOverlayUnit;   /* 0 Celsius, 1 Fahrenheit */

/* Row state the effects module reads: value slot and wanted state of a PATCH_* kind. */
int32_t* patches_menu_value(int kind);
int32_t patches_menu_want(int kind);

#endif
