/* Drives the real VI-Patches module: prints every row of the four pages, asserts the row
 * shape, runs the live code patches against a fake eboot, and exercises the v0.6 mask. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "patches_menu.h"
#include "globals.h"
#include "mission_replay.h"
LabelEntry g_lbl[64];
int32_t g_lblNext;
bool g_lblQuiet;
#include "patches_effects.h"
#include "patches_sites.h"
#include "fx.h"

/* The shared globals this module touches (globals.c is not linked into the probe). */
int32_t g_visVignette, g_visDarkEdges, g_visDof, g_visLensFlare;
int32_t g_ncReq;
ControlBlock* g_args;
extern int fx_host_fail; /* tests/fx_host_stub.c */

/* Fake eboot: mapper takes RVAs, not runtime addresses. Include the CALL opcode and getter. */
static const uint32_t kBlocks[] = {0x38ec230, 0x38ec0f0, 0x847b8a0, 0x847b8a8, 0x3f73e58, 0x40d2bc8, 0x38ec0e8, 0x1c3bc8, 0x1c3bd0};
static _Alignas(8) uint8_t mem[sizeof kBlocks / sizeof kBlocks[0]][8];
static int fake_ready;

static uint8_t* fake_map(uint32_t block)
{
	for (unsigned i = 0; i < sizeof kBlocks / sizeof kBlocks[0]; ++i)
		if (kBlocks[i] == block) return mem[i];
	return 0;
}

static int ready(void)
{
	return fake_ready;
}

static void load_original(void)
{
	static const uint8_t orig[][8] = {
		{0xd4, 0x08, 0xe8, 0xb9, 0x17, 0x00, 0x00, 0xc5},
		{0xfc, 0x18, 0x00, 0x00, 0xc5, 0xfa, 0x11, 0x05},
		{0x04, 0xe7, 0xf6, 0x01, 0x89, 0xf9, 0x81, 0xc9},
		{0x00, 0x10, 0x00, 0x00, 0x49, 0x8b, 0x07, 0x48},
		{0x05, 0xaa, 0x7c, 0x84, 0x0a, 0xff, 0x3d, 0xe8},
		{0xc6, 0x05, 0x39, 0x8f, 0x6e, 0x0a, 0xff, 0xc5},
		{0x0f, 0x97, 0x05, 0x25, 0x03, 0xd4, 0x08, 0xe8},
		{0, 0, 0, 0, 0, 0, 0, 0xc5},
		{0xf8, 0x57, 0xc0, 0xc3},
	};
	_Static_assert(sizeof orig == sizeof mem, "all blocks initialized");
	__builtin_memcpy(mem, orig, sizeof mem);
}

static int block_is(unsigned i, const char* hex)
{
	for (unsigned b = 0; b < 8; ++b) {
		unsigned v;
		assert(sscanf(hex + b * 2, "%2x", &v) == 1);
		if (mem[i][b] != v) return 0;
	}
	return 1;
}

static void check_row(MenuItem* item)
{
	assert(item->label && item->label[0]);
	switch (item->type) {
	case 0: assert(item->action); break;
	case 1:
		assert(!item->action && patches_menu_page(item->page) && patches_menu_count(item->page) > 0);
		break;
	case 2: assert(!item->action && !item->names && !item->text && item->value); break;
	case 4:
		assert(item->value && item->names && item->min == 0 && item->max > 0);
		for (int i = 0; i <= item->max; ++i) assert(item->names[i] && item->names[i][0]);
		assert(!item->names[item->max + 1]);
		break;
	case MENU_ITEM_BROWSE: assert(!item->action && !item->page); /* fall through */
	case 5: assert(item->text && item->text[0] && !item->value); break;
	default: assert(0);
	}
}

static int32_t* values[64];
static unsigned value_count;

static void claim_value(MenuItem* item)
{
	if (!item->value) return;
	for (unsigned i = 0; i < value_count; ++i) assert(values[i] != item->value);
	assert(value_count < 64);
	values[value_count++] = item->value;
}

