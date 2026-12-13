/* Body animations on the player and on peds: Leonida v0.6 action 53 rebuilt on fx.h. See anim_effects.h.
 *
 * Evidence. v0.6 menu vaddrs; the decompiled file is functions/0x<vaddr + 0x100000>.c. v0.6 passes IMAGE OFFSETS to
 * its native wrapper (FUN_0015b9cf adds 0x400000), so 0x6d3e140 there is TASK_PLAY_ANIM 0x713e140 here.
 *
 * Dictionary and clip are 32-bit hashes, not string pointers. Typed path, 0x21970..0x219af:
 *     call 669bf ; lea eax,[rax+rax*8] ; shr ecx,0xb ; xor ecx,eax ; imul ebx,ecx,0x8001      (dict)
 *     call 669bf ; ... imul esi,ecx,0x8001 ; ... call 71805                                    (clip)
 * and 0x669bf lowercases A-Z and runs the one-at-a-time rounds (`imul ecx,edi,0x401 ; shr eax,0x6 ; xor eax,ecx`).
 *
 * TASK_PLAY_ANIM parameter block, three independent v0.6 builders agree on it:
 *   menu tick 0x1e353..0x1e478 (block at 0x160620), FUN_0016af9d (0x151858), FUN_0018f068 (0x16c9e8).
 *     1e355: cmp rsi,0x98 / mov BYTE PTR [rsi+r13*1],0x0              0x98 bytes cleared
 *     1e379: mov DWORD PTR [0x160628],ecx                              +0x08 = dict hash
 *     1e37f: mov DWORD PTR [0x16062c],edx                              +0x0c = clip hash
 *     1e368: vbroadcastss xmm0,[0xd3650] ; 1e385: vmovlps [0x160634]   +0x14, +0x18 = 1.0 (bytes 00 00 80 3f)
 *     1e3a7: vmovd xmm1,[0xd49c0 + 4*1]                                0.25 (bytes 00 00 80 3e)
 *     1e446: vmovd [0x160640],xmm1 ; vmovd [0x160644],xmm0             +0x20, +0x24 = 0.25
 *     1e456: vmovd [0x160670],xmm0                                     +0x50 = 0.25
 *     1e45e: mov edx,0 ; bt [r14],0x5 ; adc edx,-1 ; mov [0x160648]    +0x28 = -1
 *     1e471: test ecx,ecx ; setne dl ; mov QWORD PTR [0x160658],rdx    +0x38 = (Loop toggle != 0)
 *   FUN_0016af9d writes the same bytes: `_DAT_0025186c = 1.0,1.0`, `_DAT_00251878 = 0.25,0.25`,
 *   `_DAT_002518a8 = 0x3e800000`, `_DAT_00251880 = 0xffffffff`, `_DAT_00251860 = dict`, `_DAT_00251864 = clip`,
 *   `_DAT_00251890 = param_4`, then `FUN_0015b9cf(0x6d3e140,&local_28,3,local_48)` with local_18 = &block.
 * These values belong to the v0.6 defaults: debug word 0x11a4f8 = 0 (it lives in .bss and the menu code only reads it;
 * whether the v0.6 loader can set it was not established), "Blend (smooth loop)" = Off, no sync partner, not a paired preset. The other
 * branches of that code (blend 0.5/1.0/8.0/-1.0, +0x34, +0x40, +0x48, +0x58..+0x70) are not reproduced here.
 *
 * Not ported from the v0.6 loop (they need game memory, which fx.h does not offer):
 *   - 0x1e2db `call 61d96`: skip a ped when the pool at 0xdc27100 has fewer than 400 free entries;
 *   - 0x1e699 `call 72687`: diagnostic log before the first play (reads only). */
#include "anim_effects.h"

int32_t g_animLoop = 1;
int32_t g_animTarget = ANIM_TARGET_PLAYER;
const char* const kAnimPlayOn[4] = {"Me", "Spawned peds", "All nearby peds on foot", 0};
int32_t g_animRadius = 15; /* v0.6 row "Radius (m)": value at 0x11945c is 15 in .data */

typedef struct AnimSlot {
	FxEntity ped;
	uint32_t dict, clip;
	uint16_t ticks;
	uint8_t state, loop;
} AnimSlot;

