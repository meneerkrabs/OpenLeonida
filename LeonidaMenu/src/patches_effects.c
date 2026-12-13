#include "patches_effects.h"
#include "patches_sites.h"
#include "patches_menu.h"
#include "fx.h"

/*
 * Three VI-Patches rows as live code patches, in the style of visual.c: the bytes are the
 * v0.6 loader's (LeonidaLoader_v0.6.elf, VP_noblur / VP_uncensored / VP_fps40, see
 * patches_sites.h), every address was checked against eboot 01.002.001 (the original bytes
 * below are what the file holds at those addresses), and nothing is written while a site holds
 * bytes that are neither set.
 *
 * No Motion Blur: both sites are `call 0x3ced9f0` followed by `vmovss [rip+disp32],xmm0`, the
 * two places the game stores the motion-blur strength.  VI-Patch replaces the call with
 * `vxorps xmm0,xmm0,xmm0 ; nop`, so 0.0f is stored.
 *   site 0x3cec232: the whole call sits in the aligned word 0x3cec230, so one 8-byte store
 *                   installs the VI-Patch bytes verbatim.
 *   site 0x3cec0ef: here the opcode byte is the last byte of the word 0x3cec0e8, in front of
 *                   it the 7-byte `seta [rip+..]` that must stay.  No byte order turns
 *                   `e8 xx xx xx xx` into `c5 f8 57 c0 90` through coherent intermediate code
 *                   (every partial state is either #UD or a call to an unmapped address), so
 *                   only the displacement is swapped, with one aligned dword store: the call
 *                   then goes to 0x5c3bcf, the eboot's own `vxorps xmm0,xmm0,xmm0 ; ret`
 *                   (a 0.0f getter), which zeroes xmm0 exactly like VI-Patch's inline bytes.
 *                   Two dword values, one atomic store either way: there is no intermediate.
 * Uncensored: `mov ecx,edi ; or ecx,0x1000` becomes `movzx ecx,dil ; or ch,0x10 ; nop`
 * (the dword flags keep bit 12 and lose bits 8..31 of edi).  Both dwords are 4-byte aligned;
 * the low one is written first so the intermediate is `movzx ecx,dil ; or ecx,0x1000`.
 * 40 FPS: two imm8 bytes 0xff -> 0x03 (VP_fps40), each a single-byte store.
 */

/* Same order as patches_sites[]; only the first `size` bytes are compared and written, the
   rest of the 8-byte block is carried over unchanged. */
static const uint8_t site_original[PATCH_SITE_COUNT][8] = {
	{0xd4, 0x08, 0xe8, 0xb9, 0x17, 0x00, 0x00, 0xc5}, /* 0x3cec230 */
	{0xfc, 0x18, 0x00, 0x00, 0xc5, 0xfa, 0x11, 0x05}, /* 0x3cec0f0 */
	{0x04, 0xe7, 0xf6, 0x01, 0x89, 0xf9, 0x81, 0xc9}, /* 0x887b8a0 */
	{0x05, 0xaa, 0x7c, 0x84, 0x0a, 0xff, 0x3d, 0xe8}, /* 0x4373e58 */
	{0xc6, 0x05, 0x39, 0x8f, 0x6e, 0x0a, 0xff, 0xc5}, /* 0x44d2bc8 */
};
static const uint8_t site_patched[PATCH_SITE_COUNT][8] = {
	{0xd4, 0x08, 0xc5, 0xf8, 0x57, 0xc0, 0x90, 0xc5}, /* vxorps xmm0,xmm0,xmm0 ; nop */
	{0xdb, 0x7a, 0x8d, 0xfc, 0xc5, 0xfa, 0x11, 0x05}, /* call 0x5c3bcf (vxorps ; ret) */
	{0x04, 0xe7, 0xf6, 0x01, 0x40, 0x0f, 0xb6, 0xcf}, /* movzx ecx,dil */
	{0x05, 0xaa, 0x7c, 0x84, 0x0a, 0x03, 0x3d, 0xe8}, /* 0x03 */
	{0xc6, 0x05, 0x39, 0x8f, 0x6e, 0x0a, 0x03, 0xc5}, /* 0x03 */
};
/* The high dword of the uncensored pair lives in the next block (0x887b8a8). */
static const uint8_t uncensored_high_original[4] = {0x00, 0x10, 0x00, 0x00}; /* or ecx,0x1000 */
static const uint8_t uncensored_high_patched[4] = {0x80, 0xcd, 0x10, 0x90};   /* or ch,0x10 ; nop */

