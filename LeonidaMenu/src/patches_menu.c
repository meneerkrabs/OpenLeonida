/* VI-Patches Menu, Overlay Menu and Mission Replay pages (v0.6 p192, p227, p215).
 *
 * The rows live in tables/menu_patches.c; this file is the lookup the shared menu code uses
 * for these pages (page_items, get_item, tick_title) and the single place where their state
 * is turned into something the game side can use:
 *
 *  - No vignette / No dark edges / No depth of field / No lens flare share the globals of
 *    Misc > Post Effects; visual_tick() (visual.c) applies them.
 *  - No motion blur / Uncensored / FPS = 40 FPS are live code patches (patches_effects.c,
 *    sites in patches_sites.h).
 *  - No clothing is a startup request, not the live strip/restore command in noclothing.c.
 *    The old command and its Down + R3 hotkey stay independent.
 * - Other selections remain requests; where supported v0.6 applies them in its loader or
 *   game tick. This port packs VI-Patches settings into the v0.6 mask so a loader can persist
 *   them. Missing consumers are documented in tables/menu_patches.c and notes/patches.md. */
#include "patches_menu.h"
#include "mission_replay.h"
#include "patches_effects.h"
#include "patches_sites.h"
#include "globals.h"
#include "tables.h"

int32_t g_patchesFps;
int32_t g_patchesResolution;
int32_t g_patchesProPreset;
int32_t g_patchesUltrawide;
int32_t g_patchesSkipLogos;
int32_t g_patchesWeatherFix;
int32_t g_patchesNoBloom;
int32_t g_patchesNoMotionBlur;
int32_t g_patchesFirstPerson;
int32_t g_patchesFreecam;
int32_t g_patchesLucia;
int32_t g_patchesNoClothing;
int32_t g_patchesUncensored;
int32_t g_patchesCloseGameFix;
int32_t g_patchesOverlayFps, g_patchesOverlayFrameTime, g_patchesOverlayCpu, g_patchesOverlayGpu, g_patchesOverlayFan;
int32_t g_patchesOverlayUnit;

static int32_t mission_chapter;

static int selected_chapter(void)
{
	return __atomic_load_n(&mission_chapter, __ATOMIC_ACQUIRE);
}

int patches_menu_select_chapter(int32_t parent, int32_t chapter)
{
	if (parent != OL_PATCHES_MISSION_PAGE || !mr_chapter_count(chapter)) return 0;
	__atomic_store_n(&mission_chapter, chapter, __ATOMIC_RELEASE);
	return 1;
}

static const PatchesPageRow* patches_page(int32_t page)
{
	for (unsigned i = 0; i < sizeof kPatchesPages / sizeof kPatchesPages[0]; ++i)
		if (kPatchesPages[i].page == page) return &kPatchesPages[i];
	return 0;
}

int patches_menu_page(int32_t page)
{
	return patches_page(page) != 0;
}

int32_t patches_menu_count(int32_t page)
{
	const PatchesPageRow* p = patches_page(page);
	if (page == OL_PATCHES_MISSION_LIST_PAGE) return mr_chapter_count(selected_chapter());
	return p ? p->count : 0;
}

int patches_menu_item(int32_t page, int32_t row, MenuItem* item, char* label)
{
	const PatchesPageRow* p = patches_page(page);
	if (page == OL_PATCHES_MISSION_LIST_PAGE) {
		int rec = mr_chapter_row(selected_chapter(), row);
		if (rec < 0 || !label) return 0;
		/* Stable record number while the shared label cache resolves the title.
		 * Never infer live progress or turn a list position into a replay action. */
		__builtin_memcpy(label, "Mission #000", sizeof "Mission #000");
		for (int n = rec + 1, i = 11; n; n /= 10, --i) label[i] = (char)('0' + n % 10);
		*item = (MenuItem){.type = MENU_ITEM_BROWSE, .label = mr_title(rec, label),
		                   .text = mr_locked(rec) ? "Locked" : "Read only"};
		return 1;
	}
	if (!p || row < 0 || row >= p->count) return 0;
	if (page == OL_PATCHES_PAGE) {
		int alias = -1;
		switch (row) {
		case 7: alias = 6; break; /* Dark edges */
		case 9: alias = 5; break; /* Vignette */
		case 10: alias = 7; break; /* DoF */
		case 11: alias = 8; break; /* Lens flare */
		}
		if (alias >= 0) {
			*item = kPostFx[alias];
			item->label = p->items[row].label; /* v0.6 spelling */
			return 1;
		}
	}
	*item = p->items[row];
	return 1;
}