static AnimSlot s_slots[ANIM_SLOTS];
static FxEntity s_roster[ANIM_SLOTS];
static int s_roster_count;
/* v0.6 keeps the block in static storage as well (0x160620); slot 2 carries its address. */
static uint8_t s_block[ANIM_BLOCK_SIZE];

uint32_t anim_hash(const char* name)
{
	uint32_t h = 0;
	if (!name) return 0;
	for (; *name; ++name) {
		uint32_t c = (uint8_t)*name;
		if (c - 0x41u < 0x1au) c += 0x20;
		h += c;
		h += h << 10;
		h ^= h >> 6;
	}
	h += h << 3;
	h ^= h >> 11;
	h += h << 15;
	return h;
}

static void put32(int offset, uint32_t value)
{
	for (int i = 0; i < 4; ++i) s_block[offset + i] = (uint8_t)(value >> (8 * i));
}

static void build_block(uint32_t dict, uint32_t clip, int loop)
{
	for (int i = 0; i < ANIM_BLOCK_SIZE; ++i) s_block[i] = 0;
	put32(ANIM_BLOCK_DICT, dict);
	put32(ANIM_BLOCK_CLIP, clip);
	put32(ANIM_BLOCK_ONE_A, 0x3f800000u);
	put32(ANIM_BLOCK_ONE_B, 0x3f800000u);
	put32(ANIM_BLOCK_BLEND_A, 0x3e800000u);
	put32(ANIM_BLOCK_BLEND_B, 0x3e800000u);
	put32(ANIM_BLOCK_MINUS1, 0xffffffffu);
	put32(ANIM_BLOCK_LOOP, loop ? 1u : 0u); /* the upper half of the qword stays 0 */
	put32(ANIM_BLOCK_BLEND_C, 0x3e800000u);
}

/* One-slot dictionary natives; the result is `(byte)out[0] & 1` (v0.6 FUN_0015d01a: `return (byte)local_48[0] & 1`).
 * v0.6's generic wrapper passes the hash plus a zero slot (`FUN_0015b9cf(param_1,&local_28,2,local_48)`); the four
 * handlers read slot 0 only (`mov rax,[rbx] ; mov ecx,[rax]`), so this passes the 1 slot shapes.json lists. */
static int dict_native(uintptr_t handler, uint32_t dict)
{
	uint64_t args[1] = {dict};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(handler, args, 1, out);
	return (int)(out[0] & 1);
}

static int same(FxEntity a, FxEntity b) { return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1]; }

static AnimSlot* find(FxEntity ped)
{
	for (int i = 0; i < ANIM_SLOTS; ++i)
		if (s_slots[i].state != ANIM_FREE && same(s_slots[i].ped, ped)) return &s_slots[i];
	return 0;
}

static int dict_users(uint32_t dict)
{
	int n = 0;
	for (int i = 0; i < ANIM_SLOTS; ++i)
		if (s_slots[i].state != ANIM_FREE && s_slots[i].dict == dict) ++n;
	return n;
}

/* Frees the slot and drops the dictionary with its last user: v0.6 FUN_0016ba65 `FUN_0015d01a(0x6cd0d30, dict)`. */
static void release(AnimSlot* slot)
{
	uint32_t dict = slot->dict;
	slot->state = ANIM_FREE;
	if (!dict_users(dict)) dict_native(ANIM_NATIVE_REMOVE_DICT, dict);
}

int anim_effects_play(FxEntity target, const char* dict, const char* clip, int loop)
{
	uint32_t dict_hash = anim_hash(dict);
	if (!fx_valid(target) || !dict_hash) return 0;
	anim_effects_stop(target);
	AnimSlot* slot = 0;
	for (int i = 0; i < ANIM_SLOTS && !slot; ++i)
		if (s_slots[i].state == ANIM_FREE) slot = &s_slots[i];
	if (!slot) return 0;
	/* v0.6 FUN_00171949: `iVar2 = FUN_0015d01a(0x6cd1830,param_1); ... if (iVar2 == 0) { uStackY_60 = 6; }` (refuse),
	 * otherwise `FUN_0015d01a(0x6cd12e0,uVar5); ... DAT_00251b40 = 1;` (request, state "loading"). */
	if (!dict_native(ANIM_NATIVE_DICT_EXISTS, dict_hash)) return 0;
	if (!dict_users(dict_hash)) dict_native(ANIM_NATIVE_REQUEST_DICT, dict_hash);
	slot->ped = target;
	slot->dict = dict_hash;
	slot->clip = anim_hash(clip);
	slot->ticks = 0;
	slot->loop = loop ? 1 : 0;
	slot->state = ANIM_LOADING;
	return 1;
}

