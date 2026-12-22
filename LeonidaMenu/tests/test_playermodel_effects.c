/* Host test: the Player Model effects against the fx stub, a fake on-screen keyboard and the real
 * model table. No game address is touched. Run with a scenario name; prints lines ending in "ok". */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "fx.h"
#include "tables.h"
#include "playermodel_effects.h"
#include "playermodel_menu.h"
#include "osk.h"
#include "globals.h"

extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player;
extern int fx_host_rules;
static uint64_t model_id;
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	assert(fn == 0xaccc70 && n == 1);
	const uint64_t* slots = (const uint64_t*)(uintptr_t)args[0];
	assert(slots[0] == fx_host_player.slot[0] && slots[1] == fx_host_player.slot[1]);
	return 0x123000;
}
uint64_t fx_read64(uintptr_t addr)
{
	if (addr == 0x123020) return 0x456000;
	assert(addr == 0x456060);
	return model_id;
}

/* the fx stub's recorders (tests/fx_host_stub.c) */
extern int fx_host_count;
extern FxEntity fx_host_player;
void fx_host_reset(void);

/* globals the modules write (normally globals.c) */
int32_t g_frame;
uint32_t g_sndQueue[4];
uint32_t g_sndDue[4];
volatile int32_t g_mdlReq;
int32_t g_mdlIdx, g_selfKeepModel;
ModelState g_mdl;

/* fake keyboard (same protocol as test_osk.c) */
static OlOskParam last;
static int calls, accept = 1;
static int32_t state = 7;
static char text[200];
static uint16_t g_text16[160];
static uint8_t ready = 0;
static int fake_open(const OlOskParam* p) { last = *p; ++calls; state = accept ? 0 : 5; return 0; }
static void fake_close(int new_state, const char* s) { state = new_state; snprintf(text, sizeof text, "%s", s); }

static int sounds(void)
{
	int n = 0;
	for (int i = 0; i < 4; ++i) n += g_sndQueue[i] != 0;
	return n;
}
static void sound_reset(void) { memset(g_sndQueue, 0, sizeof g_sndQueue); }

static void reset(void)
{
	fx_host_reset();
	fx_host_player = (FxEntity){{0x1111, 0x2222}};
	memset(&g_pmFx, 0, sizeof g_pmFx);
	g_pmFx.typed_index = -1;
	g_pmFx.cleared_slot = -1;
	memset(g_pmSlots, 0, sizeof g_pmSlots);
	g_pmSlot = 1;
	g_pmRandomEvery = 0;
	g_mdlReq = 0;
	g_mdlIdx = -1;
	sound_reset();
	state = 7;
	calls = 0;
	accept = 1;
}

static void type_and_feed(const char* typed)
{
	assert(playermodel_effects_action(OL_PM_OPTIONS_PAGE, 53, 1) == 1);
	assert(calls == 1 && g_pmFx.typing == 1 && g_pmFx.status == PM_FX_TYPING);
	assert(last.title && last.title[0] == 'M' && last.title[2] == 'd'); /* "Model name (e.g. cs_tal_kb)" */
	assert(!last.def);
	playermodel_effects_tick(); /* still open: nothing happens */
	assert(g_mdlReq == 0 && g_pmFx.typing == 1);
	fake_close(1, typed); /* the game reports "closed with text" */
	playermodel_effects_tick();
	assert(g_pmFx.typing == 0);
}

/* the hash and the table lookup against the real kModels */
static void hash_and_table(void)
{
	/* FUN_001669bf lower-cases, the finalizer follows: "cs_tal_kb" -> 0xbfb47f6e = kModels[350].u_08 */
	assert(pm_name_hash("cs_tal_kb") == 0xbfb47f6eu);
	assert(pm_name_hash("CS_TAL_KB") == 0xbfb47f6eu);
	assert(pm_name_hash("") == 0);
	assert(pm_model_by_hash(0xbfb47f6eu) == 350);
	assert(kModels[350].u_08 == 0xbfb47f6eu);
	assert(pm_model_by_hash(0xdeadc0deu) == -1);
	printf("hash_and_table ok\n");
}

