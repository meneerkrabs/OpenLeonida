/* Host test for anim_effects.c + tables/menu_anim_presets.c + anim_clips.c against the fx stub.
 * Every expected slot and block byte below is the value derived from the v0.6 code quoted in anim_effects.c;
 * test_anim_effects.py checks that those quotes really occur in the v0.6 decompilation and disassembly. */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "anim_clips.h"
#include "anim_effects.h"

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules, fx_host_ok, fx_host_fail, fx_host_ped_count;
extern uint64_t fx_host_result[4], fx_host_rule_handler[16], fx_host_rule_result[16][4];
extern FxEntity fx_host_player, fx_host_peds[32];
void fx_host_reset(void);

/* ---- synthetic game memory for the clip lookup ---- */
typedef struct Node { uint32_t clip, pad; uint64_t unused; struct Node* next; } Node;
typedef struct Dict { uint8_t head[0x48]; Node** buckets; uint32_t bucket_count, pad; } Dict;
_Static_assert(offsetof(Dict, buckets) == 0x48 && offsetof(Dict, bucket_count) == 0x50, "v0.6 0x72bee offsets");
_Static_assert(offsetof(Node, next) == 0x10, "v0.6 0x72c70 next pointer");

#define H_DANCE 0xfede5fb8u /* Techno (male): first record of the v0.6 table */
#define H_POLE 0x414e899bu  /* Pole look (loop): a dictionary without a base clip */
#define H_ALIAS 0x11112222u /* alias that the game maps to H_DANCE */
#define H_BASE 0x44e21c90u
#define H_LOOP 0x1890f8bbu

static Node s_dance_nodes[3] = {{0x21c25841u, 0, 0, &s_dance_nodes[1]}, {H_BASE, 0, 0, 0}, {0xb7c30f9eu, 0, 0, 0}};
static Node* s_dance_buckets[2] = {&s_dance_nodes[0], &s_dance_nodes[2]};
static Dict s_dance = {.buckets = s_dance_buckets, .bucket_count = 2};
static Node s_pole_nodes[2] = {{H_LOOP, 0, 0, &s_pole_nodes[1]}, {0x12345678u, 0, 0, 0}};
static Node* s_pole_buckets[1] = {&s_pole_nodes[0]};
static Dict s_pole = {.buckets = s_pole_buckets, .bucket_count = 1};

typedef struct Entry { uint32_t hash, slot; int32_t next; } Entry;
_Static_assert(sizeof(Entry) == 12, "v0.6 0x72b44 imul 0xc");
static _Alignas(8) Entry s_entries[4];
static _Alignas(8) int32_t s_buckets[8];
static _Alignas(8) uint8_t s_used[8];
static _Alignas(8) uint64_t s_pool[2 * 16]; /* stride 16: object pointer + padding */
static _Alignas(8) uint32_t s_alias[2 * 8];
static AnimClipStore s_store;
static int s_store_on;

static void store_init(void)
{
	memset(s_buckets, 0xff, sizeof s_buckets);
	memset(s_alias, 0, sizeof s_alias);
	/* pool slot 3 = dance, slot 9 = pole, slot 5 = unloaded (bit clear) */
	s_pool[3 * 2] = (uint64_t)(uintptr_t)&s_dance;
	s_pool[9 * 2] = (uint64_t)(uintptr_t)&s_pole;
	s_pool[5 * 2] = (uint64_t)(uintptr_t)&s_pole;
	s_used[0] = 1u << 3;
	s_used[1] = 1u << 1;
	/* both hashes are forced into one bucket chain: entry 0 -> entry 1; a third entry points at the free slot */
	s_entries[0] = (Entry){H_POLE, 9, 1};
	s_entries[1] = (Entry){H_DANCE, 3, -1};
	s_entries[2] = (Entry){0x99990005u, 5, -1};
	s_buckets[H_POLE % 8] = 0;
	if (H_DANCE % 8 != H_POLE % 8) s_buckets[H_DANCE % 8] = 1;
	s_buckets[0x99990005u % 8] = 2;
	s_alias[(H_ALIAS & 7) * 2] = H_ALIAS;
	s_alias[(H_ALIAS & 7) * 2 + 1] = H_DANCE;
	s_store = (AnimClipStore){8, s_alias, 8, s_buckets, (const uint8_t*)s_entries, s_used, 16, (const uint8_t*)s_pool, 16};
}