int anim_effects_stop(FxEntity target)
{
	AnimSlot* slot = find(target);
	if (!slot) return 0;
	if (slot->state == ANIM_PLAYING && fx_valid(slot->ped)) {
		/* v0.6 FUN_0018d711: `local_48 = vpmovzxdq(dict, clip); local_58 = ped; local_38 = 0x3e800000;
		 * FUN_0015b9cf(0x6d1d1c0,&local_58,5,local_28);` = ped (2 slots), dict, clip, blend 0.25. */
		uint64_t args[5] = {slot->ped.slot[0], slot->ped.slot[1], slot->dict, slot->clip, fx_float(0.25f)};
		fx_native(ANIM_NATIVE_STOP_TASK, args, 5, 0);
	}
	release(slot);
	return 1;
}

int anim_effects_stop_all(void)
{
	int n = 0;
	for (int i = 0; i < ANIM_SLOTS; ++i)
		if (s_slots[i].state != ANIM_FREE) n += anim_effects_stop(s_slots[i].ped);
	return n;
}

static void tick_loading(AnimSlot* slot)
{
	/* v0.6 0x1e90d: `mov esi,[0x151b58] ; mov edi,0x6cd1940 ; call 5d01a ; test eax,eax ; je 1eab6`
	 * and 0x1eab6: `mov eax,[0x151b48] ; lea ecx,[rax+0x1] ; mov [0x151b48],ecx ; cmp eax,0x12c ; jl 1f055`,
	 * else cleanup (`call 6ba65`): the request dies on the poll that finds the counter at 300. */
	if (!fx_valid(slot->ped)) {
		release(slot);
		return;
	}
	if (!dict_native(ANIM_NATIVE_DICT_LOADED, slot->dict)) {
		if (slot->ticks++ >= ANIM_LOAD_TICKS) release(slot);
		return;
	}
	/* v0.6 0x1eb86: `mov edi,[0x151b58] ; lea rsi,[0x151b5c] ; call 72ea3 ; test eax,eax ; je 1f048` (no play). */
	uint32_t clip = slot->clip;
	if (!anim_clip_resolve(slot->dict, &clip) || !clip) {
		release(slot);
		return;
	}
	slot->clip = clip;
	build_block(slot->dict, clip, slot->loop);
	/* v0.6 0x1e69e: `vmovdqa xmm0,[r15] ; mov edi,0x6d3e140 ; lea rsi,[rsp+0xc0] ; vmovdqa [rsp+0xc0],xmm0 ;
	 * mov QWORD PTR [rsp+0xd0],r13 ; push 0x3 ; pop rdx ; call 5b9cf` = ped (2 slots) + block address, 3 slots. */
	uint64_t args[3] = {slot->ped.slot[0], slot->ped.slot[1], (uint64_t)(uintptr_t)s_block};
	fx_native(ANIM_NATIVE_TASK_PLAY, args, 3, 0);
	slot->ticks = 0;
	slot->state = ANIM_PLAYING;
}

/* A one-shot clip ends by itself: give its dictionary back once the game no longer plays it. Looping targets are
 * left alone until stop. v0.6 FUN_0016b5be / FUN_0019a193: `local_28 = dict; local_20 = clip; local_18 = 1;
 * FUN_0015b9cf(0x6b63630,local_38,5,local_58); ... (byte)local_58[0] & 1`. */
static void tick_playing(AnimSlot* slot)
{
	if (!fx_valid(slot->ped)) {
		release(slot);
		return;
	}
	if (slot->loop || ++slot->ticks < 60 || slot->ticks % 30) return;
	uint64_t args[5] = {slot->ped.slot[0], slot->ped.slot[1], slot->dict, slot->clip, 1};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(ANIM_NATIVE_IS_PLAYING, args, 5, out);
	if (!(out[0] & 1)) release(slot);
}

