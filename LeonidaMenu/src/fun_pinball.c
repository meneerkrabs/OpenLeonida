/* Fun > Insanity > "Pinball mode" (Open page 63 row 4, v0.6 p211 row 4), game side. See fun_pinball.h.
 *
 * WHAT THE ROW IS. The worklist hint 0x16e954 is NOT the pinball effect: FUN_0016e954 (.text 0x6e954) is the
 * Explosive punch handler of Settings > Melee (toggle 0x158924, gates at 0x3b4a2 and 0x3b4bb in FUN_0013831f).
 * It reads the pinball word 0x14f0d4 once (0x6e9ac..0x6e9b7) to decide whether FUN_0016ea70(0) may restore the
 * flag of native 0x703b800 afterwards; that is fun_pinball_punch_restores(). Its own calls, for the record:
 *   0x6e971  latch 0x158930: saves the flag mask (getter 0x6f5df30), the can-be-damaged bit (getter 0x6f64fb0) and the
 *            third flag (FUN_00169adc), expires at frame + 0x2d
 *   0x6ea7d  apply (FUN_0016ea70(1)): 0x6f5ea90 {ped, 0xff, 0} 4 slots, SET_ENTITY_CAN_BE_DAMAGED 0x6f65820 {ped, 0} 3 slots,
 *            and only when the latch bit is set 0x703b800 {ped, 0}
 *   0x6e9e0  ADD_OWNED_EXPLOSION {player, impact point, .rodata 0xd3bc0 (16 bytes), 0.4, 0} 9 slots
 *
 * THE EFFECT is the Forcefield machine of v0.6 p208 (.text 0xed0b..0x10530), entered with mode value 1 ("push",
 * 0xed20: setne on the pinball word) and table index 1 (0xed2d: sete on the Forcefield word). That machine has
 * three pool walks; this module ports the player-state switch and the first two walks of the pinball path:
 *
 *   Gate 0xed0b..0xed3b, player 0xed51 (FUN_0015c598: PLAYER_PED_ID + GET_ENTITY_COORDS), manager 0xed5e
 *   (pointer 0xe0dbcb0; absent -> the whole machine is skipped, 0xed75, also when it was on).
 *   State 0xed7b..0xedee and 0xf384..0xf6fc: on the first tick, when the player handle changes, and every
 *     30 frames (divl 0x1e at 0xede7): FUN_00169a9d restores the previous capture, then capture f8 = stat 7
 *     (FUN_00169b45), c = third flag (FUN_00169adc), f7 = stat 8, the player handle, the per-target tables are
 *     cleared, and FUN_00169b89(player, 0, 0.0, 0.0) writes stat 7 = 0, stat 8 = 0, flag = 0
 *     (0x70554a0 4 slots twice, 0x703b800 3 slots). Destroy modes (value >= 2) write stat 7 = f7 instead:
 *     not this path.
 *   Vehicles 0xf790..0xfa46: the vehicle pool (0xdc27180), slots 0..min(count, 0x2bc); a live slot with type
 *     byte 2 that is not the player's vehicle and lies within the radius (3D) gets a handle (FUN_0015ce1b), and
 *     while the tick budget lasts, on one slot index in four ((frame + i) & 3 == 0) and unless FUN_00169c26
 *     knows its model (first nine entries of the table at .rodata 0xf1e30), FUN_00169c6a throws it away:
 *     wake 0x708f5f0, then SET_ENTITY_VELOCITY with unit(dx, dy) * 18 * scale and z = 4 * scale.
 *     The budget is the dword at rsp+0x100: .text 0x733d stores 8 there at the start of every tick and nothing
 *     on this path writes it before 0xf9c3.
 *   Peds 0xfa4a..0x1002f: the ped pool (0xe0ece80), slots 0..0x257; a live ped that is not the player's object,
 *     not the second playable character (0x707c390), has type byte 3 and lies within the radius (3D): dead or
 *     dying (state byte 5 or 6, table 0xb4f6398) and peds with bit 0 of 0x70374d0 get SET_ENTITY_VELOCITY with
 *     unit * 8 * scale and z = 3 * scale; of the others at most ONE per tick (the budget is the mode value)
 *     and at most once per 20 frames per slot gets the stumble blast 0x6f55d00 at 0.8 m toward the player and
 *     1 m down. A ped inside a vehicle (GET_VEHICLE_PED_IS_IN) is skipped.
 *
 * NOT PORTED, so the row is not complete: the object walk (.text 0x1002f.., pool 0xeb99520, stride 0x110,
 * budget 12, rotating over count / 4 per tick) and the tail (.text 0x10380.., natives 0x6f69ae0 8 slots,
 * IS_ENTITY_A_MISSION_ENTITY and 0x701baa0 3 slots). Also not ported: the Destroy modes (Forcefield value
 * >= 2), which share this machine, write stat 7 = f7 and have no transcribed blast or kill branch.
 *
 * THE FORCEFIELD ROW (Self > "Possess, clone, forcefield": Off / Push / Destroy / Push + Destroy) is the same
 * machine entered with value 1..3 and table index 0 (0xed2d: sete on the Forcefield word): .rodata 0xd4780
 * gives (9 m)^2 and 0xd49a0 scale 1.0. Only Push (value 1) is a ported path: the two walks below with those
 * tables. Destroy and Push + Destroy stay inert; there is no destructive default. The object walk and the
 * tail are not ported for either row.
 *
 * Interaction with other movement effects, all read sites of the pinball word in the v0.6 image:
 *   0xed20   this gate (Forcefield wins when its choice is not Off)
 *   0x3e7a1  ragdoll exclusion of FUN_0013e60e: no forced ragdoll while Forcefield or Pinball is on
 *            (self_effects.c act_ragdoll already honours both words)
 *   0x6e9ac  the Explosive punch restore bit above
 */
