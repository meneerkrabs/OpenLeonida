/* Fun > Insanity > "Blood & gore" (Open page 63 row 5, v0.6 p211 row 5), game side. See fun_bloodgore.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF disassembly (leonida06-menu.elf): .text 0x34924..0x35110 inside
 * FUN_00130dca, the Fun "fun_act" ticker, the only reader of menu global 0x155cb4 (the choice word of the row:
 * parity/v06/row-metadata.json, p211 struct 0xceb80, Game / No blood / Extra gore). Natives go through the
 * dispatcher 0x5b9cf (edi = game image offset, rsi = args, edx = slots, rcx = out) which adds 0x400000 itself
 * (0x5ba2d), so a handler here is image offset + 0x400000. Game fields, pointer reads and naked calls carry no
 * bias. The ticker opens with FUN_0015c598(&player, &coords) (0x31239: PLAYER_PED_ID + GET_ENTITY_COORDS, a
 * missing player ends it); here that is fx_player + fx_coords.
 *
 * Mode word, 0x34927..0x3493b: the choice when 0..2, otherwise 0.
 *
 * State, all v0.6 words in .bss:
 *   0x155cb8  applied mode
 *   0x155cbc, 0x155cc0   the two saved floats; 0x155cc4, 0x155cc5 the two saved bytes
 *   0x155ccc  ring of 64 ped ids for Extra gore, cursor 0x155dcc
 *   0x155dd0  32 tracked slots of 0x28 bytes: ped object, ped id, handle (2 lanes at +0x10), decal bits at +0x20;
 *             cursor 0x155cc8
 *
 * Per tick:
 *   0x34942  a mode change first undoes the old one. Leaving a non-Game mode restores the four game fields
 *            (0x34951..0x34986). Then every tracked slot is released: a ped that still resolves gets its decals
 *            back per its saved bits (FUN_0016cb0b(i, 0)), the rest only disappear from the table (0x34996..0x349c1).
 *   0x349cd  Game ends here.
 *   0x349d3  the four game fields are rewritten, after saving them (0x34a27..0x34a61), whenever a float
 *            differs from the mode's target (.rodata 0xd47d8: Extra gore 2.0, No blood 0.01, NaN counts as
 *            different) or a byte differs from (mode == 1).
 *   0x34aa9  No blood: a rotating pass over the table, at most 32 slots seen and 4 clears per tick (0x34ac5).
 *            A slot whose ped is gone is dropped (0x34b1e). A ped farther than 45 m horizontally
 *            (.rodata 0xd3688, squared) gets its decals back and is dropped (0x34b63..0x34b6f). The others get
 *            0x6c43c40 {ped} and 0x6c55e90 {ped, 0x11, 0.0} (0x34b87, 0x34bbc).
 *   0x34bdc  every fourth frame (frame & 3 == 0) the ped scan, see scan_pass().
 *
 * The two game bytes 0xdb733f8 and 0xdb733f9 are written with ONE 16-bit store (fx_write16); v0.6 writes them
 * as two byte stores (0x34a79, 0x34a81). Same end state.
 * Known v0.6 edge, kept on purpose: the saved words are only filled by the write block, so restoring after a
 * menu reload that left the fields already at the target writes the untouched (zero) saved words, as v0.6 does.
 */
#include "fun_bloodgore.h"
#include "fx.h"
#include "fun_menu.h"
#include "globals.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_DECAL_STATE 0x703d8f0u /* tsv GET_PED_CONFIG_FLAG; v0.6 0x350c8; 3 slots {ped, flag} -> bit 0 of lane 0 */
#define H_DECAL_SHOW 0x703ee80u  /* tsv SET_PED_CONFIG_FLAG; v0.6 0x6cb7f; 4 slots {ped, flag, BOOL hide} */
#define H_CLEAR 0x7043c40u       /* hash _0x5A5BA7E8701DD98A; v0.6 0x34b87; 2 slots {ped} */
#define H_SET 0x7055e90u         /* hash _0x1033B5D5ADC38651; v0.6 0x34bbc; 4 slots {ped, 0x11, 0.0} */
#define H_EXTRA_GORE 0x6f4f920u  /* hash _0x0C1416C020317316; v0.6 0x35057; 2 slots {ped} */