int anim_clip_resolve(uint32_t dict, uint32_t* clip)
{
	if (s_store_on) return anim_clips_resolve(&s_store, dict, clip);
	if (!*clip) *clip = H_BASE;
	return 1;
}

/* ---- helpers ---- */
static void rule(uint64_t handler, uint64_t lane0)
{
	for (int i = 0; i < fx_host_rules; ++i)
		if (fx_host_rule_handler[i] == handler) {
			fx_host_rule_result[i][0] = lane0;
			return;
		}
	fx_host_rule_handler[fx_host_rules] = handler;
	memset(fx_host_rule_result[fx_host_rules], 0, 32);
	fx_host_rule_result[fx_host_rules++][0] = lane0;
}

static int calls_to(uint64_t handler)
{
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i) n += fx_host_calls[i].handler == handler;
	return n;
}

static const FxHostCall* last_call(uint64_t handler)
{
	for (int i = fx_host_count - 1; i >= 0; --i)
		if (fx_host_calls[i].handler == handler) return &fx_host_calls[i];
	return 0;
}

static void fresh(void)
{
	anim_effects_stop_all();
	anim_effects_set_roster(0, 0);
	fx_host_reset();
	g_animLoop = 1;
	g_animTarget = ANIM_TARGET_PLAYER;
	g_animRadius = 15;
	s_store_on = 0;
	rule(ANIM_NATIVE_DICT_EXISTS, 1);
	rule(ANIM_NATIVE_DICT_LOADED, 1);
}

static const FxEntity kPed = {{0xAAAA0001u, 0xBBBB0002u}};
static const char kDance[] = "ambient@scenarios@stand@dance@techno@high@male_a@average@base";

static void expect_block(const uint8_t* block, uint32_t dict, uint32_t clip, int loop)
{
	uint8_t want[ANIM_BLOCK_SIZE] = {0};
	const uint8_t one[4] = {0x00, 0x00, 0x80, 0x3f};     /* v0.6 0xd3650: 00 00 80 3f */
	const uint8_t quarter[4] = {0x00, 0x00, 0x80, 0x3e}; /* v0.6 0xd49c4 / 0xd3744: 00 00 80 3e */
	for (int i = 0; i < 4; ++i) {
		want[0x08 + i] = (uint8_t)(dict >> (8 * i));
		want[0x0c + i] = (uint8_t)(clip >> (8 * i));
		want[0x14 + i] = one[i];
		want[0x18 + i] = one[i];
		want[0x20 + i] = quarter[i];
		want[0x24 + i] = quarter[i];
		want[0x28 + i] = 0xff;
		want[0x50 + i] = quarter[i];
	}
	want[0x38] = loop ? 1 : 0;
	for (int i = 0; i < ANIM_BLOCK_SIZE; ++i)
		if (block[i] != want[i]) {
			printf("block byte +0x%02x is %02x, want %02x\n", i, block[i], want[i]);
			assert(0);
		}
}

/* ---- tests ---- */
static void test_hash(void)
{
	assert(ANIM_BLOCK_SIZE == 0x98);
	assert(anim_hash("base") == H_BASE);
	assert(anim_hash("BASE") == H_BASE);
	assert(anim_hash(kDance) == H_DANCE);
	assert(anim_hash("") == 0 && anim_hash(0) == 0);
}

static void test_table(void)
{
	static const uint8_t rows[ANIM_PRESET_GROUPS] = {16, 12, 16, 9, 14};
	int seen[ANIM_PRESET_COUNT] = {0};
	assert(kAnimPresetStart[0] == 0 && kAnimPresetStart[ANIM_PRESET_GROUPS] == ANIM_PRESET_COUNT);
	for (int g = 0; g < ANIM_PRESET_GROUPS; ++g) {
		assert(kAnimPresetStart[g + 1] - kAnimPresetStart[g] == rows[g]);
		int previous = -1;
		for (int i = kAnimPresetStart[g]; i < kAnimPresetStart[g + 1]; ++i) {
			const AnimPreset* p = &kAnimPresets[i];
			assert(p->group == g);
			assert(p->v06_index > previous && p->v06_index < ANIM_PRESET_COUNT); /* v0.6 order inside a group */
			previous = p->v06_index;
			assert(!seen[p->v06_index]++);
			assert(p->label && p->label[0] && p->dict && p->dict[0]);
			assert(anim_hash(p->dict) == p->dict_hash); /* the string is proven by the v0.6 key */
			printf("preset|%d|%d|%d|0x%08x|%s|%s\n", g, i - kAnimPresetStart[g], p->v06_index, (unsigned)p->dict_hash,
			       p->label, p->dict);
		}
	}
	assert(!strcmp(kAnimPresets[0].label, "Techno (male)") && kAnimPresets[0].dict_hash == H_DANCE);
	assert(!strcmp(kAnimPresets[16].label, "Pole dance (front)") && kAnimPresets[16].dict_hash == 0x1af750eau);
}