static void chapters(void)
{
	const int expected[] = {5, 23, 16, 31, 24, 12};
	int seen[MR_COUNT] = {0};
	for (int i = 0; i < 6; ++i) {
		MenuItem link;
		assert(patches_menu_item(106, i, &link, NULL));
		int chapter = (i + 1) % 6;
		assert(link.type == 1 && link.page == 107 && link.arg == chapter);
		assert(patches_menu_select_chapter(106, link.arg));
		assert(!patches_menu_select_chapter(105, 1) && !patches_menu_select_chapter(106, -1));
		assert(!patches_menu_select_chapter(106, 6));
		assert(!strcmp(patches_menu_title(107), link.label));
		assert(patches_menu_count(107) == expected[chapter]);
		int j = 0;
		for (int rec = 0; rec < MR_COUNT; ++rec) {
			if (mr_records[rec].chapter != chapter) continue;
			MenuItem item;
			char label[256], want[32];
			memset(g_lbl, 0, sizeof g_lbl);
			g_lblNext = 0;
			assert(patches_menu_item(107, j, &item, label));
			snprintf(want, sizeof want, "Mission #%03d", rec + 1);
			assert(!strcmp(item.label, want));
			assert(!strcmp(item.text, mr_records[rec].locked ? "Locked" : "Read only"));
			assert(!item.action && !item.arg && !item.page && !item.value && item.type == MENU_ITEM_BROWSE);
			assert(g_lbl[0].hash == mr_records[rec].hash[0]);
			strcpy(g_lbl[0].text, "Identical title");
			g_lbl[0].ready = 1;
			assert(patches_menu_item(107, j++, &item, label));
			assert(!strcmp(item.label, "Identical title") && !item.action && item.type == MENU_ITEM_BROWSE);
			assert(!patches_menu_action(107, PATCHES_ACTION_RESTORE, 2));
			assert(!g_patchesReplayRequest);
			++seen[rec];
		}
		assert(!patches_menu_item(107, j, &link, NULL));
	}
	for (int i = 0; i < MR_COUNT; ++i) assert(seen[i] == 1);
	puts("chapters OK");
}

static void rows(void)
{
	static const int pages[] = {OL_PATCHES_PAGE, OL_PATCHES_OVERLAY_PAGE, OL_PATCHES_MISSION_PAGE, OL_PATCHES_MISSION_LIST_PAGE};
	printf("pages=%zu\n", sizeof pages / sizeof pages[0]);
	chapters();
	for (unsigned p = 0; p < sizeof pages / sizeof pages[0]; ++p) {
		int32_t count = patches_menu_count(pages[p]);
		assert(count > 0);
		printf("P|%d|%s|%d\n", pages[p], patches_menu_title(pages[p]), count);
		for (int i = 0; i < count; ++i) {
			MenuItem item;
			char label[256];
			assert(patches_menu_item(pages[p], i, &item, label));
			check_row(&item);
			claim_value(&item);
			printf("R|%d|%d|%u|%u|%d|%s|%s\n", pages[p], i, item.type, item.action, item.arg, item.label, item.text ? item.text : "");
		}
		MenuItem untouched;
		memset(&untouched, 0xa5, sizeof untouched);
		assert(!patches_menu_item(pages[p], count, &untouched, 0));
		assert(!patches_menu_item(pages[p], -1, &untouched, 0));
		assert(untouched.type == 0xa5);
	}
	for (int page = 0; page < OL_PATCHES_PAGE; ++page) assert(!patches_menu_page(page));
	assert(!patches_menu_page(999) && !patches_menu_page(108));
	assert(patches_menu_count(103) == 0 && patches_menu_count(108) == 0);
	assert(!patches_menu_action(OL_PATCHES_PAGE, 30, 0) && !g_patchesReplayRequest);
	assert(!patches_menu_action(OL_PATCHES_MISSION_PAGE, PATCHES_ACTION_RESTORE, 1) && !g_patchesReplayRequest);
	assert(!patches_menu_action(OL_PATCHES_MISSION_PAGE, PATCHES_ACTION_RESTORE, 2) && g_patchesReplayRequest == 2);
	/* The four post-effect rows share the Post Effects globals (visual.c). */
	assert(patches_menu_value(PATCH_NO_MOTION_BLUR) == &g_patchesNoMotionBlur);
	static const int indices[] = {7, 9, 10, 11};
	static int32_t* const state[] = {&g_visDarkEdges, &g_visVignette, &g_visDof, &g_visLensFlare};
	for (unsigned i = 0; i < sizeof indices / sizeof indices[0]; ++i) {
		MenuItem alias;
		assert(patches_menu_item(OL_PATCHES_PAGE, indices[i], &alias, 0));
		assert(alias.type == 2 && alias.value == state[i]);
	}
}