/* ---- game data addresses and raw functions (no 0x400000 bias: pointer reads and naked calls) ---- */
#define A_LOCAL_PED 0xe0dbcb0u         /* site .text 0x12d50: local ped object pointer (offsets.h GAME_LOCAL_PED_POINTER) */
#define A_ENTITY_STATES 0xb4f6398u     /* site .text 0x6c27d: per-ped state bytes (offsets.h GAME_ENTITY_STATES) */
#define A_PED_POOL 0xe0ece80u          /* site .text 0x5b32a: pool of FUN_0015b322 (offsets.h GAME_PED_POOL) */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5baf5: Entity -> object (offsets.h GAME_ENTITY_FROM_HANDLE) */
#define A_HANDLE_FROM_ENTITY 0xc962f0u /* site .text 0x5ce39: object -> Entity (offsets.h GAME_HANDLE_FROM_ENTITY) */
#define A_PED_BY_ID 0x4226d0u           /* v0.6 .text 0x5c065: ped id -> object, the null test of FUN_0015c049 */
#define A_PED_LIVE 0x897140u            /* v0.6 .text 0x5c09c: ped id -> object, the live test of FUN_0015c049 */
#define A_ROOM_A 0xeb58108u             /* v0.6 .text 0x5c1de: first pool of the handle-room test FUN_0015c1d8 */
#define A_ROOM_B 0xea3a6c0u             /* v0.6 .text 0x5c1e8: second pool of the handle-room test FUN_0015c1d8 */
#define A_FIELD_F0 0xdb733f4u           /* v0.6 .text 0x34959 (store) and 0x349e0 (load): game float field */
#define A_FIELD_F1 0xd1c6644u           /* v0.6 .text 0x3496a (store) and 0x349f9 (load): game float field */
#define A_FIELD_B0 0xdb733f8u           /* v0.6 .text 0x34979 (store) and 0x34a0a (load): game byte field */
#define A_FIELD_B1 0xdb733f9u           /* v0.6 .text 0x34986 (store) and 0x34a1c (load): game byte field */

/* ---- v0.6 constants ---- */
#define K_MODE_GAME 0
#define K_MODE_NO_BLOOD 1
#define K_MODE_GORE 2
#define K_SLOTS 32u              /* 0x34996: cmpq $0x20 and the 0x1f masks at 0x34af5 / 0x34c07 */
#define K_RING 64u               /* 0x34dca: cmpq $0x3f; cursor mask 0x3f at 0x35071 */
#define K_SLOT_CURSOR_MASK 0x1fu /* 0x34af5 */
#define K_CLEAR_BUDGET 4         /* 0x34ac5: pushq $0x4 */
#define K_KEEP2 2025.0f          /* .rodata 0xd3688: 45 m squared, horizontal, inclusive (0x34b5b jbe) */
#define K_SCAN_BUDGET 1          /* 0x34be8: one handle creation per scan */
#define K_SCAN_MASK 3u          /* 0x34bdc: testl $0x3, frame: the scan runs when frame & 3 == 0 */
#define K_ITERATIONS 0x259u      /* 0x34cb1: the loop leaves at 0x259, so 0..0x258: index 0 is the local ped, 1..0x258 the pool slots 0..599 */
#define K_TYPE_PED 3u            /* 0x34ce5: type byte +0x30 */
#define K_DEAD_LOW 5u            /* 0x34d86: state byte 5 or 6 = dead or dying */
#define K_DEAD_SPAN 2u
#define K_SECTOR 32.0f           /* .rodata 0xd3a74: world units per navigation sector */
#define K_CLEAR_TYPE 0x11u       /* 0x34b97: the second argument of H_SET */
#define K_ARCHETYPE 0x20u        /* 0x5c0d5: object +0x20 must be set */
#define K_TYPE_OFFSET 0x30u
#define K_POINTER_FIELD 0x38u    /* 0x5c074: the pointer-like word of FUN_0015c049 */
#define K_POINTER_BIAS 0xffff800000010000ull /* 0x5c078..0x5c086: -0x800000000000 | 0x10000, the wrap test below */
#define K_ROOM_FREE 0x200u       /* 0x5c20d: 0x200 + used < count, in both pools */
/* .rodata 0xd47d8: target floats per mode == 1; .rodata 0xd4d98: scan radius squared per mode == 1 */
static const float kTarget[2] = {2.0f, 0.01f};
static const float kRadius2[2] = {1600.0f, 900.0f};
/* .rodata 0xfbcf4: the three ped config flags of the row, in order (GET_/SET_PED_CONFIG_FLAG ids) */
static const uint64_t kConfigFlags[3] = {39u, 245u, 246u};