#include "fun_pinball.h"
#include "fx.h"
#include "fun_menu.h"
#include "self_menu.h"
#include "globals.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_STAT_SET 0x70554a0u      /* hash _0x3E81CFC1C0233E07; v0.6 0x69bc4; 4 slots {ped, stat 7 or 8, float} */
#define H_FLAG_SET 0x703b800u      /* hash _0xEC4B37BE93C4B292; v0.6 0x69c09; 3 slots {ped, BOOL} */
#define H_IN_VEHICLE 0x6eeeb50u    /* tsv GET_VEHICLE_PED_IS_IN; v0.6 0xf755 (player) and 0xfc19 (ped); 3 slots {ped, 0} */
#define H_SECOND_PED 0x707c390u    /* hash _0xDA47D31E9BE29968; v0.6 0xf765; 0 slots -> Entity */
#define H_WAKE 0x708f5f0u          /* hash _0x0F1DF8CF8EFCEE52; v0.6 0x69cc5; 2 slots {entity} */
#define H_FLAGGED 0x70374d0u       /* hash _0xA7E3A4AAB81B1688; v0.6 0xfd5f; 2 slots {ped} -> bit 0 */
#define H_VELOCITY 0x6f61490u      /* tsv SET_ENTITY_VELOCITY; v0.6 0xfec3 (ped) and 0x69d0b (vehicle); 4 slots */
#define H_BLAST 0x6f55d00u         /* v0.6 0xfde9; 8 slots */

/* ---- game data addresses and raw functions (no 0x400000 bias: pointer reads and naked calls) ---- */
#define A_LOCAL_PED 0xe0dbcb0u         /* site .text 0x12d50: local ped object pointer (offsets.h GAME_LOCAL_PED_POINTER) */
#define A_VEHICLE_POOL 0xdc27180u      /* v0.6 .text 0xf790: vehicle pool pointer (offsets.h GAME_VEHICLE_POOL) */
#define A_PED_POOL 0xe0ece80u          /* site .text 0x5b32a: ped pool pointer (offsets.h GAME_PED_POOL) */
#define A_ENTITY_STATES 0xb4f6398u     /* site .text 0x6c27d: per-ped state bytes (offsets.h GAME_ENTITY_STATES) */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5baf5: Entity -> object (offsets.h GAME_ENTITY_FROM_HANDLE) */
#define A_HANDLE_FROM_ENTITY 0xc962f0u /* site .text 0x5ce39: object -> Entity (offsets.h GAME_HANDLE_FROM_ENTITY) */
#define A_ROOM_A 0xeb58108u             /* v0.6 .text 0x5c1de: first pool of the handle-room test FUN_0015c1d8 */
#define A_ROOM_B 0xea3a6c0u             /* v0.6 .text 0x5c1e8: second pool of the handle-room test FUN_0015c1d8 */
#define A_STAT_OBJECT 0x48db50u         /* v0.6 .text 0x69b51: ped id -> stat object (FUN_00169b45) */
#define A_FLAG_OBJECT 0x8d3e50u         /* v0.6 .text 0x69ae6: ped id -> flag object (FUN_00169adc) */
#define A_WEAPON_ROW 0xc54ef60u         /* v0.6 .text 0x69b00: the byte that selects a row of six weapon slots */