static void typed_name_matches(void)
{
	reset();
	type_and_feed("cs_tal_kb");
	assert(g_pmFx.status == PM_FX_TYPED_MATCH && g_pmFx.typed_index == 350);
	assert(g_mdlIdx == 350 && g_mdlReq == 2); /* pad.c action 16: use kModels[g_mdlIdx] */
	assert(sounds() == 0);
	printf("typed_name_matches ok\n");
}

static void typed_name_is_case_insensitive(void)
{
	reset();
	type_and_feed("Cs_Tal_Kb");
	assert(g_pmFx.status == PM_FX_TYPED_MATCH && g_mdlIdx == 350 && g_mdlReq == 2);
	printf("typed_name_is_case_insensitive ok\n");
}

static void typed_name_without_match_plays_the_error_sound(void)
{
	reset();
	type_and_feed("no_such_model_anywhere");
	assert(g_pmFx.status == PM_FX_TYPED_NOMATCH && g_pmFx.typed_index == -1);
	assert(g_mdlReq == 0 && g_mdlIdx == -1); /* no model change */
	assert(sounds() == 1 && g_sndQueue[0] == 0xc9206cacu); /* v0.6 sound 6 */
	printf("typed_name_without_match_plays_the_error_sound ok\n");
}

static void keyboard_cancel_or_empty_changes_nothing(void)
{
	reset();
	assert(playermodel_effects_action(OL_PM_OPTIONS_PAGE, 53, 1) == 1);
	fake_close(1, ""); /* closed with text, but the text is empty */
	playermodel_effects_tick();
	assert(g_pmFx.status == PM_FX_TYPED_EMPTY && g_mdlReq == 0 && sounds() == 0);
	assert(playermodel_effects_action(OL_PM_OPTIONS_PAGE, 53, 1) == 1);
	fake_close(5, "ignored"); /* closed without text (any state other than 0 and 1) */
	playermodel_effects_tick();
	assert(g_pmFx.status == PM_FX_TYPED_CANCELLED && g_mdlReq == 0 && sounds() == 0);
	/* the game refuses a second dialog while one is open */
	assert(playermodel_effects_action(OL_PM_OPTIONS_PAGE, 53, 1) == 1);
	accept = 0;
	assert(playermodel_effects_action(OL_PM_OPTIONS_PAGE, 53, 1) == 0);
	assert(g_pmFx.status == PM_FX_REQUEST);
	printf("keyboard_cancel_or_empty_changes_nothing ok\n");
}

static void clear_slot(void)
{
	reset();
	g_pmSlot = 5;
	g_pmSlots[4] = (PmSlotRecord){.model = 0x6b13b6b43f959856ull, .first = 1, .count = 7, .extra = 3}; /* pretend slot 5 was saved */
	strcpy(g_pmSlotText, "Lucia Caminos (7 items)");
	assert(playermodel_effects_action(OL_PM_PRESETS_PAGE, 52, 3) == 1);
	assert(g_pmFx.status == PM_FX_SLOT_CLEARED && g_pmFx.cleared_slot == 4);
	assert(g_pmSlots[4].model == 0 && g_pmSlots[4].count == 0 && g_pmSlots[4].first == 0 && g_pmSlots[4].extra == 0);
	assert(!strcmp(g_pmSlotText, "empty"));
	assert(sounds() == 1 && g_sndQueue[0] == 0x45021b6fu); /* v0.6 sound 3 */
	/* the other slots and the undo slot are untouched */
	g_pmSlots[5].model = 42;
	g_pmSlot = 6;
	assert(playermodel_effects_action(OL_PM_PRESETS_PAGE, 52, 3) == 1);
	assert(g_pmSlots[5].model == 0 && g_pmFx.cleared_slot == 5 && g_pmSlots[20].model == 0);
	/* the slider cannot leave 1..20 (pad.c clamps), but a stray value is refused */
	g_pmSlot = 21;
	assert(playermodel_effects_action(OL_PM_PRESETS_PAGE, 52, 3) == 0);
	printf("clear_slot ok\n");
}