typedef struct {
	uintptr_t ped;
	uint32_t id;
	FxEntity handle;
	uint8_t bits;
} Slot;

static int32_t s_applied;    /* v0.6 0x155cb8 */
static float s_saved[2];     /* v0.6 0x155cbc, 0x155cc0 */
static uint8_t s_saved_byte[2]; /* v0.6 0x155cc4, 0x155cc5 */
static Slot s_slot[K_SLOTS]; /* v0.6 0x155dd0 */
static uint32_t s_cursor;    /* v0.6 0x155cc8 */
static uint32_t s_ring[K_RING]; /* v0.6 0x155ccc */
static uint32_t s_ring_cursor;  /* v0.6 0x155dcc */

static float as_float(uint32_t bits)
{
	union {
		uint32_t u;
		float f;
	} v = {.u = bits};
	return v.f;
}

static uint32_t bits_of(float f)
{
	union {
		uint32_t u;
		float f;
	} v = {.f = f};
	return v.u;
}

/* FUN_0015b09c's acceptance test for a game pointer (0x5b09f..0x5b0c3): set, 8-byte aligned, in user space. */
static int pointer_ok(uint64_t p)
{
	return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

/* FUN_0015b09c: the pointer at a game address, 0 when absent or rejected. */
static uintptr_t pointer(uintptr_t addr)
{
	uint64_t p = fx_read64(addr);
	return pointer_ok(p) ? (uintptr_t)p : 0;
}

/* One game byte: fx_read32 reads the dword that starts at `addr`, so the byte is the low one (the second
 * field is unaligned; x86-64 reads it as v0.6's `movb` does). */
static uint8_t read_byte(uintptr_t addr)
{
	return (uint8_t)fx_read32(addr);
}

/* The two adjacent game bytes in one 16-bit store (v0.6: two byte stores). */
static void write_bytes(uint8_t b0, uint8_t b1)
{
	fx_write16(A_FIELD_B0, (uint16_t)(b0 | ((uint16_t)b1 << 8)));
}

/* FUN_0015b322 (0x5b322): slot `index` of the ped pool, 0 when the pool is absent or the slot is not live. */
static uintptr_t ped_at(uintptr_t pool, uint32_t index)
{
	if (!pool) return 0;
	uint32_t capacity = fx_read32(pool + 0x0c);
	if (index >= capacity) return 0;
	uintptr_t slots = fx_read64(pool + 0x20);
	if (!pointer_ok(slots)) return 0;
	if (~fx_read32(slots + (uintptr_t)index * 4u) & 0x1ffffu) return 0;
	uintptr_t base = fx_read64(pool);
	if (!base) return 0;
	return base + (uintptr_t)fx_read32(pool + 8) * index;
}

/* World point of a ped object: sector term on x/y (0x34cf7..0x34d1a), plain z from +0x78 (0x34d20). */
static void ped_point(uintptr_t ped, float* x, float* y, float* z)
{
	int32_t cells = (int32_t)fx_read32(ped + 0x7c); /* int16 +0x7c, int16 +0x7e */
	*x = as_float(fx_read32(ped + 0x70)) + K_SECTOR * (float)(int16_t)(cells & 0xffff);
	*y = as_float(fx_read32(ped + 0x74)) + K_SECTOR * (float)(int16_t)((uint32_t)cells >> 16);
	*z = as_float(fx_read32(ped + 0x78));
}

/* FUN_0015bae8 (0x5bae8): the object of a handle, 0 for a zero or unknown handle. */
static uintptr_t object_of(FxEntity handle)
{
	uint64_t a[1] = {(uintptr_t)&handle};
	return (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, a, 1);
}

/* FUN_0015c1d8 (0x5c1d8): both handle pools have 0x200 slots of room. */
static int room_left(void)
{
	uintptr_t a = pointer(A_ROOM_A);
	uintptr_t b = pointer(A_ROOM_B);
	if (!a || !b) return 0;
	if (fx_read32(a + 0x10) + K_ROOM_FREE >= fx_read32(a + 0x0c)) return 0;
	return fx_read32(b + 0x10) + K_ROOM_FREE < fx_read32(b + 0x0c);
}

/* FUN_0015c0bb (0x5c0bb): the handle of a ped object. The plain lookup (flag 0) comes first; a ped without
 * one is only given a handle (flag 1) while the creation budget is positive and both pools have room,
 * and a ped must then be known to game 0x4226d0. Returns 1 when the handle is usable. */
static int handle_for(uintptr_t ped, FxEntity* out, int32_t* budget)
{
	FxEntity h = {{0, 0}};
	*out = h;
	if (!ped || !fx_read64(ped + K_ARCHETYPE)) return 0;
	uint64_t a[3] = {ped, (uintptr_t)&h, 0};
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	if (h.slot[0] || h.slot[1]) {
		*out = h;
		return 1;
	}
	if (*budget <= 0) return 0; /* 0x5c10e */
	if (!room_left()) return 0;
	if ((fx_read32(ped + K_TYPE_OFFSET) & 0xffu) == K_TYPE_PED) { /* 0x5c11e..0x5c136: only a ped is checked */
		uint64_t id[1] = {fx_read32(ped + 0x9c)};
		if (!fx_call(A_PED_BY_ID, id, 1)) return 0;
	}
	--*budget;
	a[2] = 1;
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	*out = h;
	return (h.slot[0] || h.slot[1]) != 0;
}

/* FUN_0015c049 (0x5c049): a ped object that is alive and may be handled. */
static int live_ped(uintptr_t ped)
{
	if ((fx_read32(ped + K_TYPE_OFFSET) & 0xffu) != K_TYPE_PED) return 0;
	uint32_t id = fx_read32(ped + 0x9c);
	uint64_t a[1] = {id};
	if (!fx_call(A_PED_BY_ID, a, 1)) return 0;
	/* 0x5c074..0x5c098: the word must be 8-byte aligned and (word + K_POINTER_BIAS) must not have wrapped
	 * below K_POINTER_BIAS (`leaq; cmpq %rcx, %rdx; setb`), which rejects 0x7ffffffffff0000 and everything
	 * above it. There is no lower bound: a zero word passes. */
	uint64_t word = fx_read64(ped + K_POINTER_FIELD);
	if (word & 7u) return 0;
	if (word + K_POINTER_BIAS < K_POINTER_BIAS) return 0;
	return fx_call(A_PED_LIVE, a, 1) != 0;
}

/* FUN_0016cac7 (0x6cac7): slot i still tracks the same living ped. */
static int slot_valid(unsigned i)
{
	uintptr_t obj = object_of(s_slot[i].handle);
	return obj && obj == s_slot[i].ped && fx_read32(obj + 0x9c) == s_slot[i].id;
}

/* FUN_0016cb0b (0x6cb0b): the three decal types of slot i. hide = 1 hides all three, hide = 0 restores
 * the ones the ped carried when it was tracked. */
static void decal_show(unsigned i, int hide)
{
	for (unsigned t = 0; t < 3; ++t) {
		uint64_t flag = 1;
		if (!hide) flag = (uint64_t)((s_slot[i].bits >> t) & 1u);
		const uint64_t args[] = {s_slot[i].handle.slot[0], s_slot[i].handle.slot[1], kConfigFlags[t], flag};
		fx_native(H_DECAL_SHOW, args, 4, 0); /* 0x6cb92 */
	}
}

/* 0x34951..0x34986 and 0x34a27..0x34a81: the four game fields. */
static void fields_save(void)
{
	s_saved[0] = as_float(fx_read32(A_FIELD_F0));
	s_saved[1] = as_float(fx_read32(A_FIELD_F1));
	s_saved_byte[0] = read_byte(A_FIELD_B0);
	s_saved_byte[1] = read_byte(A_FIELD_B1);
}

static void fields_restore(void)
{
	fx_write32(A_FIELD_F0, bits_of(s_saved[0]));
	fx_write32(A_FIELD_F1, bits_of(s_saved[1]));
	write_bytes(s_saved_byte[0], s_saved_byte[1]);
}

static void fields_set(float target, uint8_t flag)
{
	fx_write32(A_FIELD_F1, bits_of(target));
	fx_write32(A_FIELD_F0, bits_of(target));
	write_bytes(flag, flag);
}

/* 0x34aaf..0x34bd7: the rotating clear pass of No blood. */
static void clear_pass(const FxVec3* origin)
{
	int32_t budget = K_CLEAR_BUDGET;
	for (unsigned n = 0; n < K_SLOTS && budget > 0; ++n) {
		unsigned i = s_cursor++ & K_SLOT_CURSOR_MASK;
		if (!s_slot[i].ped) continue;
		if (!slot_valid(i)) {
			s_slot[i].ped = 0; /* 0x34b6f: gone, nothing to give back */
			continue;
		}
		float x, y, z;
		ped_point(s_slot[i].ped, &x, &y, &z);
		float dx = x - origin->x, dy = y - origin->y;
		if (dx * dx + dy * dy > K_KEEP2) {
			decal_show(i, 0); /* 0x34b65: out of reach, give the decals back */
			s_slot[i].ped = 0;
			continue;
		}
		--budget;
		const FxEntity e = s_slot[i].handle;
		fx_native(H_CLEAR, e.slot, 2, 0); /* 0x34bb7 */
		const uint64_t args[] = {e.slot[0], e.slot[1], K_CLEAR_TYPE, fx_float(0.0f)};
		fx_native(H_SET, args, 4, 0); /* 0x34bca */
	}
}

/* 0x35024..0x35107: a freshly found ped enters the table (No blood) or gets its blood call (Extra gore). */
static void register_ped(int32_t mode, int free_slot, uintptr_t ped, uint32_t id, FxEntity handle)
{
	if (mode == K_MODE_GORE) {
		fx_native(H_EXTRA_GORE, handle.slot, 2, 0); /* 0x3505c */
		s_ring[s_ring_cursor++ & (K_RING - 1u)] = id;
		return;
	}
	Slot* s = &s_slot[free_slot];
	s->ped = ped;
	s->id = id;
	s->handle = handle;
	s->bits = 0;
	for (unsigned t = 0; t < 3; ++t) {
		const uint64_t args[] = {handle.slot[0], handle.slot[1], kConfigFlags[t]};
		uint64_t out[4] = {0, 0, 0, 0};
		fx_native(H_DECAL_STATE, args, 3, out); /* 0x350e5 */
		s->bits |= (uint8_t)((out[0] & 1u) << t);
	}
	decal_show((unsigned)free_slot, 1); /* 0x35107: FUN_0016cb0b(free, 1) */
}

/* 0x34be8..0x34e1f: the ped scan of every fourth frame. Index 0 is the player's own ped object; 1..0x258 are
 * the pool slots 0..599 (FUN_0015b322), where that same object is skipped a second time (0x34cef..0x34cf1). */
static void scan_pass(int32_t mode, uintptr_t local, uintptr_t states, const FxVec3* origin)
{
	int free_slot = -1;
	if (mode == K_MODE_NO_BLOOD) { /* 0x34c01..0x34c22: the first empty slot */
		for (unsigned i = 0; i < K_SLOTS && free_slot < 0; ++i)
			if (!s_slot[i].ped) free_slot = (int)i;
	}
	if (free_slot < 0 && mode != K_MODE_GORE) return; /* 0x34c5d */
	float radius2 = kRadius2[mode == K_MODE_NO_BLOOD];
	int32_t budget = K_SCAN_BUDGET;
	uintptr_t pool = pointer(A_PED_POOL);
	for (uint32_t i = 0; i < K_ITERATIONS; ++i) {
		uintptr_t ped = i ? ped_at(pool, i - 1) : local;
		if (!ped) continue;
		if (i && ped == local) continue;
		if ((fx_read32(ped + K_TYPE_OFFSET) & 0xffu) != K_TYPE_PED) continue;
		float x, y, z;
		ped_point(ped, &x, &y, &z);
		float dx = x - origin->x, dy = y - origin->y, dz = z - origin->z;
		if (dx * dx + dy * dy + dz * dz > radius2) continue; /* 0x34d3d: ja */
		uint32_t id = fx_read32(ped + 0x9c);
		if (!live_ped(ped)) continue;
		if (mode == K_MODE_GORE) {
			if (!states) continue;
			if ((uint8_t)(fx_read32(states + (uintptr_t)(id & 0x1ffffu)) - K_DEAD_LOW) > (K_DEAD_SPAN - 1u)) continue;
		}
		int fresh = 1;
		if (mode == K_MODE_NO_BLOOD) {
			for (unsigned s = 0; s < K_SLOTS && fresh; ++s)
				fresh = s_slot[s].ped != ped || s_slot[s].id != id;
		} else {
			for (unsigned r = 0; r < K_RING && fresh; ++r) fresh = s_ring[r] != id;
		}
		if (!fresh) continue;
		FxEntity handle;
		if (handle_for(ped, &handle, &budget)) {
			register_ped(mode, free_slot, ped, id, handle);
			return;
		}
		if (budget == 0) return; /* 0x34e0f */
	}
}

void fun_bloodgore_tick(void)
{
	int32_t want = g_funBloodGore;
	if (!(want >= 0 && want < 3)) want = K_MODE_GAME; /* 0x34927..0x3493b */
	if (want != s_applied) {
		if (s_applied != 0) fields_restore(); /* 0x3494d */
		for (unsigned i = 0; i < K_SLOTS; ++i) {
			if (!s_slot[i].ped) continue;
			if (slot_valid(i)) decal_show(i, 0);
			s_slot[i].ped = 0;
		}
		s_applied = want; /* 0x349c3 */
	}
	if (want == K_MODE_GAME) return; /* 0x349cd */

	float target = kTarget[want == K_MODE_NO_BLOOD];
	uint8_t flag = (uint8_t)(want == K_MODE_NO_BLOOD);
	float f0 = as_float(fx_read32(A_FIELD_F0)), f1 = as_float(fx_read32(A_FIELD_F1));
	uint8_t b0 = read_byte(A_FIELD_B0), b1 = read_byte(A_FIELD_B1);
	if (!(f0 == target) || !(f1 == target) || b0 != flag || b1 != b0) { /* 0x349f1..0x34a25 */
		fields_save();
		fields_set(target, flag);
	}
	uintptr_t local = pointer(A_LOCAL_PED);      /* 0x34a89 */
	uintptr_t states = pointer(A_ENTITY_STATES); /* 0x34a93 */
	FxEntity player;
	FxVec3 origin;
	if (!fx_player(&player) || !fx_coords(player, &origin)) return; /* 0x31239 */
	if (want == K_MODE_NO_BLOOD) clear_pass(&origin);
	if (!((uint32_t)g_frame & K_SCAN_MASK)) scan_pass(want, local, states, &origin); /* 0x34bdc */
}

#ifdef FUN_BLOODGORE_TEST
void fun_bloodgore_reset(void)
{
	s_applied = 0;
	s_cursor = s_ring_cursor = 0;
	for (unsigned i = 0; i < K_SLOTS; ++i) s_slot[i].ped = 0;
	for (unsigned i = 0; i < K_RING; ++i) s_ring[i] = 0;
}

int32_t fun_bloodgore_applied(void)
{
	return s_applied;
}

int32_t fun_bloodgore_tracked(void)
{
	int32_t n = 0;
	for (unsigned i = 0; i < K_SLOTS; ++i) n += s_slot[i].ped != 0;
	return n;
}
#endif
