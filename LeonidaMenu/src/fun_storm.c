/* Fun > Chaos & zombies > "Lightning storm", game side. See fun_storm.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF disassembly (leonida06-menu.elf), the reader of menu global
 * 0x153648 inside the big per-frame function. The native dispatcher is menu 0x5b9cf (edi = game image offset,
 * rsi = args, edx = slots, rcx = out) and adds 0x400000 itself (0x5ba2d), so the handler here is image offset
 * + 0x400000, the convention of tools/game/native_handlers.tsv. Wrapper FUN_0015b09c reads a global pointer
 * WITHOUT that bias (0x5b09c: movq (%rdi), %rax), so the data addresses below are runtime addresses as-is.
 *
 * Gate, 0x12d17..0x12d2a:
 *   0x12d23  storm toggle (v0.6 0x153648) 0 -> the whole block is skipped (with it the ped-chaos part)
 *   0x12d30  FUN_0015c598(&player, &coords): PLAYER_PED_ID 0x6c7c1d0 () then GET_ENTITY_COORDS 0x6b5d2e0
 *            {ped, 1} 3 slots; 0 (no player) -> skipped. Here: fx_player + fx_coords.
 *   0x12d50  local ped object = FUN_0015b09c(0xe0dbcb0)
 *   0x12d66  0x6c7c390 () -> Entity, then FUN_0015bae8 (game 0xaccc70): the second playable character's
 *            ped object; both objects are never struck
 *   0x12f6e  due = (frame - lastStrike[0x15363c]) >= 0x5b (91); not due and no other chaos mode -> skip
 * Strike pass, 0x12fd0..0x133be (the ped-chaos tail 0x131b7.. is another row and is not ported here):
 *   0x1302f  r12 = 0..599 (0x258): object = FUN_0015b322(r12) = ped pool 0xe0ece80 slot r12 when live
 *   0x13052  FUN_0016c24c(object, local, second) != 0, see candidate() below
 *   0x1305f  x = [obj+0x70] + 32.0 * (float)(int16)[obj+0x7c], y = [obj+0x74] + 32.0 * (int16)[obj+0x7e],
 *            z = [obj+0x78]; d2 = (x - px)^2 + (y - py)^2
 *   0x130dd  storm slot (r14 == 0, see below) and 225.0 < d2 (0xd3794) and d2 < 6400.0 (0xd36a0)
 *   0x13103  and (frame + r12) % 7 == 0 -> strike here, r14 = 1: one storm strike per pass
 *   0x13135  0x6bc8ac0 FORCE_LIGHTNING_FLASH (), 0 slots
 *   0x13181  0x6b54b00 ADD_OWNED_EXPLOSION, 9 slots {ped0, ped1, x|y, z|0, 33|0, 1.0|0, 1|0, 0, 0.6}
 *            (owner = FUN_0015ce1b(object): game 0xc962f0 object -> handle; block from .rodata 0xd4080 and
 *            the shake float 0x3f19999a written at 0x1315b)
 *   0x131a5  lastStrike = frame, so the next storm strike waits another 91 frames
 *
 * Candidate filter FUN_0016c24c (0x6c24c), 1 = may be struck:
 *   not the local or the second ped object, type byte +0x30 == 3, archetype pointer +0x20 set,
 *   archetype +0x264 == 0xf6a70676 (human), per-ped state byte (table 0xb4f6398, index id & 0x1ffff)
 *   not 5 or 6, ([obj+0xe8] & 0x380000) != 0x180000, and FUN_0015bfc3(object) == 0:
 *   game 0x73a3c0(id) gives the ped's settings object; a ped with ALL THREE config flags of the mask at
 *   .rodata 0xfce40 = {138, 143, 154} set (bit test in the words at +0x15c8 + 4 * (flag >> 5)) is skipped.
 *   A ped whose settings object is null is "plain" there (returns 0) and stays a candidate.
 *
 * Deviations from v0.6, all listed:
 *   - the pass stops after the storm strike; the remaining iterations only serve the ped-chaos tail
 *   - FUN_0015ce1b asks game 0xc962f0 with flag 0 and retries with flag 2 through FUN_0015c1d8; this port
 *     uses flag 2 directly, the form fx.c fx_handles and spooner_spawn.c already use
 *   - the v0.6 debug trace calls (0x25d72) are left out
 * The frame counter is g_frame (globals.h), the word the pad hook increments; v0.6 reads 0x11a348.
 */
#include "fun_storm.h"
#include "fx.h"
#include "fun_menu.h"
#include "globals.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_SECOND_PED 0x707c390u             /* hash 0xDA47D31E9BE29968; v0.6 0x12d66; 0 slots -> Entity */
#define H_FORCE_LIGHTNING_FLASH 0x6fc8ac0u  /* hash 0xAEF05F7FC9624A4D (db: FORCE_LIGHTNING_FLASH); v0.6 0x13135; 0 slots */
#define H_ADD_OWNED_EXPLOSION 0x6f54b00u     /* tsv: ADD_OWNED_EXPLOSION; v0.6 0x13181; 9 slots */