static void effects(void)
{
	load_original();
	fake_ready = 0;
	patches_effects_init(fake_map, ready);
	/* Not ready: nothing is written, nothing mirrored. */
	g_patchesNoMotionBlur = 1;
	patches_effects_tick();
	assert(block_is(0, "d408e8b9170000c5") && g_patchesNoMotionBlur == 1 && fx_host_fail == 0);
	fake_ready = 1;
	g_patchesNoMotionBlur = 0;
	patches_effects_tick(); /* first ready tick: mirror, all original */
	assert(patches_effects_state(PATCH_NO_MOTION_BLUR) == 0 && patches_effects_state(PATCH_UNCENSORED) == 0);
	assert(patches_effects_state(PATCH_FPS_40) == 0);

	/* The opcode and replacement target must both match before either blur site is written. */
	mem[6][7] = 0x90;
	g_patchesNoMotionBlur = 1;
	patches_effects_tick();
	assert(g_patchesNoMotionBlur == 0 && block_is(0, "d408e8b9170000c5"));
	mem[6][7] = 0xe8;
	mem[8][3] = 0x90;
	g_patchesNoMotionBlur = 1;
	patches_effects_tick();
	assert(g_patchesNoMotionBlur == 0 && block_is(0, "d408e8b9170000c5") && fx_host_fail == 2);
	mem[8][3] = 0xc3;
	fx_host_fail = 0;

	/* No Motion Blur on: site 1 = VI-Patch bytes in one word, site 0 = call to the 0.0f getter. */
	g_patchesNoMotionBlur = 1;
	patches_effects_tick();
	assert(block_is(0, "d408c5f857c090c5"));
	assert(block_is(1, "db7a8dfcc5fa1105"));
	assert(patches_effects_state(PATCH_NO_MOTION_BLUR) == 1);
	g_patchesNoMotionBlur = 0;
	patches_effects_tick();
	assert(block_is(0, "d408e8b9170000c5") && block_is(1, "fc180000c5fa1105"));

	/* Uncensored: both dwords; the untouched neighbours stay. */
	g_patchesUncensored = 1;
	patches_effects_tick();
	assert(block_is(2, "04e7f601400fb6cf") && block_is(3, "80cd1090498b0748"));
	assert(patches_effects_state(PATCH_UNCENSORED) == 1);
	g_patchesUncensored = 0;
	patches_effects_tick();
	assert(block_is(2, "04e7f60189f981c9") && block_is(3, "00100000498b0748"));

	/* 40 FPS only for choice 1; 60 FPS and Unlock FPS write nothing. */
	g_patchesFps = 2;
	patches_effects_tick();
	assert(block_is(4, "05aa7c840aff3de8") && g_patchesFps == 2);
	g_patchesFps = 3;
	patches_effects_tick();
	assert(block_is(5, "c605398f6e0affc5") && g_patchesFps == 3);
	g_patchesFps = 1;
	patches_effects_tick();
	assert(block_is(4, "05aa7c840a033de8") && block_is(5, "c605398f6e0a03c5"));
	assert(patches_effects_state(PATCH_FPS_40) == 1);
	g_patchesFps = 0;
	patches_effects_tick();
	assert(block_is(4, "05aa7c840aff3de8") && block_is(5, "c605398f6e0affc5"));

	/* Unknown bytes at a site: the row goes back to its previous value (Game), denied sound,
	   no write. */
	mem[4][5] = 0x7f;
	g_patchesFps = 1;
	patches_effects_tick();
	assert(g_patchesFps == 0 && fx_host_fail == 1 && mem[4][5] == 0x7f && mem[5][6] == 0xff);
	load_original();
	printf("effects OK\n");
}