const char* patches_menu_title(int32_t page)
{
	const PatchesPageRow* p = patches_page(page);
	if (page == OL_PATCHES_MISSION_LIST_PAGE) return mr_chapter_title(selected_chapter());
	return p ? p->title : "VI-Patches Menu";
}

uint32_t g_patchesReplayRequest;

bool patches_menu_action(int32_t page, uint8_t action, int32_t arg)
{
	/* v0.6 p215 row 8 (0xa102a) -> dispatcher 0xabf2b -> pending arg 2.
	   Publish the request only; never run the save-mutating consumer. */
	if (page == OL_PATCHES_MISSION_PAGE && action == PATCHES_ACTION_RESTORE && arg == 2)
		g_patchesReplayRequest = (uint32_t)arg;
	return false;
}

/* ---- effects state ---------------------------------------------------------------------- */

int32_t* patches_menu_value(int kind)
{
	switch (kind) {
	case PATCH_NO_MOTION_BLUR: return &g_patchesNoMotionBlur;
	case PATCH_UNCENSORED: return &g_patchesUncensored;
	case PATCH_FPS_40: return &g_patchesFps;
	default: return &g_patchesNoMotionBlur;
	}
}

int32_t patches_menu_want(int kind)
{
	return kind == PATCH_FPS_40 ? g_patchesFps == 1 : *patches_menu_value(kind) != 0;
}

static uint8_t* patches_map(uint32_t block)
{
	if (!g_args) return 0;
	return (uint8_t*)(uintptr_t)g_args->game_base + block;
}

static int patches_ready(void)
{
	if (!g_args || g_args->game_base == 0) return 0;
	return *(const uint32_t*)((const uint8_t*)g_args + OL_PATCHES_MAGIC_OFFSET) == LEONIDA_PATCHES_MAGIC;
}

static int patches_fps_ready(void)
{
	if (!patches_ready()) return 0;
	return *(const uint32_t*)((const uint8_t*)g_args + OL_PATCHES_FPS_MAGIC_OFFSET) == LEONIDA_PATCHES_FPS_MAGIC;
}

static uint32_t clamp_choice(int32_t v, int32_t max)
{
	return v < 0 ? 0u : (v > max ? (uint32_t)max : (uint32_t)v);
}