static void requests_stay_requests(void)
{
	static const int rows[][2] = {{50, 2}, {52, 40}, {52, 1}, {52, 2}, {52, 4}, {52, 5}, {52, 6}, {52, 7},
	                              {52, 13}, {52, 14}, {52, 20}, {52, 21}, {53, 2}, {43, 1}, {0, 0}};
	reset();
	for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
		assert(playermodel_effects_action(OL_PM_PRESETS_PAGE, (uint8_t)rows[i][0], rows[i][1]) == 0);
		assert(g_pmFx.status == PM_FX_REQUEST);
	}
	/* Wrong pages may not trigger a keyboard or clear a valid slot. */
	g_pmSlots[0].model = 42;
	assert(!playermodel_effects_action(OL_PM_PRESETS_PAGE, 53, 1));
	assert(!playermodel_effects_action(OL_PM_OPTIONS_PAGE, 52, 3));
	assert(calls == 0 && g_pmSlots[0].model == 42);
	assert(sounds() == 0 && fx_host_count == 0 && g_mdlReq == 0);
	/* every command of the five pages except the two above is a request */
	const uint8_t pages[] = {OL_PM_OPTIONS_PAGE, OL_PM_PRESETS_PAGE, OL_PM_SOFTSWAP_PAGE, OL_PM_JASON_PAGE, OL_PM_LUCIA_PAGE};
	unsigned requests = 0, performed = 0;
	for (unsigned p = 0; p < sizeof pages / sizeof pages[0]; ++p)
		for (int32_t i = 0; i < playermodel_menu_count(pages[p]); ++i) {
			MenuItem item;
			char label[256];
			assert(playermodel_menu_item(pages[p], i, &item, label));
			if (item.type != 0) continue;
			int r = playermodel_effects_action(pages[p], item.action, item.arg);
			if (r) ++performed; else ++requests;
		}
	assert(performed == 2 && requests == 12); /* "Type model name" opens the keyboard, "Clear this slot" clears */
	assert(requests + performed == 14);
	g_pmFx.typing = 0;
	printf("requests_stay_requests ok\n");
}

static void random_timer(void)
{
	reset();
	playermodel_effects_tick(); /* learns the player ped */
	assert(g_pmFx.have_ped == 1 && g_pmFx.random_due == 0);
	g_pmRandomEvery = 1;         /* 5 s */
	playermodel_effects_tick();  /* the first change is immediate */
	assert(g_pmFx.random_due == 1);
	for (int i = 0; i < 299; ++i) playermodel_effects_tick();
	assert(g_pmFx.random_due == 1);
	playermodel_effects_tick();  /* 300 ticks = 5 s at 60 ticks/s */
	assert(g_pmFx.random_due == 2);
	g_pmRandomEvery = 3;         /* 30 s: the running interval restarts */
	for (int i = 0; i < 1799; ++i) playermodel_effects_tick();
	assert(g_pmFx.random_due == 2);
	playermodel_effects_tick();
	assert(g_pmFx.random_due == 3);
	/* switching off stops it; switching on again changes at once */
	g_pmRandomEvery = 0;
	for (int i = 0; i < 5000; ++i) playermodel_effects_tick();
	assert(g_pmFx.random_due == 3);
	g_pmRandomEvery = 2;         /* 10 s */
	playermodel_effects_tick();
	assert(g_pmFx.random_due == 4);
	/* another player ped switches the choice back to Off (.text 0x40c8c) */
	fx_host_player = (FxEntity){{0x3333, 0x4444}};
	playermodel_effects_tick();
	assert(g_pmRandomEvery == 0 && g_pmFx.random_resets == 1);
	for (int i = 0; i < 5000; ++i) playermodel_effects_tick();
	assert(g_pmFx.random_due == 4);
	/* a value outside the four choices never fires */
	g_pmRandomEvery = 7;
	for (int i = 0; i < 5000; ++i) playermodel_effects_tick();
	assert(g_pmFx.random_due == 4);
	assert(fx_host_count == 0); /* the timer reads the ped through fx_player only */
	printf("random_timer ok\n");
}