static void no_clothing_and_mask(void)
{
	int before = fx_host_fail;
	assert(g_ncReq == 0);
	g_patchesNoClothing = 1;
	patches_menu_tick();
	assert(g_ncReq == 0 && (g_patchesMask & (1u << 21)));
	g_patchesNoClothing = 0;
	patches_menu_tick();
	assert(g_ncReq == 0 && !(g_patchesMask & (1u << 21)));
	assert(fx_host_fail == before);

	g_visDof = 1; g_visVignette = 1; g_visDarkEdges = 0; g_visLensFlare = 0;
	g_patchesNoBloom = 1; g_patchesNoMotionBlur = 0; g_patchesCloseGameFix = 1; g_patchesUncensored = 1;
	g_patchesFreecam = 1; g_patchesLucia = 2; g_patchesWeatherFix = 0; g_patchesFps = 1;
	g_patchesSkipLogos = 1; g_patchesNoClothing = 1; g_patchesFirstPerson = 1;
	g_patchesResolution = 1; g_patchesProPreset = 2; g_patchesUltrawide = 2;
	uint32_t mask = patches_menu_mask(2, 0);
	/* dof 0, vig 1, bloom 4, closefix 6, uncensored 7, freecam 8, Vicky 10, weather 11, 40fps 13,
	   fps value bits 22, 1080p 14, PSSR 17, 32:9 19, logos 20, clothing 21, first person 24 */
	assert(mask == ((1u << 0) | (1u << 1) | (1u << 4) | (1u << 6) | (1u << 7) | (1u << 8) | (1u << 10) | (1u << 11) |
	                (1u << 13) | (1u << 22) | (1u << 14) | (1u << 17) | (1u << 19) | (1u << 20) | (1u << 21) | (1u << 24)));
	printf("mask1=%08x\n", mask);
	/* Without the loader word: no 40 fps bit, bits 22..23 = fps_saved. */
	assert(patches_menu_mask(0, 3) == ((mask & ~((1u << 13) | (3u << 22))) | (3u << 22)));
	assert(patches_menu_mask(2, 0) == mask);
	/* Decode: the same fields come back (weather 0 -> "Weather fix", Vicky, FPS bit 22 -> 40 FPS). */
	g_visDof = g_visVignette = 0; g_patchesNoBloom = g_patchesCloseGameFix = g_patchesUncensored = 0;
	g_patchesFreecam = g_patchesLucia = g_patchesFps = g_patchesSkipLogos = g_patchesNoClothing = 0;
	g_patchesFirstPerson = g_patchesResolution = g_patchesProPreset = g_patchesUltrawide = 0;
	g_patchesWeatherFix = 2;
	patches_menu_set_from_mask(mask);
	assert(g_visDof == 1 && g_visVignette == 1 && g_visDarkEdges == 0 && g_visLensFlare == 0);
	assert(g_patchesNoBloom == 1 && g_patchesNoMotionBlur == 0 && g_patchesCloseGameFix == 1 && g_patchesUncensored == 1);
	assert(g_patchesFreecam == 1 && g_patchesLucia == 2 && g_patchesWeatherFix == 0 && g_patchesFps == 1);
	assert(g_patchesSkipLogos == 1 && g_patchesNoClothing == 1 && g_patchesFirstPerson == 1);
	assert(g_patchesResolution == 1 && g_patchesProPreset == 2 && g_patchesUltrawide == 2);
	assert(patches_menu_mask(2, 0) == mask);
	/* The zero mask decodes to weather "Off" (v0.6 0x472f2: 2 when bit 11 is clear). */
	patches_menu_set_from_mask(0);
	assert(g_patchesWeatherFix == 2 && g_patchesLucia == 0 && g_patchesFps == 0 && g_visDof == 0);
	patches_menu_tick();
	assert(g_patchesMask == 0);
	for (uint32_t fps = 0; fps < 4; ++fps) {
		patches_menu_set_from_mask(fps << 22);
		assert((uint32_t)g_patchesFps == fps);
		assert(patches_menu_mask(2, 0) == ((fps << 22) | (fps == 1 ? 1u << 13 : 0)));
	}
	printf("mask OK\n");
}

/* Second process: the first ready tick mirrors bytes that are already patched into the rows. */
static void mirror(void)
{
	load_original();
	mem[1][0] = 0xdb; mem[1][1] = 0x7a; mem[1][2] = 0x8d; mem[1][3] = 0xfc; /* blur site 0 in */
	mem[4][5] = 0x03; mem[5][6] = 0x03;                                           /* 40 fps in */
	fake_ready = 1;
	patches_effects_init(fake_map, ready);
	patches_effects_tick();
	assert(g_patchesNoMotionBlur == 0); /* half a patch: reported as unknown, not mirrored */
	assert(g_patchesFps == 1 && g_patchesUncensored == 0 && fx_host_fail == 0);
	assert(block_is(0, "d408e8b9170000c5") && block_is(1, "db7a8dfcc5fa1105"));
	printf("mirror OK\n");
}

int main(int argc, char** argv)
{
	if (argc > 1 && !strcmp(argv[1], "chapters")) {
		chapters();
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "mirror")) {
		mirror();
		return 0;
	}
	rows();
	effects();
	no_clothing_and_mask();
	puts("state OK");
	return 0;
}