/* ---- game data addresses and raw functions (no 0x400000 bias: pointer reads and naked calls) ---- */
#define A_PED_POOL 0xe0ece80u         /* site .text 0x5b32a: pool = FUN_0015b09c(0xe0ece80) (offsets.h GAME_PED_POOL) */
#define A_LOCAL_PED 0xe0dbcb0u        /* site .text 0x12d50: local ped object pointer (offsets.h GAME_LOCAL_PED_POINTER) */
#define A_ENTITY_STATES 0xb4f6398u    /* site .text 0x6c27d: per-ped state bytes (offsets.h GAME_ENTITY_STATES) */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5baf5: Entity -> object (offsets.h GAME_ENTITY_FROM_HANDLE) */
#define A_HANDLE_FROM_ENTITY 0xc962f0u /* site .text 0x5ce39: object -> Entity (offsets.h GAME_HANDLE_FROM_ENTITY) */
#define A_PED_SETTINGS 0x73a3c0u      /* site .text 0x5bfd6: ped id -> settings object, config flag words at +0x15c8 */

/* ---- v0.6 constants ---- */
#define K_CADENCE 0x5bu            /* 0x12f83: frames between two storm strikes */
#define K_POOL_SLOTS 0x258u        /* 0x1302f: slot indices 0..599 */
#define K_PHASE_MOD 7u             /* 0x13111: (frame + slot index) % 7 */
#define K_NEAR2 225.0f             /* 0xd3794: 15 m squared, exclusive */
#define K_FAR2 6400.0f             /* 0xd36a0: 80 m squared, exclusive */
#define K_SECTOR 32.0f             /* 0xd3a74: world units per navigation sector */
#define K_HUMAN_MODEL 0xf6a70676u  /* 0x6c28c: archetype + 0x264 */
#define K_FLAG_FIELD 0x380000u     /* 0x6c2b4: [obj+0xe8] & 0x380000 */
#define K_FLAG_SKIP 0x180000u      /* 0x6c2c0: ... == 0x180000 skips the ped */
#define K_DEAD_LOW 5u              /* 0x6c2ae: state byte 5 or 6 = dead */
#define K_DEAD_SPAN 2u
/* .rodata 0xfce40: {0x8a, 0x8f, 0x9a}: all three set -> not a candidate (FUN_0015bfc3) */
static const uint32_t kSkipFlags[3] = {138u, 143u, 154u};
#define K_FLAG_WORDS 0x15c8u       /* 0x5c020: settings + 0x15c8 + 4 * (flag >> 5), bit flag & 31 */
/* ADD_OWNED_EXPLOSION slots 4..8: .rodata 0xd4080 = {33, 0, 1.0, 0, 1, 0, 0, 0} then the shake at 0x4e0 */
#define K_EXPLOSION_TYPE 33u
#define K_EXPLOSION_DAMAGE 1.0f
#define K_EXPLOSION_AUDIBLE 1u
#define K_EXPLOSION_INVISIBLE 0u
#define K_EXPLOSION_SHAKE 0.6f     /* 0x3f19999a, stored at 0x1315b */

static int32_t s_last;   /* v0.6 0x15363c: frame of the last storm strike */
#ifdef FUN_STORM_TEST
static int32_t s_strikes;
#endif