void anim_effects_tick(void)
{
	for (int i = 0; i < ANIM_SLOTS; ++i) {
		if (s_slots[i].state == ANIM_LOADING)
			tick_loading(&s_slots[i]);
		else if (s_slots[i].state == ANIM_PLAYING)
			tick_playing(&s_slots[i]);
	}
}

void anim_effects_set_roster(const FxEntity* peds, int count)
{
	s_roster_count = 0;
	for (int i = 0; peds && i < count && s_roster_count < ANIM_SLOTS; ++i)
		if (fx_valid(peds[i])) s_roster[s_roster_count++] = peds[i];
}

/* v0.6 0x1edd1 / FUN_00172f7e: `local_c8 = 0; FUN_0015b9cf(0x6aeeb50,&local_d8,3,local_b8);
 * if (local_b8._8_8_ != 0 || local_b8._0_8_ != 0) goto skip` = peds in a vehicle are left out. */
static int on_foot(FxEntity ped)
{
	uint64_t args[3] = {ped.slot[0], ped.slot[1], 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(ANIM_NATIVE_PED_VEHICLE, args, 3, out);
	return !(out[0] | out[1]);
}

static int play_preset(const AnimPreset* preset, int target_mode)
{
	FxEntity peds[ANIM_SLOTS];
	int count = 0;
	if (target_mode == ANIM_TARGET_PLAYER) {
		count = fx_player(&peds[0]) ? 1 : 0;
	} else if (target_mode == ANIM_TARGET_ROSTER) {
		for (; count < s_roster_count; ++count) peds[count] = s_roster[count];
	} else if (target_mode == ANIM_TARGET_NEARBY) {
		FxEntity around[ANIM_SLOTS];
		int n = fx_nearby_peds((float)g_animRadius, around, ANIM_SLOTS);
		for (int i = 0; i < n; ++i)
			if (on_foot(around[i])) peds[count++] = around[i];
	}
	int accepted = 0;
	/* v0.6 0x1cd97: `shl r15,0x4 ; lea rax,[0xbda30] ; xor esi,esi ; xor edx,edx ; mov edi,[r15+rax-0x100] ;
	 * call 71805` = dictionary key of the record, clip 0, not facial. */
	for (int i = 0; i < count; ++i) accepted += anim_effects_play(peds[i], preset->dict, 0, g_animLoop);
	return accepted;
}

int anim_effects_quick(int group, int row, int target_mode)
{
	if (group < 0 || group >= ANIM_PRESET_GROUPS || row < 0) return 0;
	int index = kAnimPresetStart[group] + row;
	if (index >= kAnimPresetStart[group + 1]) return 0;
	int accepted = play_preset(&kAnimPresets[index], target_mode);
	if (accepted)
		fx_sound_ok();
	else
		fx_sound_fail();
	return accepted;
}

int anim_effects_action(int32_t page, uint8_t action, int32_t arg)
{
	(void)page;
	if (action != ANIM_ACTION) return 0;
	if (arg == ANIM_ARG_STOP) {
		anim_effects_stop_all();
		fx_sound_ok();
		return 1;
	}
	/* v0.6 0x1cd8a: `lea eax,[r15-0x10] ; cmp eax,0x42 ; ja 1cee7` = args 16..82 are the 67 Quick records. */
	if (arg < ANIM_ARG_QUICK0 || arg >= ANIM_ARG_QUICK0 + ANIM_PRESET_COUNT) return 0;
	for (int i = 0; i < ANIM_PRESET_COUNT; ++i) {
		if (kAnimPresets[i].v06_index != arg - ANIM_ARG_QUICK0) continue;
		int accepted = play_preset(&kAnimPresets[i], g_animTarget);
		if (accepted)
			fx_sound_ok();
		else
			fx_sound_fail();
		return accepted > 0;
	}
	return 0;
}

int anim_effects_state(FxEntity target)
{
	AnimSlot* slot = find(target);
	return slot ? slot->state : ANIM_FREE;
}

int anim_effects_active(void)
{
	int n = 0;
	for (int i = 0; i < ANIM_SLOTS; ++i) n += s_slots[i].state != ANIM_FREE;
	return n;
}