static void test_play_requests_then_plays_with_exact_slots(void)
{
	fresh();
	assert(anim_effects_play(kPed, kDance, "base", 1) == 1);
	assert(fx_host_count == 2);
	/* _DOES_ANIM_DICT_EXIST(dict hash), then REQUEST_ANIM_DICT(dict hash): one slot each, the 32-bit hash */
	assert(fx_host_calls[0].handler == 0x70d1830u && fx_host_calls[0].slots == 1 && fx_host_calls[0].args[0] == H_DANCE);
	assert(fx_host_calls[1].handler == 0x70d12e0u && fx_host_calls[1].slots == 1 && fx_host_calls[1].args[0] == H_DANCE);
	assert(anim_effects_state(kPed) == ANIM_LOADING && anim_effects_active() == 1);

	anim_effects_tick();
	assert(fx_host_count == 4);
	assert(fx_host_calls[2].handler == 0x70d1940u && fx_host_calls[2].slots == 1 && fx_host_calls[2].args[0] == H_DANCE);
	const FxHostCall* play = &fx_host_calls[3];
	assert(play->handler == 0x713e140u && play->slots == 3);
	assert(play->args[0] == kPed.slot[0] && play->args[1] == kPed.slot[1]);
	assert(play->args[2] != 0);
	expect_block((const uint8_t*)(uintptr_t)play->args[2], H_DANCE, H_BASE, 1);
	assert(anim_effects_state(kPed) == ANIM_PLAYING);

	/* a looping target is left alone: no further native calls */
	for (int i = 0; i < 200; ++i) anim_effects_tick();
	assert(fx_host_count == 4);
}

static void test_play_once_block_and_dictionary_release(void)
{
	fresh();
	assert(anim_effects_play(kPed, kDance, "base", 0) == 1);
	anim_effects_tick();
	expect_block((const uint8_t*)(uintptr_t)last_call(ANIM_NATIVE_TASK_PLAY)->args[2], H_DANCE, H_BASE, 0);
	rule(ANIM_NATIVE_IS_PLAYING, 1);
	for (int i = 0; i < 59; ++i) anim_effects_tick();
	assert(!calls_to(ANIM_NATIVE_IS_PLAYING));
	anim_effects_tick(); /* tick 60: first check */
	const FxHostCall* check = last_call(ANIM_NATIVE_IS_PLAYING);
	assert(check && check->slots == 5 && check->args[0] == kPed.slot[0] && check->args[1] == kPed.slot[1]);
	assert(check->args[2] == H_DANCE && check->args[3] == H_BASE && check->args[4] == 1);
	assert(anim_effects_state(kPed) == ANIM_PLAYING);
	rule(ANIM_NATIVE_IS_PLAYING, 0);
	for (int i = 0; i < 30; ++i) anim_effects_tick();
	assert(anim_effects_state(kPed) == ANIM_FREE);
	const FxHostCall* removed = last_call(ANIM_NATIVE_REMOVE_DICT);
	assert(removed && removed->slots == 1 && removed->args[0] == H_DANCE);
	assert(!calls_to(ANIM_NATIVE_STOP_TASK)); /* it ended by itself: nothing to stop */
}