/* ---- v0.6 constants ---- */
#define K_VALUE_PUSH 1          /* 0xed27: setne, so Pinball alone and Forcefield Push run the machine as "push" */
#define K_INDEX_FORCEFIELD 0    /* 0xed2d: sete on the Forcefield word: .rodata 0xd4780 (9 m)^2, 0xd49a0 scale 1.0 */
#define K_INDEX_PINBALL 1       /* 0xed34: the same tables' second entry: (6 m)^2, scale 1.7 */
#define K_REFRESH 30u           /* 0xede7: pushq $0x1e before divl */
#define K_EXPIRE 0x2du          /* 0x6ea04: addl $0x2d: the Explosive punch latch lives 45 frames */
#define K_TYPE_VEHICLE 2u       /* 0xf883: type byte +0x30 */
#define K_TYPE_PED 3u           /* 0xfb18 */
#define K_VEH_MAX 0x2bcu        /* 0xf7bc: at most 700 vehicle slots */
#define K_VEH_BUDGET 8          /* 0x733d: pushq $0x8 into the dword at rsp+0x100 */
#define K_VEH_PHASE 3u          /* 0xf9e5: testb $0x3, (frame + slot): one slot index in four */
#define K_SKIP_MODELS 9u        /* 0x69c63: a table index below 9 means "leave this vehicle alone" */
#define K_PED_SLOTS 0x258u      /* 0xfae2: 600 ped slots */
#define K_DEAD_LOW 5u           /* 0xfb3f: state byte 5 or 6 */
#define K_DEAD_SPAN 2u
#define K_PED_BUDGET 1          /* 0xfadb: the mode value is the blast budget of the pass */
#define K_COOLDOWN 0x14u        /* 0xfdce: cmpl $0x14, then jb at 0xfdd1: 20 frames per ped slot */
#define K_ARCHETYPE 0x20u       /* 0x5ce2f and 0x69c2c: object +0x20 */
#define K_MODEL_INFO 0x60u      /* 0x69c31: info +0x60 is the model key */
#define K_STAT_BLOCK 0x110u     /* 0x69b67: stat object +0x110 */
#define K_STAT_FLOAT 0xe4u      /* 0x69b79: +0xe4 + 12 * stat */
#define K_FLAG_BLOCK 0x30u      /* 0x69af7: flag object +0x30 */
#define K_FLAG_ROW 0x18u        /* 0x69b0e: block +0x18 + 6 * row */
#define K_FLAG_ENTRY 0xa0u      /* 0x69b28: block +0xa0 + 8 * slot byte */
#define K_FLAG_BIT 0x5acu       /* 0x69b3a: (entry + 0x5ac >> 1) & 1 */
#define K_EMPTY_SLOT 0x1eu      /* 0x69b22: an unused weapon slot */
#define K_ROOM_FREE 0x200u      /* 0x5c20d: 0x200 + used < count, in both pools */
#define K_DEFAULT_STAT 1.0f     /* .rodata 0xd3650: FUN_00169b45 when there is nothing to read */
static const float kRadius2[2] = {81.0f, 36.0f}; /* .rodata 0xd4780, read at 0xf7cd: (9 m)^2, (6 m)^2 */
static const float kScale[2] = {1.0f, 1.7f};     /* .rodata 0xd49a0, read at 0xf701 */
#define K_VEH_LIFT 18.0f        /* .rodata 0xd394c (0xf810), the FUN_00169c6a horizontal speed per scale */
#define K_VEH_UP 4.0f           /* .rodata 0xd3824 (0xf818), its z speed per scale */
#define K_PED_LIFT 3.0f         /* .rodata 0xd39c0 (0xfa8d): z speed per scale */
#define K_PED_PUSH 8.0f         /* .rodata 0xd369c (0xfeba): horizontal speed per scale */
#define K_EPSILON 0.01f         /* .rodata 0xd3858 (0xfc82, 0x69cb1): added to the horizontal distance */
#define K_STUMBLE 10u           /* .rodata 0xd39d4 (0xfe25): the raw dword 10 of the blast's type lanes */
#define K_TOWARD -0.8f          /* .rodata 0xd36f0 (0xfe00): pos + (-0.8) * unit, toward the player */
#define K_DROP 1.0f             /* .rodata 0xd36fc (0xfde1): the blast is 1 m below the ped */
#define K_SECTOR 32.0f          /* .rodata 0xd3a74: world units per navigation sector */
/* .rodata 0xf1e30: the first nine model keys of the 327-entry table of FUN_00169c26 */
static const uint64_t kSkipModels[9] = {
	0x9132b1fa6b156c7cull, 0x53a3f4ae497e0c3bull, 0xfc18ef4cce88602dull, 0xc5dfeb180225a12aull,
	0x98616824b640027aull, 0xb6d4dcd1e5accbe0ull, 0xe2db600c92ac9f01ull, 0x4892be1f9e76de37ull,
	0x4a107770fe63d53aull,
};

