/* Player Model Menu (v0.6 p19), game side. See player_model2.h.
 *
 * EVIDENCE. Transcribed from leonida06-menu.elf. Native dispatcher is menu 0x5b9cf (edi = handler,
 * rsi = args, edx = slots, rcx = out); it adds 0x400000 itself, so runtime = immediate + 0x400000.
 * Raw pointer reads (FUN_0015b09c = movq (%rdi),%rax) carry no bias. tools/v06_port.py --verify
 * checks every "v0.6 0x<site>" define below against the immediate at that site.
 *
 * Row map (page Player Model Menu, v0.6 order):
 *   Favorite current model        0x5f0da toggle + 0x5f163 file write. No native in the toggle: it
 *                                 shifts/inserts a u64 hash in the 0xe6-entry array at 0x136ef8
 *                                 (model table 0xea750, stride 12, hash first). BUILT: toggle.
 *                                 BLOCKED: writer 0x5f163 (header word 0x15000331464f4c at 0x136d98,
 *                                 path "/data/leonida/config/outfits.cfg").
 *   Lock outfit                   0x61306 refresh, 0x5f39c engine; flag 0x139b20.
 *   Keep look, allow accessories  0x61306, flag 0x13bf88.   BUILT: the request/snapshot calls
 *                                 (0x619be): open 0x6faefa0 (0 slots), fill 0x6fb2990 (3 slots
 *                                 {ped0, ped1, id}), release 0x6faeea0 (1 slot {id}). BLOCKED:
 *                                 0x5d533 (appearance copy) and 0x61add (mask merge) are menu code.
 *   Keep weapons on model change  0x60d4f: context array 0xc71ee78 (ptr), count u16 at 0xc71ee80,
 *                                 entries of 0x18 bytes, id u32 at +0, type u16 at +0x10 == 1,
 *                                 context ptr at +8 -> *ptr; magic 0xa72fa80; fields +0x18..+0x28
 *                                 then 0x60e3a. BUILT: the lookup. BLOCKED: 0x60e3a give engine
 *                                 (same blocker as weapon_inventory2.c row 8).
 *   Animal attack (R2)            gate 0x2d2f5, edge 0x2d322, fire gate 0x2dc1a. BUILT: gate + R2
 *                                 edge + pool check. BLOCKED: target search/task 0x30838.
 *   Use Lucia's / Jason's anims   .text 0x475: mutual exclusion, choice word 0x136448, model table
 *                                 index 0/1 (names at 0xf8de0), 8 info fields (rodata 0xd4460)
 *                                 swapped into the ped info with save/restore. BUILT: all of that
 *                                 given a resolved target info. BLOCKED: 0x5ef7e/0x5efe7 resolver.
 *
 * The scanner tools/v06_port.py only follows dispatcher 0x5c160; every site here goes through
 * 0x5b9cf, so the sites below were read from the disassembly directly.
 */
#include "player_model2.h"

/* ---- natives (runtime = v0.6 immediate + 0x400000) ---- */
#define H_SNAP_OPEN 0x6faefa0u      /* v0.6 0x619d6: 0 slots, out[0] low u16 = id (0xffff none) */
#define H_SNAP_FILL 0x6fb2990u      /* v0.6 0x61a36: 3 slots {ped0, ped1, id}, out[0] bit 0 */
#define H_SNAP_RELEASE 0x6faeea0u   /* v0.6 0x61aa0: 1 slot {id} (also 0x614d6) */
#define H_SNAP_A 0x6fadd30u         /* v0.6 0x5f380: 2 slots (engine 0x5f39c) */
#define H_SNAP_B 0x6faf1d0u         /* v0.6 0x5f937: 2 slots (engine 0x5f39c) */
#define H_SNAP_C 0x6fb1940u         /* v0.6 0x5ff52: 2 slots (engine 0x5f39c) */
#define H_COMPONENT_HAS 0x71791b0u  /* v0.6 0x60d1c: 5 slots {ped0, ped1, id, 0, 0}, out bit 0 */
#define H_PED_RECORD 0x707c390u     /* v0.6 0x6c4: 0 slots, out -> ped record (anim swap) */
#define H_ANIMAL_A 0x6f5e690u       /* v0.6 0x2d1f4: 7 slots (animal species check) */
#define H_ANIMAL_B 0x71293e0u       /* v0.6 0x2d207: 7 slots (animal species check) */
#define H_TASK_A 0x711db30u         /* v0.6 0x30bde: 4 slots {entity0, entity1, 0, 0} (attack task) */
#define H_TASK_B 0x6f5e690u         /* v0.6 0x30c1e: 7 slots (attack task) */
#define H_TASK_C 0x6f5fa60u         /* v0.6 0x30d7e: 3 slots (attack task, xy + float) */