static void test_bounded_wait(void)
{
	fresh();
	rule(ANIM_NATIVE_DICT_LOADED, 0);
	assert(anim_effects_play(kPed, kDance, 0, 1) == 1);
	int polls = 0; /* the stub keeps 256 calls, so count per tick */
	for (int i = 0; i < ANIM_LOAD_TICKS; ++i) {
		fx_host_count = 0;
		anim_effects_tick();
		assert(fx_host_count == 1 && fx_host_calls[0].handler == ANIM_NATIVE_DICT_LOADED);
		++polls;
	}
	assert(polls == 300 && anim_effects_state(kPed) == ANIM_LOADING); /* v0.6: counter 0..299 keeps waiting */
	fx_host_count = 0;
	anim_effects_tick(); /* the poll that finds the counter at 300 gives up and drops the dictionary */
	assert(anim_effects_state(kPed) == ANIM_FREE);
	assert(fx_host_count == 2 && fx_host_calls[0].handler == ANIM_NATIVE_DICT_LOADED);
	assert(fx_host_calls[1].handler == ANIM_NATIVE_REMOVE_DICT && fx_host_calls[1].args[0] == H_DANCE);
	rule(ANIM_NATIVE_DICT_LOADED, 1);
	fx_host_count = 0;
	anim_effects_tick(); /* a late load never starts an expired request */
	assert(fx_host_count == 0);
}

static void test_refusals(void)
{
	fresh();
	FxEntity none = {{0, 0}};
	assert(!anim_effects_play(none, kDance, "base", 1));
	assert(!anim_effects_play(kPed, "", "base", 1));
	assert(!anim_effects_play(kPed, 0, "base", 1));
	assert(fx_host_count == 0);
	rule(ANIM_NATIVE_DICT_EXISTS, 0);
	assert(!anim_effects_play(kPed, kDance, "base", 1));
	assert(fx_host_count == 1 && !calls_to(ANIM_NATIVE_REQUEST_DICT)); /* unknown dictionary: no request */
	assert(anim_effects_active() == 0);
	assert(!anim_effects_stop(kPed));
}

static void test_stop(void)
{
	fresh();
	/* cancel before the dictionary is ready: no stop task, the dictionary is dropped, it never starts */
	rule(ANIM_NATIVE_DICT_LOADED, 0);
	assert(anim_effects_play(kPed, kDance, "base", 1));
	anim_effects_tick();
	assert(anim_effects_stop(kPed) == 1);
	assert(!calls_to(ANIM_NATIVE_STOP_TASK) && calls_to(ANIM_NATIVE_REMOVE_DICT) == 1);
	rule(ANIM_NATIVE_DICT_LOADED, 1);
	anim_effects_tick();
	assert(!calls_to(ANIM_NATIVE_TASK_PLAY));

	fresh();
	assert(anim_effects_play(kPed, kDance, "base", 1));
	anim_effects_tick();
	int before = fx_host_count;
	assert(anim_effects_stop(kPed) == 1);
	assert(fx_host_count == before + 2);
	const FxHostCall* stop = &fx_host_calls[before];
	assert(stop->handler == 0x711d1c0u && stop->slots == 5);
	assert(stop->args[0] == kPed.slot[0] && stop->args[1] == kPed.slot[1]);
	assert(stop->args[2] == H_DANCE && stop->args[3] == H_BASE);
	assert(stop->args[4] == 0x3e800000u); /* v0.6 FUN_0018d711: local_38 = 0x3e800000 */
	assert(fx_host_calls[before + 1].handler == 0x70d0d30u && fx_host_calls[before + 1].args[0] == H_DANCE);
	assert(anim_effects_state(kPed) == ANIM_FREE);
	assert(anim_effects_stop(kPed) == 0);
}

static void test_shared_dictionary_and_replay(void)
{
	fresh();
	FxEntity a = {{1, 10}}, b = {{2, 20}};
	assert(anim_effects_play(a, kDance, 0, 1) && anim_effects_play(b, kDance, 0, 1));
	assert(calls_to(ANIM_NATIVE_REQUEST_DICT) == 1); /* one request for a shared dictionary */
	anim_effects_tick();
	assert(calls_to(ANIM_NATIVE_TASK_PLAY) == 2);
	anim_effects_stop(a);
	assert(!calls_to(ANIM_NATIVE_REMOVE_DICT)); /* b still uses it */
	/* playing something else on b first stops the old clip on b */
	assert(anim_effects_play(b, "gameplay@gestures@amb@male@common@standing", 0, 1));
	assert(calls_to(ANIM_NATIVE_STOP_TASK) == 2 && calls_to(ANIM_NATIVE_REMOVE_DICT) == 1);
	assert(anim_effects_active() == 1);
	assert(anim_effects_stop_all() == 1 && anim_effects_active() == 0);
}