/* FUN_0015b09c's acceptance test for a game pointer (0x5b09f..0x5b0c3): set, 8-byte aligned, in user space. */
static int pointer_ok(uint64_t p)
{
	return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

static float as_float(uint32_t bits)
{
	union {
		uint32_t u;
		float f;
	} v = {.u = bits};
	return v.f;
}

/* FUN_0015b322 (0x5b322): slot `index` of the ped pool, 0 when the pool is absent or the slot is not live. */
static uintptr_t ped_at(uintptr_t pool, uint32_t index)
{
	uint32_t capacity = fx_read32(pool + 0x0c);
	if (index >= capacity) return 0;
	uintptr_t slots = fx_read64(pool + 0x20);
	if (!pointer_ok(slots)) return 0;
	if (~fx_read32(slots + (uintptr_t)index * 4u) & 0x1ffffu) return 0;
	uintptr_t base = fx_read64(pool);
	if (!base) return 0;
	return base + (uintptr_t)fx_read32(pool + 8) * index;
}

/* FUN_0015bfc3 (0x5bfc3) == 0: NOT all three config flags of kSkipFlags set. */
static int plain_ped(uintptr_t ped)
{
	uint32_t id = fx_read32(ped + 0x9c);
	uint64_t a[1] = {id};
	uintptr_t settings = (uintptr_t)fx_call(A_PED_SETTINGS, a, 1);
	if (!pointer_ok(settings)) return 1; /* 0x5bfe1..0x5c040: no settings object -> 0 -> candidate */
	for (unsigned i = 0; i < 3; ++i) {
		uint32_t flag = kSkipFlags[i];
		uint32_t word = fx_read32(settings + K_FLAG_WORDS + (uintptr_t)(flag >> 5) * 4u);
		if (!(word & (uint32_t)1 << (flag & 31u))) return 1; /* 0x5c02a: a clear bit ends the loop with 0 */
	}
	return 0; /* all three set: FUN_0015bfc3 answers 1 or 2, FUN_0016c24c answers 0 */
}

/* FUN_0016c24c (0x6c24c): 1 when the ped object may be struck. */
static int candidate(uintptr_t ped, uintptr_t local, uintptr_t second)
{
	if (!ped || ped == local || ped == second) return 0;
	if ((fx_read32(ped + 0x30) & 0xffu) != 3u) return 0;
	uintptr_t archetype = fx_read64(ped + 0x20);
	if (!archetype) return 0;
	if (fx_read32(archetype + 0x264) != K_HUMAN_MODEL) return 0;
	uintptr_t states = fx_read64(A_ENTITY_STATES);
	if (states) {
		uint8_t state = (uint8_t)(fx_read32(states + ((uintptr_t)fx_read32(ped + 0x9c) & 0x1ffffu)) & 0xffu);
		if ((uint8_t)(state - K_DEAD_LOW) < K_DEAD_SPAN) return 0;
	}
	if ((fx_read32(ped + 0xe8) & K_FLAG_FIELD) == K_FLAG_SKIP) return 0;
	return plain_ped(ped);
}

/* World point of a ped object: sector term on x/y (0x1305f..0x13086), plain z from +0x78 (0x13167). */
static void ped_point(uintptr_t ped, float* x, float* y, float* z)
{
	int32_t cells = (int32_t)fx_read32(ped + 0x7c); /* int16 +0x7c, int16 +0x7e */
	*x = as_float(fx_read32(ped + 0x70)) + K_SECTOR * (float)(int16_t)(cells & 0xffff);
	*y = as_float(fx_read32(ped + 0x74)) + K_SECTOR * (float)(int16_t)((uint32_t)cells >> 16);
	*z = as_float(fx_read32(ped + 0x78));
}

/* FUN_0015ce1b (0x5ce1b): object -> Entity through game 0xc962f0. */
static FxEntity ped_handle(uintptr_t ped)
{
	FxEntity e = {{0, 0}};
	uint64_t a[3] = {ped, (uintptr_t)&e, 2};
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	return e;
}

void fun_storm_tick(void)
{
	if (!g_funLightningStorm) return; /* 0x12d23 */
	FxEntity player;
	FxVec3 origin;
	if (!fx_player(&player) || !fx_coords(player, &origin)) return; /* 0x12d30..0x12d48 */
	uint32_t frame = (uint32_t)g_frame;
	if ((int32_t)(frame - (uint32_t)s_last) < (int32_t)K_CADENCE) return; /* 0x12f6e..0x12f86 */

	uintptr_t pool = fx_read64(A_PED_POOL); /* 0x12d50 and FUN_0015b322 */
	if (!pointer_ok(pool)) return;
	uintptr_t local = fx_read64(A_LOCAL_PED);
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_SECOND_PED, 0, 0, out); /* 0x12d66 */
	FxEntity secondHandle = {{out[0], out[1]}};
	uintptr_t second = 0;
	if (fx_valid(secondHandle)) {
		uint64_t a[1] = {(uintptr_t)&secondHandle};
		second = (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, a, 1); /* 0x12d84 */
	}

	for (uint32_t index = 0; index < K_POOL_SLOTS; ++index) { /* 0x1302f */
		uintptr_t ped = ped_at(pool, index);
		if (!ped || !candidate(ped, local, second)) continue;
		float x, y, z;
		ped_point(ped, &x, &y, &z);
		float dx = x - origin.x, dy = y - origin.y;
		float d2 = dx * dx + dy * dy;
		if (!(K_NEAR2 < d2) || !(d2 < K_FAR2)) continue; /* 0x130dd..0x130fd */
		if ((frame + index) % K_PHASE_MOD) continue;      /* 0x13103..0x13118 */

		/* 0x1311e..0x13194: the strike on this ped's position. */
		FxEntity owner = ped_handle(ped);
		fx_native(H_FORCE_LIGHTNING_FLASH, 0, 0, out);
		uint64_t blast[9] = {
			owner.slot[0], owner.slot[1],
			fx_xy(x, y), fx_float(z),
			K_EXPLOSION_TYPE, fx_float(K_EXPLOSION_DAMAGE), K_EXPLOSION_AUDIBLE,
			K_EXPLOSION_INVISIBLE, fx_float(K_EXPLOSION_SHAKE),
		};
		fx_native(H_ADD_OWNED_EXPLOSION, blast, 9, out);
		s_last = g_frame; /* 0x131a5 */
#ifdef FUN_STORM_TEST
		++s_strikes;
#endif
		return; /* r14 = 1 at 0x131ad: no second storm strike in this pass */
	}
}

#ifdef FUN_STORM_TEST
void fun_storm_reset(void)
{
	s_last = 0;
	s_strikes = 0;
}

int32_t fun_storm_strikes(void)
{
	return s_strikes;
}
#endif