/* ---- game data addresses (no bias) ---- */
#define A_SNAP_POOL 0xb506570u      /* site .text 0x61a14: pool base, id << 7 */
#define A_SCRIPT_CTX_PTR 0xc71ee78u /* site .text 0x60d60 */
#define A_SCRIPT_CTX_CNT 0xc71ee80u /* site .text 0x60d76: u16 count */
#define A_POOL_GUARD 0xdc27100u     /* site .text 0x61d9a */

/* ---- v0.6 constants ---- */
#define K_SNAP_POOL_SHIFT 0x7u       /* 0x61a11 */
#define K_SNAP_COUNT_OFF 0x4cu      /* 0x61a6b: u32 count in the pool object */
#define K_SNAP_PTR_OFF 0x50u        /* 0x61a67: u64 data pointer */
#define K_SNAP_NONE 0xffffu         /* 0x619fa */
#define K_CTX_ID 0x8171d92u         /* site .text 0x60d9e: context id searched in the array */
#define K_CTX_MAGIC 0xa72fa80u      /* site .text 0x60dc9 */
#define K_CTX_STRIDE 0x18u          /* 0x60dbb */
#define K_CTX_CAP 0xfffu            /* 0x60d91 */
#define K_ANIMAL_CLASS 0xf6a70676u  /* site .text 0x2d2dd: info+0x264 value of a non-animal */
#define K_SPECIES_OFF 0x264u        /* 0x2d2dd */
#define K_R2 0x200u                 /* site .text 0x2d328: pad bit word 0x128974 */
#define K_POOL_PAD 0x190u           /* site .text 0x61da9 */
#define K_HASH_LUCIA 0x6b13b6b43f959856ull /* model table 0xea750 entry 0 (names 0xf8de0) */
#define K_HASH_JASON 0xfbf1dae41545b75dull /* entry 1 */
#define K_FAV_HEADER 0x15000331464f4cull /* site .text 0x5f169: first u64 of the favorites file */

const uint16_t kPm2AnimOffsets[PM2_ANIM_FIELDS] = {272, 276, 280, 296, 368, 372, 552, 604}; /* rodata 0xd4460 */

uint64_t g_pm2Fav[PM2_FAV_CAP];
uint32_t g_pm2FavDirty;

/* ---- Row 1 ---- */
int pm2_fav_find(uint64_t hash)
{
	if (!hash) return -1;
	for (int i = 0; i < PM2_FAV_CAP; i++) {
		if (!g_pm2Fav[i]) return -1;
		if (g_pm2Fav[i] == hash) return i;
	}
	return -1;
}

int pm2_fav_first_free(void)
{
	for (int i = 0; i < PM2_FAV_CAP; i++)
		if (!g_pm2Fav[i]) return i;
	return PM2_FAV_CAP;
}

int pm2_fav_toggle(uint64_t hash)
{
	int at = pm2_fav_find(hash);
	if (at < 0) {
		int free_at = pm2_fav_first_free();
		if (free_at > PM2_FAV_CAP - 1) return 0;
		g_pm2Fav[free_at] = hash;
	} else {
		for (int i = at; i < PM2_FAV_CAP - 1; i++) g_pm2Fav[i] = g_pm2Fav[i + 1];
		g_pm2Fav[PM2_FAV_CAP - 1] = 0;   /* 0x5f12f: andq $0, 0x137620 */
	}
	g_pm2FavDirty++;
	return 1;
}

int pm2_fav_save(void) { return PM2_BLOCK_FAV_WRITER; }

/* ---- Rows 2 and 3 ---- */
uint32_t pm2_snapshot_id(const uint64_t out[4]) { return (uint32_t)(out[0] & 0xffffu); }
uintptr_t pm2_snapshot_pool(uint32_t id) { return (uintptr_t)A_SNAP_POOL + ((uintptr_t)(id & 0xffffu) << K_SNAP_POOL_SHIFT); }
int pm2_snapshot_count_ok(uint32_t count) { return count >= 1u && count <= 0xffu; }
int pm2_wardrobe_run(int lock, int keep_look) { (void)lock; (void)keep_look; return PM2_BLOCK_WARDROBE; }