static void test_quick_player_and_roster(void)
{
	fresh();
	assert(anim_effects_quick(1, 0, ANIM_TARGET_PLAYER) == 1); /* Strip club > Pole dance (front) on me */
	assert(fx_host_ok == 1 && fx_host_fail == 0);
	assert(last_call(ANIM_NATIVE_REQUEST_DICT)->args[0] == 0x1af750eau);
	anim_effects_tick();
	const FxHostCall* play = last_call(ANIM_NATIVE_TASK_PLAY);
	assert(play->args[0] == fx_host_player.slot[0] && play->args[1] == fx_host_player.slot[1]);
	expect_block((const uint8_t*)(uintptr_t)play->args[2], 0x1af750eau, H_BASE, 1);

	fresh();
	assert(anim_effects_quick(0, 0, ANIM_TARGET_ROSTER) == 0); /* empty roster: nothing, fail sound */
	assert(fx_host_fail == 1 && fx_host_count == 0);
	FxEntity dancers[4] = {{{11, 1}}, {{12, 2}}, {{0, 0}}, {{13, 3}}};
	anim_effects_set_roster(dancers, 4);
	g_animLoop = 0;
	assert(anim_effects_quick(0, 0, ANIM_TARGET_ROSTER) == 3); /* the zero handle is skipped */
	assert(calls_to(ANIM_NATIVE_REQUEST_DICT) == 1);
	anim_effects_tick();
	assert(calls_to(ANIM_NATIVE_TASK_PLAY) == 3);
	int n = 0;
	for (int i = 0; i < fx_host_count; ++i) {
		if (fx_host_calls[i].handler != ANIM_NATIVE_TASK_PLAY) continue;
		static const uint64_t lo[3] = {11, 12, 13}, hi[3] = {1, 2, 3};
		assert(fx_host_calls[i].slots == 3 && fx_host_calls[i].args[0] == lo[n] && fx_host_calls[i].args[1] == hi[n]);
		++n;
	}
	expect_block((const uint8_t*)(uintptr_t)last_call(ANIM_NATIVE_TASK_PLAY)->args[2], H_DANCE, H_BASE, 0);
	assert(!anim_effects_quick(5, 0, 0) && !anim_effects_quick(-1, 0, 0) && !anim_effects_quick(0, 16, 0) &&
	       !anim_effects_quick(4, 14, 0) && !anim_effects_quick(0, -1, 0));
}

static void test_nearby_skips_peds_in_vehicles(void)
{
	fresh();
	fx_host_peds[0] = (FxEntity){{21, 1}};
	fx_host_peds[1] = (FxEntity){{22, 2}};
	fx_host_ped_count = 2;
	assert(anim_effects_quick(2, 0, ANIM_TARGET_NEARBY) == 2); /* GET_VEHICLE_PED_IS_IN returns 0,0: on foot */
	const FxHostCall* seat = last_call(ANIM_NATIVE_PED_VEHICLE);
	assert(seat->handler == 0x6eeeb50u && seat->slots == 3 && seat->args[0] == 22 && seat->args[1] == 2 && seat->args[2] == 0);
	fresh();
	fx_host_peds[0] = (FxEntity){{21, 1}};
	fx_host_ped_count = 1;
	rule(ANIM_NATIVE_PED_VEHICLE, 0x77);
	assert(anim_effects_quick(2, 0, ANIM_TARGET_NEARBY) == 0);
	assert(!calls_to(ANIM_NATIVE_REQUEST_DICT) && fx_host_fail == 1);
}

static void test_action(void)
{
	fresh();
	assert(!anim_effects_action(54, 52, 16));
	assert(!anim_effects_action(54, ANIM_ACTION, 15) && !anim_effects_action(54, ANIM_ACTION, 83));
	assert(!anim_effects_action(54, ANIM_ACTION, 3)); /* typed animation: not handled here */
	assert(fx_host_count == 0);
	assert(anim_effects_action(55, ANIM_ACTION, 16 + 24) == 1); /* v0.6 record 24 = Pole dance (front) */
	assert(last_call(ANIM_NATIVE_REQUEST_DICT)->args[0] == 0x1af750eau);
	assert(anim_effects_action(54, ANIM_ACTION, 16) == 1); /* record 0 replaces it on the same ped */
	assert(last_call(ANIM_NATIVE_REQUEST_DICT)->args[0] == H_DANCE && anim_effects_active() == 1);
	anim_effects_tick();
	assert(anim_effects_action(53, ANIM_ACTION, ANIM_ARG_STOP) == 1);
	assert(calls_to(ANIM_NATIVE_STOP_TASK) == 1 && anim_effects_active() == 0);
	for (int i = 0; i < ANIM_PRESET_COUNT; ++i) { /* every v0.6 argument reaches exactly its own record */
		fresh();
		assert(anim_effects_action(54, ANIM_ACTION, 16 + kAnimPresets[i].v06_index) == 1);
		assert(last_call(ANIM_NATIVE_REQUEST_DICT)->args[0] == kAnimPresets[i].dict_hash);
	}
}