static int32_t s_state;        /* v0.6 0x14f0d8 */
static float s_f8, s_f7;       /* v0.6 0x14f0f8 (stat 7), 0x14f0fc (stat 8) */
static uint32_t s_c;           /* v0.6 0x14f0e0 */
static FxEntity s_handle;      /* v0.6 0x14f0e8 */
static uint32_t s_cooldown[K_PED_SLOTS]; /* v0.6 0x150550 */
#ifdef FUN_PINBALL_TEST
static uint32_t s_pushes, s_flagged;      /* v0.6 0x11a620, 0x11a624 */
#endif

static float as_float(uint32_t bits)
{
	union {
		uint32_t u;
		float f;
	} v = {.u = bits};
	return v.f;
}

/* FUN_0015b09c's acceptance test for a game pointer (0x5b09f..0x5b0c3): set, 8-byte aligned, in user space. */
static int pointer_ok(uint64_t p)
{
	return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

static uintptr_t pointer(uintptr_t addr)
{
	uint64_t p = fx_read64(addr);
	return pointer_ok(p) ? (uintptr_t)p : 0;
}

/* The live slot object of an entity pool (FUN_0015b322 for peds; 0xf866..0xf880 for vehicles). */
static uintptr_t slot_object(uintptr_t pool, uint32_t index)
{
	if (index >= fx_read32(pool + 0x0c)) return 0;
	uint32_t flags = fx_read32(fx_read64(pool + 0x20) + (uintptr_t)index * 4u);
	if (~flags & 0x1ffffu) return 0;
	return fx_read64(pool) + (uintptr_t)fx_read32(pool + 8) * index;
}

/* World point of an entity object: sector term on x/y, plain z from +0x78. */
static void point(uintptr_t obj, float* x, float* y, float* z)
{
	int32_t cells = (int32_t)fx_read32(obj + 0x7c); /* int16 +0x7c, int16 +0x7e */
	*x = as_float(fx_read32(obj + 0x70)) + K_SECTOR * (float)(int16_t)(cells & 0xffff);
	*y = as_float(fx_read32(obj + 0x74)) + K_SECTOR * (float)(int16_t)((uint32_t)cells >> 16);
	*z = as_float(fx_read32(obj + 0x78));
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

/* FUN_0015ce1b (0x5ce1b): the handle of an object; a plain lookup first, then flag 2 when there is room. */
static FxEntity handle_of(uintptr_t obj)
{
	FxEntity h = {{0, 0}};
	if (!obj || !fx_read64(obj + K_ARCHETYPE)) return h;
	uint64_t a[3] = {obj, (uintptr_t)&h, 0};
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	if (h.slot[0] || h.slot[1]) return h;
	if (!room_left()) return h;
	a[2] = 2;
	fx_call(A_HANDLE_FROM_ENTITY, a, 3);
	return h;
}

/* FUN_00169b45 (0x69b45): player stat `stat`, 1.0 when the game has nothing to read. */
static float stat_of(uintptr_t mgr, uint32_t stat)
{
	uint64_t id[1] = {fx_read32(mgr + 0x9c)};
	uintptr_t block = (uintptr_t)fx_call(A_STAT_OBJECT, id, 1);
	if (block) {
		block = fx_read64(block + K_STAT_BLOCK);
		if (block) return as_float(fx_read32(block + K_STAT_FLOAT + 12u * stat));
	}
	return K_DEFAULT_STAT;
}

/* FUN_00169adc (0x69adc): the third player flag: the first of six weapon slots that is not empty (0x1e)
 * selects an entry; bit 1 of its +0x5ac word. */
static uint32_t third_flag(uintptr_t mgr)
{
	uint64_t id[1] = {fx_read32(mgr + 0x9c)};
	uintptr_t block = (uintptr_t)fx_call(A_FLAG_OBJECT, id, 1);
	if (!block) return 0;
	block = fx_read64(block + K_FLAG_BLOCK);
	if (!block) return 0;
	uintptr_t slots = block + K_FLAG_ROW + 6u * (uint8_t)fx_read32(A_WEAPON_ROW);
	for (uint32_t i = 0; i < 6; ++i) {
		uint8_t slot = (uint8_t)fx_read32(slots + i);
		if (slot == K_EMPTY_SLOT) continue;
		uintptr_t entry = fx_read64(block + K_FLAG_ENTRY + 8u * slot);
		return entry ? (fx_read32(entry + K_FLAG_BIT) >> 1) & 1u : 0u;
	}
	return 0;
}

/* FUN_00169b89 (0x69b89): stat 7 = a, stat 8 = b, third flag = flag. */
static void set_stats(FxEntity ped, uint32_t flag, float a, float b)
{
	const uint64_t seven[] = {ped.slot[0], ped.slot[1], 7u, fx_float(a)};
	const uint64_t eight[] = {ped.slot[0], ped.slot[1], 8u, fx_float(b)};
	const uint64_t third[] = {ped.slot[0], ped.slot[1], flag};
	fx_native(H_STAT_SET, seven, 4, 0); /* 0x69bd2 */
	fx_native(H_STAT_SET, eight, 4, 0); /* 0x69bfa */
	fx_native(H_FLAG_SET, third, 3, 0); /* 0x69c14 */
}

/* FUN_00169a9d (0x69a9d): only while the state is held: stat 7 = f8, stat 8 = f7, flag = (c == 0). */
static void restore(void)
{
	if (!s_state) return;
	set_stats(s_handle, s_c == 0, s_f8, s_f7);
	s_state = 0;
}

/* FUN_00169c26 (0x69c26): 1 for a vehicle whose model key is one of the first nine table entries. */
static int skip_vehicle(uintptr_t obj)
{
	uintptr_t info = fx_read64(obj + K_ARCHETYPE);
	if (!info) return 0;
	uint64_t model = fx_read64(info + K_MODEL_INFO);
	if (!model) return 0;
	for (uint32_t i = 0; i < K_SKIP_MODELS; ++i)
		if (model == kSkipModels[i]) return 1;
	return 0;
}

/* FUN_00169c6a (0x69c6a): wake, then throw the entity away from the player. */
static void launch(FxEntity handle, float dx, float dy, float lift, float up)
{
	float d = __builtin_sqrtf(dx * dx + dy * dy) + K_EPSILON;
	fx_native(H_WAKE, handle.slot, 2, 0); /* 0x69cd0 */
	const uint64_t args[] = {handle.slot[0], handle.slot[1], fx_xy(dx / d * lift, dy / d * lift), fx_float(up)};
	fx_native(H_VELOCITY, args, 4, 0); /* 0x69d16 */
}

void fun_pinball_gate(int32_t forcefield, int32_t pinball, int32_t* value, int32_t* index)
{
	*value = forcefield != 0 ? forcefield : (pinball != 0); /* 0xed0b..0xed27 */
	*index = forcefield == 0;                              /* 0xed2d */
}

int32_t fun_pinball_punch_restores(int32_t forcefield, int32_t pinball)
{
	return forcefield == 0 && pinball == 0; /* 0x6e9ac: cmpl/jne, then 0x6e9b7: sete */
}

/* 0xf755..0xf789: the player's vehicle and the second playable character, as objects (0 when there are none). */
static void context(FxEntity player, uintptr_t* vehicle, uintptr_t* second)
{
	uint64_t out[4] = {0, 0, 0, 0};
	const uint64_t args[] = {player.slot[0], player.slot[1], 0};
	fx_native(H_IN_VEHICLE, args, 3, out);
	*vehicle = (out[0] | out[1]) ? object_of(*((FxEntity*)out)) : 0;
	fx_native(H_SECOND_PED, 0, 0, out);
	*second = (out[0] | out[1]) ? object_of(*((FxEntity*)out)) : 0;
}

/* 0xf790..0xfa46, pinball path. */
static void vehicles(const FxVec3* origin, uint32_t frame, int32_t index, uintptr_t own)
{
	float radius2 = kRadius2[index], scale = kScale[index];
	uintptr_t pool = pointer(A_VEHICLE_POOL);
	uint32_t count = pool ? fx_read32(pool + 0x0c) : 0;
	if (count > K_VEH_MAX) count = K_VEH_MAX;
	int budget = K_VEH_BUDGET;
	for (uint32_t i = 0; i < count; ++i) {
		uintptr_t obj = slot_object(pool, i);
		if (!obj || obj == own) continue;
		if ((fx_read32(obj + 0x30) & 0xffu) != K_TYPE_VEHICLE) continue;
		float x, y, z;
		point(obj, &x, &y, &z);
		float dx = x - origin->x, dy = y - origin->y, dz = z - origin->z;
		if (dx * dx + dy * dy + dz * dz > radius2) continue; /* 0xf8ea: ja */
		FxEntity handle = handle_of(obj);
		if (!budget || ((frame + i) & K_VEH_PHASE) || skip_vehicle(obj)) continue; /* 0xf9c3..0xf9f4 */
		launch(handle, dx, dy, scale * K_VEH_LIFT, scale * K_VEH_UP);
		--budget;
	}
}

/* 0xfa4a..0x1002f, pinball path. */
static void peds(const FxVec3* origin, uint32_t frame, int32_t index, uintptr_t local, uintptr_t second)
{
	uintptr_t pool = pointer(A_PED_POOL);
	if (!pool) return; /* 0xfa7b: straight on to the object walk */
	uintptr_t states = pointer(A_ENTITY_STATES);
	float radius2 = kRadius2[index], scale = kScale[index];
	int budget = K_PED_BUDGET;
	for (uint32_t i = 0; i < K_PED_SLOTS; ++i) {
		uintptr_t obj = slot_object(pool, i);
		if (!obj || obj == local || obj == second) continue;
		if ((fx_read32(obj + 0x30) & 0xffu) != K_TYPE_PED) continue;
		int dead = 0;
		if (states) {
			uint8_t state = (uint8_t)fx_read32(states + (uintptr_t)(fx_read32(obj + 0x9c) & 0x1ffffu));
			dead = (uint8_t)(state - K_DEAD_LOW) < K_DEAD_SPAN;
		}
		float x, y, z;
		point(obj, &x, &y, &z);
		float dx = x - origin->x, dy = y - origin->y, dz = z - origin->z;
		if (dx * dx + dy * dy + dz * dz > radius2) continue; /* 0xfba7: ja */
		float dist = __builtin_sqrtf(dx * dx + dy * dy) + K_EPSILON; /* 0xfc6a..0xfc82 */
		FxEntity handle = handle_of(obj);
		uint64_t out[4] = {0, 0, 0, 0};
		const uint64_t seated[] = {handle.slot[0], handle.slot[1], 0};
		fx_native(H_IN_VEHICLE, seated, 3, out);
		if (out[0] | out[1]) continue; /* 0xfc3f..0xfc51: in a vehicle */
		fx_native(H_FLAGGED, handle.slot, 2, out); /* 0xfd80 */
		if (!(out[0] & 1u) && !dead) {
			if (!budget) continue;                                   /* 0xfda9 */
			if ((uint32_t)(frame - s_cooldown[i]) < K_COOLDOWN) continue; /* 0xfdbe..0xfdd1 */
			/* 0xfdd7..0xfe61: the stumble blast, raw dword 10 in both halves of slots 2 and 3
			 * (0xffc7: unit = diff / dist, then pos + (-0.8) * unit) */
			float ux = dx / dist, uy = dy / dist;
			const uint64_t lanes = (uint64_t)K_STUMBLE | ((uint64_t)K_STUMBLE << 32); /* 0xfe35: two slots of two */
			const uint64_t blast[] = {
				fx_xy(x + K_TOWARD * ux, y + K_TOWARD * uy), fx_float(z - K_DROP),
				lanes, lanes, 0, 0, 1, 0, /* 0xfe3e..0xfe4e */
			};
			fx_native(H_BLAST, blast, 8, 0);
			s_cooldown[i] = frame ? frame : 1; /* 0xfe66..0xfe86 */
			--budget;
#ifdef FUN_PINBALL_TEST
			++s_pushes;
#endif
			continue;
		}
#ifdef FUN_PINBALL_TEST
		if (out[0] & 1u) ++s_flagged; /* 0xfe98 */
		++s_pushes;
#endif
		/* 0xfeb0..0xff0f: away from the player, 8 * scale horizontally, 3 * scale up */
		const uint64_t push[] = {handle.slot[0], handle.slot[1],
		                         fx_xy(dx / dist * K_PED_PUSH * scale, dy / dist * K_PED_PUSH * scale), fx_float(scale * K_PED_LIFT)};
		fx_native(H_VELOCITY, push, 4, 0);
	}
}

void fun_pinball_tick(void)
{
	int32_t value, index;
	fun_pinball_gate(g_selfForcefield, g_funPinballMode, &value, &index);
	/* Off and the Destroy modes (Forcefield value >= 2) are not ported: no destructive default.
	 * Push is one machine for both rows; only the radius/scale table index differs (0xed2d). */
	if (value != K_VALUE_PUSH || (index != K_INDEX_FORCEFIELD && index != K_INDEX_PINBALL)) {
		restore();
		return;
	}
	FxEntity player;
	FxVec3 origin;
	if (!fx_player(&player) || !fx_coords(player, &origin)) { /* 0xed56: like Off (0xedfc -> 0x69a9d) */
		restore();
		return;
	}
	uintptr_t mgr = pointer(A_LOCAL_PED);
	if (!mgr) return; /* 0xed75 -> 0xee01: skipped, the held state is left as it is */
	uint32_t frame = (uint32_t)g_frame;
	int same = s_state && s_handle.slot[0] == player.slot[0] && s_handle.slot[1] == player.slot[1];
	if (!same || !(frame % K_REFRESH)) { /* 0xed7b, 0xedaa..0xedee -> 0xf38c */
		restore();                       /* FUN_00169a9d */
		s_state = 1;                     /* 0xf391 */
		s_f8 = stat_of(mgr, 7);          /* 0xf3cc -> 0x14f0f8 */
		s_c = third_flag(mgr);           /* 0xf3ad -> 0x14f0e0 */
		s_f7 = stat_of(mgr, 8);          /* 0xf3df -> 0x14f0fc */
		s_handle = player;
		for (uint32_t i = 0; i < K_PED_SLOTS; ++i) s_cooldown[i] = 0; /* 0xf422..0xf43c: table 0x150550 */
		set_stats(player, 0, 0.0f, 0.0f); /* 0xf6c8..0xf6fc: value < 2 passes zeros */
	}
	uintptr_t own = 0, second = 0;
	context(player, &own, &second);
	vehicles(&origin, frame, index, own);
	peds(&origin, frame, index, mgr, second);
}

#ifdef FUN_PINBALL_TEST
void fun_pinball_reset(void)
{
	s_state = 0;
	s_pushes = s_flagged = 0;
}

int32_t fun_pinball_state(void)
{
	return s_state;
}

uint32_t fun_pinball_pushes(void)
{
	return s_pushes;
}

uint32_t fun_pinball_flagged(void)
{
	return s_flagged;
}
#endif