/* ---- Row 4 ---- */
uintptr_t pm2_script_ctx(void)
{
	uint64_t arr = fx_read64(A_SCRIPT_CTX_PTR);
	uint32_t n = arr ? (fx_read32(A_SCRIPT_CTX_CNT) & 0xffffu) : 0;
	if (n > K_CTX_CAP) return 0;
	for (uint32_t i = 0; i < n; i++) {
		uintptr_t e = (uintptr_t)arr + 0x10u + (uintptr_t)i * K_CTX_STRIDE;
		if (fx_read32(e - 0x10u) != K_CTX_ID) continue;
		if ((fx_read32(e) & 0xffffu) != 1u) continue;
		uint64_t holder = fx_read64(e - 8u);
		uint64_t ctx = holder ? fx_read64((uintptr_t)holder) : 0;
		if (!ctx || fx_read64((uintptr_t)ctx) != K_CTX_MAGIC) return 0;
		return (uintptr_t)ctx;
	}
	return 0;
}

int pm2_give_run(int weapon_table_index, int a, int b)
{
	(void)weapon_table_index; (void)a; (void)b;
	return pm2_script_ctx() ? PM2_BLOCK_GIVE_ENGINE : PM2_BLOCK_NONE;
}

/* ---- Row 5 ---- */
int pm2_ptr_ok(uint64_t p) { return p >= 0x10000ull && p < 0x800000000000ull && (p & 7u) == 0; }

static uint64_t ped_info(const FxEntity* ped)
{
	uintptr_t ent = fx_entity_from_handle(ped->slot);
	return ent ? fx_read64(ent + 0x20u) : 0;
}

int pm2_is_animal(const FxEntity* ped)
{
	uint64_t p = ped_info(ped);
	return pm2_ptr_ok(p) && fx_read32((uintptr_t)p + K_SPECIES_OFF) != K_ANIMAL_CLASS;
}

int pm2_animal_enabled(const FxEntity* ped, int toggle)
{
	uint64_t p = ped_info(ped);
	if (!pm2_ptr_ok(p) || fx_read32((uintptr_t)p + K_SPECIES_OFF) == K_ANIMAL_CLASS) return 0;
	return toggle != 0;
}

uint32_t pm2_r2_step(Pm2R2* s, uint32_t pad_bits, int ui_flags, int* latch, uint32_t* raw_edge)
{
	uint32_t raw = pad_bits & K_R2;
	uint32_t gated = ui_flags == 0 ? raw : 0;
	uint32_t pg = s->gated_prev, pr = s->raw_prev;
	uint32_t press, redge;
	s->raw_prev = raw;
	s->gated_prev = gated;
	if (*latch) { *latch = 0; press = K_R2; redge = K_R2; }
	else { press = gated & ~pg; redge = raw & ~pr; }
	if (raw_edge) *raw_edge = redge;
	return press;
}

int pm2_pool_ok(void)
{
	uint64_t p = fx_read64(A_POOL_GUARD);
	if (!p) return 0;
	return K_POOL_PAD + fx_read32((uintptr_t)p + 0x10u) < fx_read32((uintptr_t)p + 0xcu);
}

int pm2_animal_attack_run(const FxEntity* ped, int toggle, uint32_t pad_bits, int ui_flags,
                          Pm2R2* s, int* latch)
{
	int on = pm2_is_animal(ped) && toggle;
	uint32_t press = pm2_r2_step(s, pad_bits, ui_flags, latch, 0);
	if (!on || !press || !pm2_pool_ok()) return 0;
	return PM2_BLOCK_ANIMAL_TASK;
}

/* ---- Rows 6 and 7 ---- */
void pm2_anim_exclusive(int* lucia, int* jason, int prev_choice)
{
	if (*lucia && *jason) {
		if (prev_choice == 2) *jason = 0; else *lucia = 0;
	}
}

int pm2_anim_choice(int lucia, int jason) { return lucia ? 1 : (jason ? 2 : 0); }

int pm2_anim_target(int choice, int ped_ok, int lucia_plays, int jason_plays, int gate_a, int gate_b)
{
	int t = -1;
	if (choice && ped_ok && !gate_a && !gate_b && !lucia_plays) {
		t = choice - 1;
		if (jason_plays) t = -1;
	}
	return t;
}

void pm2_anim_apply(Pm2AnimSwap* s, uintptr_t ped, uintptr_t target_info)
{
	for (int i = 0; i < PM2_ANIM_FIELDS; i++) {
		uintptr_t off = kPm2AnimOffsets[i];
		s->old_val[i] = fx_read32(ped + off);
		s->new_val[i] = fx_read32(target_info + off);
		fx_write32(ped + off, s->new_val[i]);
	}
	s->ped = ped;
}

int pm2_anim_restore(Pm2AnimSwap* s)
{
	int n = 0;
	if (!s->ped) return 0;
	for (int i = 0; i < PM2_ANIM_FIELDS; i++) {
		uintptr_t a = s->ped + kPm2AnimOffsets[i];
		if (fx_read32(a) == s->new_val[i]) { fx_write32(a, s->old_val[i]); n++; }
	}
	s->ped = 0;
	return n;
}