uint32_t patches_menu_mask(uint32_t ctl24, uint32_t fps_saved)
{
	/* FUN_001a09f705 0x47703..0x47871: the bits are OR-ed in exactly in this order. */
	uint32_t mask = 0;
	if (g_visDof) mask |= UINT32_C(1) << 0;
	if (g_visVignette) mask |= UINT32_C(1) << 1;
	if (g_visDarkEdges) mask |= UINT32_C(1) << 2;
	if (g_visLensFlare) mask |= UINT32_C(1) << 3;
	if (g_patchesNoBloom) mask |= UINT32_C(1) << 4;
	if (g_patchesNoMotionBlur) mask |= UINT32_C(1) << 5;
	if (g_patchesCloseGameFix) mask |= UINT32_C(1) << 6;
	if (g_patchesUncensored) mask |= UINT32_C(1) << 7;
	if (g_patchesFreecam) mask |= UINT32_C(1) << 8;
	{
		uint32_t lucia = clamp_choice(g_patchesLucia, 2);
		if (lucia) mask |= UINT32_C(1) << (lucia + 8);
	}
	{
		uint32_t weather = clamp_choice(g_patchesWeatherFix, 2);
		if (weather <= 1) mask |= UINT32_C(1) << (weather + 11);
	}
	if (ctl24 & 2u) {
		if (g_patchesFps == 1) mask |= UINT32_C(1) << 13;
		mask |= (clamp_choice(g_patchesFps, 3) & 3u) << 22;
	} else {
		mask |= (fps_saved & 3u) << 22;
	}
	if (g_patchesSkipLogos) mask |= UINT32_C(1) << 20;
	if (g_patchesNoClothing) mask |= UINT32_C(1) << 21;
	if (g_patchesFirstPerson) mask |= UINT32_C(1) << 24;
	{
		/* 0x47848: for i in 0..2, a non-zero choice sets bit 13 + 2*i + value. */
		const int32_t* triple[3] = {&g_patchesResolution, &g_patchesProPreset, &g_patchesUltrawide};
		for (unsigned i = 0; i < 3; ++i) {
			uint32_t v = clamp_choice(*triple[i], 2);
			if (v) mask |= UINT32_C(1) << (13 + 2 * i + v);
		}
	}
	return mask;
}

void patches_menu_set_from_mask(uint32_t mask)
{
	/* 0x4728d..0x473c5: the decode the v0.6 menu runs once from the loader block. */
	g_visDof = mask & 1u;
	g_visVignette = (mask >> 1) & 1u;
	g_visDarkEdges = (mask >> 2) & 1u;
	g_visLensFlare = (mask >> 3) & 1u;
	g_patchesNoBloom = (mask >> 4) & 1u;
	g_patchesNoMotionBlur = (mask >> 5) & 1u;
	g_patchesCloseGameFix = (mask >> 6) & 1u;
	g_patchesUncensored = (mask >> 7) & 1u;
	g_patchesFreecam = (mask >> 8) & 1u;
	g_patchesLucia = (mask & (1u << 9)) ? 1 : ((mask & (1u << 10)) ? 2 : 0);
	g_patchesWeatherFix = (mask & (1u << 11)) ? 0 : ((mask & (1u << 12)) ? 1 : 2);
	g_patchesSkipLogos = (mask >> 20) & 1u;
	g_patchesNoClothing = (mask >> 21) & 1u;
	g_patchesFirstPerson = (mask >> 24) & 1u;
	/* v0.6 menu 0x472a3..0x472cc: test bit 14 first, then 15, after shifting by 2*i. */
	g_patchesResolution = (mask & (1u << 14)) ? 1 : ((mask & (1u << 15)) ? 2 : 0);
	g_patchesProPreset = (mask & (1u << 16)) ? 1 : ((mask & (1u << 17)) ? 2 : 0);
	g_patchesUltrawide = (mask & (1u << 18)) ? 1 : ((mask & (1u << 19)) ? 2 : 0);
	/* 0x473af: BEXTR control 0x216 means start at bit 22, length 2. */
	g_patchesFps = (mask >> 22) & 3u;
}

/* Published for the loader every tick: the mask the rows currently mean (see the header). */
uint32_t g_patchesMask;

void patches_menu_tick(void)
{
	static int effects_init;
	if (!effects_init) {
		effects_init = 1;
		patches_effects_init(patches_map, patches_ready);
		patches_effects_init_fps(patches_map, patches_fps_ready);
	}
	patches_effects_tick();
	/* v0.6 gates the fps bits on the loader word at +0x24; this port has no such word and
	   publishes as if bit 1 were set, so FPS == 1 reaches bit 13 and the value bits 22..23. */
	g_patchesMask = patches_menu_mask(2u, (uint32_t)g_patchesFps & 3u);
}