static uint8_t* (*map_block)(uint32_t block);
static int (*ready)(void);

static uint32_t block_of(uint32_t site)
{
	return site & ~UINT32_C(7);
}

static unsigned index_of(uint32_t site)
{
	return site & 7;
}

static uint32_t read32(const uint8_t* p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void store32(volatile uint32_t* p, uint32_t v)
{
	*p = v;
}

static int bytes_equal(const uint8_t* mem, const uint8_t* want, unsigned n)
{
	for (unsigned i = 0; i < n; ++i)
		if (mem[i] != want[i]) return 0;
	return 1;
}

/* The uncensored pair's high dword, through the mapper (next block). */
static uint8_t* uncensored_high(void)
{
	return map_block(block_of(PATCHES_RVA(0x0887b8a4)) + 8);
}

static int site_state(const PatchSite* s, int i, int* patched, int* original)
{
	uint8_t* mem = map_block(block_of(s->site));
	if (!mem) return 0;
	unsigned index = index_of(s->site);
	const uint8_t* m = mem + index; /* the byte arrays are block-relative, like the memory */
	*patched = bytes_equal(m, site_patched[i] + index, s->size);
	*original = bytes_equal(m, site_original[i] + index, s->size);
	/* Check unchanged surrounding bytes too: they identify the instruction containing an imm8,
	   and are part of the full aligned store for CALL8. */
	for (unsigned b = 0; b < 8; ++b)
		if (b - index >= s->size && mem[b] != site_original[i][b]) return 0;
	if (s->plan == SITE_PLAN_CALDISP) {
		/* v0.6 VP_noblur checks the SETA and CALL opcode; our rel32 also needs the
		   verified eboot target (runtime 0x5c3bcf, confirmed with tools/gamedis.py). */
		const uint8_t* op = map_block(block_of(s->offset));
		const uint8_t* getter_lo = map_block(PATCHES_RVA(0x005c3bc8));
		const uint8_t* getter_hi = map_block(PATCHES_RVA(0x005c3bd0));
		const uint8_t expect_op[8] = {0x0f,0x97,0x05,0x25,0x03,0xd4,0x08,0xe8};
		const uint8_t expect_hi[4] = {0xf8,0x57,0xc0,0xc3};
		if (!op || !getter_lo || !getter_hi || !bytes_equal(op, expect_op, 8) ||
		    getter_lo[7] != 0xc5 || !bytes_equal(getter_hi, expect_hi, 4)) return 0;
	}
	if (s->patch == PATCH_UNCENSORED) {
		uint8_t* high = uncensored_high();
		if (!high) return 0;
		*patched = *patched && bytes_equal(high, uncensored_high_patched, 4);
		*original = *original && bytes_equal(high, uncensored_high_original, 4);
	}
	return 1;
}

int patches_effects_state(int patch)
{
	int seen_patched = 0, seen_original = 0;
	for (int i = 0; i < PATCH_SITE_COUNT; ++i) {
		const PatchSite* s = &patches_sites[i];
		if (s->patch != patch) continue;
		int p, o;
		if (!site_state(s, i, &p, &o)) return -1;
		if (!p && !o) return -1;
		if (p)
			seen_patched = 1;
		else
			seen_original = 1;
	}
	if (seen_patched && seen_original) return -1;
	return seen_patched;
}

/* Write the 5 bytes of a CALL8 site with one aligned 8-byte store. */
static void apply_call8(const PatchSite* s, int i, int on)
{
	volatile uint64_t* word = (volatile uint64_t*)map_block(block_of(s->site));
	uint64_t value = 0;
	for (unsigned b = 0; b < 8; ++b) {
		uint8_t byte = (unsigned)(b - index_of(s->site)) < s->size
		                   ? (on ? site_patched : site_original)[i][b]
		                   : site_original[i][b];
		value |= (uint64_t)byte << (b * 8);
	}
	*word = value;
}

static void apply_pair(const PatchSite* s, int on)
{
	volatile uint32_t* low = (volatile uint32_t*)(map_block(block_of(s->site)) + index_of(s->site));
	volatile uint32_t* high = (volatile uint32_t*)uncensored_high();
	uint32_t lo_on = read32(site_patched[2] + 4), lo_off = read32(site_original[2] + 4);
	uint32_t hi_on = read32(uncensored_high_patched), hi_off = read32(uncensored_high_original);
	if (on) {
		store32(low, lo_on);  /* movzx ecx,dil ; or ecx,0x1000 */
		store32(high, hi_on); /* movzx ecx,dil ; or ch,0x10 ; nop */
	} else {
		store32(high, hi_off); /* movzx ecx,dil ; or ecx,0x1000 */
		store32(low, lo_off);  /* mov ecx,edi ; or ecx,0x1000 */
	}
	(void)s;
}

static void apply_site(const PatchSite* s, int i, int on)
{
	uint8_t* mem = map_block(block_of(s->site));
	switch (s->plan) {
	case SITE_PLAN_CALL8: apply_call8(s, i, on); break;
	case SITE_PLAN_CALDISP:
		store32((volatile uint32_t*)mem, read32((on ? site_patched : site_original)[i]));
		break;
	case SITE_PLAN_PAIR_LO: apply_pair(s, on); break;
	case SITE_PLAN_BYTE: mem[index_of(s->site)] = (on ? site_patched : site_original)[i][index_of(s->site)]; break;
	}
}

/* v0.6 menu ELF vaddrs 0x12b1d..0x12c2b and 0x6c241. These are native calls,
 * not text patches. Eboot 0x6f1d160's ordinary path only reads ctx.result
 * (0x6f1d231), not ctx.args: shapes.json counted the hash-registration path
 * at 0x6f1d24a (negative argc), which fx_native never enters. */
static void first_person_tick(void)
{
	static unsigned phase;
	static int initial = -1, enabled, have_ped, in_vehicle = 1;
	if (!g_patchesFirstPerson && initial < 0) {
		phase = 0;
		in_vehicle = 1;
		return;
	}
	if (++phase == 30) phase = 0;
	if (g_patchesFirstPerson && phase % 3 == 0) {
		FxEntity ped;
		have_ped = fx_player(&ped); /* v0.6 0x12b1d */
		in_vehicle = 1;
		if (have_ped) {
			uint64_t args[] = {ped.slot[0], ped.slot[1], 0};
			uint64_t out[4];
			fx_native(0x6eeeb50, args, 3, out); /* 0x12b42; native_handlers.tsv:5942 */
			in_vehicle = (out[0] | out[1]) != 0;
		}
	}
	if (phase % 10 != 3) return;
	if (!g_patchesFirstPerson) {
		if (initial == 0 && enabled) {
			uint64_t arg = 0;
			fx_native(0x6f189b0, &arg, 1, 0); /* 0x12c26 -> 0x6c241 */
		}
		initial = -1;
		enabled = 0;
		return;
	}
	if (!have_ped) return;
	uint64_t out[4];
	fx_native(0x6f1d160, 0, 0, out); /* 0x12bb1; native_handlers.tsv:2798 */
	int current = out[0] & 1;
	if (initial < 0) initial = current;
	if (current || in_vehicle) return;
	fx_native(0x6f1c8b0, 0, 0, out); /* 0x12c04; native_handlers.tsv:4728 */
	if (out[0] & 1) {
		uint64_t arg = 1;
		fx_native(0x6f189b0, &arg, 1, 0); /* 0x12c11 -> 0x6c241; tsv:6443 */
		enabled = 1;
	}
}

/* v0.6 menu: 0x47e27 snapshots the four dwords at .rodata 0xd4040;
 * 0x47e39 snapshots the byte; 0x47ea8/0x47f26 write it on transitions;
 * 0x47f07 rewrites the dwords each tick using .data 0x115b10 (zero = saved).
 * All five addresses are in writable PT_LOAD segments of 01.002.001. */
static const uint32_t fps_rva[5] = {
	PATCHES_RVA(0xe086f00), PATCHES_RVA(0xe7be220),
	PATCHES_RVA(0xafab49c), PATCHES_RVA(0xafab4a0), PATCHES_RVA(0xebbbb08)
};
static const uint32_t fps_words[4][4] = {
	{0, 0, 0, 0}, {40, 25000, 0x39aec33e, 0x39aec33e},
	{0, 0, 0x39aec33e, 0x39aec33e}, {60, 16666, 0x39aec33e, 0x39aec33e}
};
static uint8_t* (*map_field)(uint32_t offset);
static int (*fps_ready)(void);
static uint32_t fps_saved[4];
static uint8_t fps_saved_byte;
static unsigned fps_mode;

void patches_effects_init_fps(uint8_t* (*m)(uint32_t), int (*r)(void))
{
	map_field = m;
	fps_ready = r;
}

static int fps_map(uint8_t* dst[5])
{
	for (unsigned i = 0; i < 5; ++i) {
		dst[i] = map_field(fps_rva[i]);
		if (!dst[i] || (i < 4 && ((uintptr_t)dst[i] & 3))) return 0;
	}
	return 1;
}

/* Loader v0.6 main.fs (0x460f10, relocations 0x460f20..0x460f88),
 * main 0xa37c..0xa4db validates four instructions, then 0xa5ad..0xa6eb
 * changes the first three. Full aligned blocks below include verified eboot
 * neighbours. The fourth instruction is a signature only; not a write. */
static const uint32_t fps_driver_rva[6] = {
	PATCHES_RVA(0x4373e50), PATCHES_RVA(0x44d2be0), PATCHES_RVA(0x4373ef0),
	PATCHES_RVA(0x4373ef8), PATCHES_RVA(0x45ec830), PATCHES_RVA(0x45ec838)
};
static const uint8_t fps_driver_stock[6][8] = {
	{0x07,0x8b,0x83,0x1c,0x0e,0x00,0x00,0xc6},
	{0x00,0x41,0x8b,0x86,0x04,0x02,0x00,0x00},
	{0xf9,0xff,0xff,0xc5,0xfa,0x11,0x05,0xa5},
	{0x75,0xc3,0x06,0x0f,0xb6,0x83,0x18,0x0e},
	{0x39,0xc5,0xfa,0x11,0x05,0x67,0xec,0x9b},
	{0x06,0xba,0x08,0x00,0x00,0x00,0x48,0x8b},
};
static const uint8_t fps_driver_patched[3][8] = {
	{0x07,0x8b,0x05,0xa9,0x30,0xd1,0x09,0xc6}, /* 0x4373e51 -> load FPS_VAR */
	{0x00,0x8b,0x05,0x19,0x43,0xbb,0x09,0x90}, /* 0x44d2be1 -> load FPS_VAR; nop */
	{0xf9,0xff,0xff,0xeb,0x06,0x11,0x05,0xa5}, /* 0x4373ef3 -> skip the vmovss */
};

static int fps_driver_map(uint8_t* dst[3], int enabled)
{
	for (unsigned i = 0; i < 6; ++i) {
		uint8_t* p = map_block(fps_driver_rva[i]);
		const uint8_t* expect = enabled && i < 3 ? fps_driver_patched[i] : fps_driver_stock[i];
		if (!p || ((uintptr_t)p & 7) || !bytes_equal(p, expect, 8)) return 0;
		if (i < 3) dst[i] = p;
	}
	return 1;
}

static void fps_driver_apply(uint8_t* const dst[3], int enabled)
{
	for (unsigned i = 0; i < 3; ++i) {
		const uint8_t* bytes = enabled ? fps_driver_patched[i] : fps_driver_stock[i];
		uint64_t word = 0;
		for (unsigned j = 0; j < 8; ++j) word |= (uint64_t)bytes[j] << (8 * j);
		*(volatile uint64_t*)dst[i] = word;
	}
}

static void fps_apply(uint8_t* const dst[5], unsigned mode)
{
	volatile uint8_t* mode_byte = dst[4];
	if (!fps_mode) {
		for (unsigned i = 0; i < 4; ++i) fps_saved[i] = *(volatile uint32_t*)dst[i];
		fps_saved_byte = *mode_byte;
	}
	if (mode && mode != fps_mode)
		*mode_byte = mode == 1 ? 3 : mode == 3 ? 0xff : fps_saved_byte;
	for (unsigned i = 0; i < 4; ++i) {
		uint32_t v = fps_words[mode][i];
		store32((volatile uint32_t*)dst[i], v ? v : fps_saved[i]);
	}
	if (!mode) *mode_byte = fps_saved_byte;
	fps_mode = mode;
}

void patches_effects_init(uint8_t* (*m)(uint32_t block), int (*r)(void))
{
	map_block = m;
	ready = r;
}

void patches_effects_tick(void)
{
	static int32_t applied[PATCH_KIND_COUNT];
	static int32_t previous[PATCH_KIND_COUNT];
	static int state_known;
	first_person_tick();
	if (!map_block || !ready || !ready()) return;
	if (!state_known) {
		state_known = 1;
		for (int kind = 0; kind < PATCH_KIND_COUNT; ++kind) {
			int state = patches_effects_state(kind);
			applied[kind] = state > 0;
			/* Mirror the game into the row: a patch that is already in shows as ON.  The FPS
			   choice keeps 60 FPS / Unlock FPS (they are not "40 FPS applied"). */
			if (applied[kind]) *patches_menu_value(kind) = 1;
			else if (*patches_menu_value(kind) == 1) *patches_menu_value(kind) = 0;
			previous[kind] = *patches_menu_value(kind);
		}
		return;
	}
	unsigned mode = (unsigned)g_patchesFps;
	int use_timing = map_field && fps_ready && fps_ready();
	uint8_t* timing[5];
	int timing_ok = (!mode && !fps_mode) || (use_timing && mode < 4 && fps_map(timing));
	for (int kind = 0; kind < PATCH_KIND_COUNT; ++kind) {
		if (kind == PATCH_FPS_40 && (use_timing || fps_mode)) {
			/* Refuse the entire transition before either the text or data stores. */
			int want = mode == 1;
			int transition = mode != fps_mode || want != applied[kind];
			uint8_t* driver[3];
			if (!timing_ok || (transition &&
			    (patches_effects_state(kind) != applied[kind] || !fps_driver_map(driver, fps_mode != 0))) ||
			    (mode && !fps_mode && (*(volatile uint32_t*)timing[0] - 1u >= 1000u))) {
				if (transition) {
					g_patchesFps = previous[kind];
					fx_sound_fail();
				}
				continue;
			}
			int install = mode && !fps_mode;
			if (!mode && fps_mode) fps_driver_apply(driver, 0);
			if (mode || fps_mode) fps_apply(timing, mode);
			if (install) fps_driver_apply(driver, 1);
			if (want != applied[kind]) {
				for (int i = 0; i < PATCH_SITE_COUNT; ++i)
					if (patches_sites[i].patch == kind) apply_site(&patches_sites[i], i, want);
				applied[kind] = want;
			}
			previous[kind] = g_patchesFps;
			continue;
		}
		int32_t want = patches_menu_want(kind);
		if (want == applied[kind]) {
			previous[kind] = *patches_menu_value(kind);
			continue;
		}
		if (patches_effects_state(kind) != applied[kind]) {
			*patches_menu_value(kind) = previous[kind]; /* put the row back */
			fx_sound_fail();
			continue;
		}
		for (int i = 0; i < PATCH_SITE_COUNT; ++i)
			if (patches_sites[i].patch == kind) apply_site(&patches_sites[i], i, want);
		applied[kind] = want;
		previous[kind] = *patches_menu_value(kind);
	}
}