static void test_table_full(void)
{
	fresh();
	for (int i = 0; i < ANIM_SLOTS; ++i) assert(anim_effects_play((FxEntity){{100u + (unsigned)i, 1}}, kDance, 0, 1));
	int before = fx_host_count;
	assert(!anim_effects_play((FxEntity){{999, 1}}, kDance, 0, 1));
	assert(fx_host_count == before); /* refused before any native call */
	assert(anim_effects_stop_all() == ANIM_SLOTS);
}

static void test_clip_lookup(void)
{
	store_init();
	assert(anim_clips_dict(&s_store, H_DANCE) == (const uint8_t*)&s_dance);
	assert(anim_clips_dict(&s_store, H_POLE) == (const uint8_t*)&s_pole);
	assert(anim_clips_dict(&s_store, H_ALIAS) == (const uint8_t*)&s_dance); /* alias table */
	assert(!anim_clips_dict(&s_store, 0x99990005u));                       /* slot not marked used */
	assert(!anim_clips_dict(&s_store, 0x12121212u));                       /* empty bucket */
	uint32_t clips[8];
	assert(anim_clips_list((const uint8_t*)&s_dance, clips, 8) == 3);
	assert(clips[0] == 0x21c25841u && clips[1] == H_BASE && clips[2] == 0xb7c30f9eu);
	assert(anim_clips_list((const uint8_t*)&s_dance, clips, 1) == 3); /* count is independent of max */
	assert(anim_clips_has((const uint8_t*)&s_dance, H_BASE) && !anim_clips_has((const uint8_t*)&s_pole, H_BASE));

	uint32_t clip = 0;
	assert(anim_clips_resolve(&s_store, H_DANCE, &clip) && clip == H_BASE); /* default: base */
	clip = 0;
	assert(anim_clips_resolve(&s_store, H_POLE, &clip) && clip == H_LOOP); /* no base: first clip */
	clip = 0xdeadbeefu;
	assert(!anim_clips_resolve(&s_store, H_DANCE, &clip)); /* named clip that is not in the dictionary */
	clip = 0;
	assert(!anim_clips_resolve(&s_store, 0x12121212u, &clip)); /* no object, default clip: refuse */
	clip = 7;
	assert(anim_clips_resolve(&s_store, 0x12121212u, &clip) && clip == 7); /* v0.6 lets a named clip through */
	AnimClipStore empty = {0};
	clip = 0;
	assert(!anim_clips_resolve(&empty, H_DANCE, &clip));

	/* end to end: the block carries the clip the loaded dictionary really has */
	fresh();
	s_store_on = 1;
	assert(anim_effects_play(kPed, "ambient@scenarios@prop@stripperpole@front@dance@twerk@dancer@female_a@average@active_look@loop", 0, 1));
	anim_effects_tick();
	expect_block((const uint8_t*)(uintptr_t)last_call(ANIM_NATIVE_TASK_PLAY)->args[2], H_POLE, H_LOOP, 1);
	fresh();
	s_store_on = 1;
	assert(anim_effects_play(kPed, kDance, "not_a_clip", 1));
	anim_effects_tick();
	assert(!calls_to(ANIM_NATIVE_TASK_PLAY) && anim_effects_state(kPed) == ANIM_FREE); /* unknown clip: no play */
	assert(calls_to(ANIM_NATIVE_REMOVE_DICT) == 1);
}

int main(void)
{
	test_hash();
	test_table();
	test_play_requests_then_plays_with_exact_slots();
	test_play_once_block_and_dictionary_release();
	test_bounded_wait();
	test_refusals();
	test_stop();
	test_shared_dictionary_and_replay();
	test_quick_player_and_roster();
	test_nearby_skips_peds_in_vehicles();
	test_action();
	test_table_full();
	test_clip_lookup();
	puts("anim effects ok");
	return 0;
}