static void keep_ticks(int n)
{
	while (n-- > 0) playermodel_effects_tick();
}

static void test_keep_model_after_death(void)
{
	reset();
	g_selfKeepModel = 1;
	fx_host_rules = 1;
	fx_host_rule_handler[0] = 0x70406b0;
	uint64_t* state = fx_host_rule_result[0];
	uint64_t saved = ((uint64_t)kModels[350].u_14 << 32) | kModels[350].u_10;
	uint64_t default_id = ((uint64_t)kModels[0].u_14 << 32) | kModels[0].u_10;
	assert(saved != default_id && saved != 0 && default_id != 0);
	model_id = saved;
	keep_ticks(15);
	assert(!g_mdlReq && fx_host_count == 1);
	state[0] = 5;
	keep_ticks(15);
	fx_host_player = (FxEntity){{0x3333, 0x4444}};
	model_id = default_id;
	state[0] = 2;
	keep_ticks(60);
	assert(!g_mdlReq);
	state[0] = 0;
	g_mdl.state = 1;
	keep_ticks(15);
	assert(!g_mdlReq);
	g_mdl.state = 0;
	g_mdlReq = 1;
	keep_ticks(15);
	assert(g_mdlReq == 1 && g_mdlIdx == -1);
	g_mdlReq = 0;
	keep_ticks(15);
	assert(g_mdlIdx == 350 && g_mdlReq == 2);
	g_mdlReq = 0;
	keep_ticks(45);
	assert(!g_mdlReq);
	model_id = saved;
	keep_ticks(30);
	assert(!g_mdlReq);

	/* Failed restorations are throttled and bounded. */
	state[0] = 5;
	keep_ticks(15);
	state[0] = 0;
	model_id = default_id;
	int requests = 0;
	for (int i = 0; i < 50; ++i) {
		keep_ticks(15);
		if (g_mdlReq) {
			assert(g_mdlReq == 2 && g_mdlIdx == 350);
			++requests;
			g_mdlReq = 0;
		}
	}
	assert(requests == 10);
	g_selfKeepModel = 0;
	fx_host_count = 0;
	keep_ticks(60);
	assert(!g_mdlReq && fx_host_count == 0);
	printf("keep_model_after_death ok\n");
}

int main(int argc, char** argv)
{
	assert(argc == 2);
	g_osk_open_fn = fake_open;
	g_osk_state = &state;
	g_osk_text = text;
	g_osk_text16 = g_text16;
	g_osk_ready = &ready;
	const char* scenarios[] = {"hash_and_table", "typed_name_matches", "typed_name_is_case_insensitive",
	                           "typed_name_without_match_plays_the_error_sound", "keyboard_cancel_or_empty_changes_nothing",
	                           "clear_slot", "requests_stay_requests", "random_timer", "keep_model_after_death"};
	void (*fns[])(void) = {hash_and_table, typed_name_matches, typed_name_is_case_insensitive,
	                       typed_name_without_match_plays_the_error_sound, keyboard_cancel_or_empty_changes_nothing,
	                       clear_slot, requests_stay_requests, random_timer, test_keep_model_after_death};
	for (unsigned i = 0; i < sizeof scenarios / sizeof scenarios[0]; ++i)
		if (!strcmp(argv[1], scenarios[i])) {
			fns[i]();
			return 0;
		}
	assert(0);
	return 1;
}
