/* Fun > Alien & UFO > "Fly UFO" (Open page 65 row 4, v0.6 p190 row 4), game side. See fun_ufo.h.
 *
 * THE READER. The toggle is menu word 0x1465d4 (row 0xccec0 of v0.6 page 190). Its machine is the block
 * 0x597f..0x6ab2 of the big per-frame function, read at 0x59bc and 0x59e9 and cleared at 0x599f and 0x6490d.
 * The word has one reader outside the machine: at 0x6047 the vehicle spawner skips the 400.0f it otherwise adds
 * to the spawn height of kVeh rows 218 to 240 (.rodata 0xd3704; the row test .text 0x6327..0x6a98 answers "inside"
 * for 218 <= row <= 240) while the toggle is on, so the UFO helicopter is asked for without that height. The
 * port's veh_spawn_tick never adds it, which is the same for this row.
 * The machine keeps seven words of its own:
 *   0x1465f8 state, 0x1465fc frame stamp, 0x146600 re-seat flag (and scan start in state 3),
 *   0x146608 helicopter handle, 0x146618 UFO prop handle, 0x146628 handle of the spawner's vehicle before the
 *   request, 0x146638 flight flag; plus the 16-entry roster at 0x146840.
 *
 * Frame by frame:
 *   0x5996  word 0x11a398 (frame stamp of a running teleport) non-zero -> toggle off. The port's teleport state
 *          g_tp.active is that signal.
 *   0x59a9  state 0 with the toggle off -> done. 0x59c9: no player (FUN_0015c598) -> done.
 *   0x59e9  toggle off -> message row 6 (FUN_0015c645), then the teardown FUN_00164827.
 *   0x59f6  GET_VEHICLE_PED_IS_IN {ped, 0}; 0x5a25 / 0x5a31 the objects of both handles (FUN_0015bae8);
 *          0x5a43 "in heli" = the helicopter object is the object of the player's vehicle.
 *   state 1  0x5abb: FUN_0015cdff (handle -> model key: object +0x20 -> info +0x60) of the spawner's active vehicle
 *            0x141060 must be 0x964e35f77d2e6f77 (kVeh[218], .rodata 0xf2bd0) and the handle must differ from
 *            0x146628 -> 0x5dc4: helicopter handle, state 2, stamp. Otherwise 0x5afe: 0x385 frames, then off.
 *   state 0  0x5a72: IS_MODEL_VALID(0xfe0916fd0a26a71) through FUN_0015d01a (2 slots, bit 0); a model the game
 *            does not know -> 0x5b1f: message row 6 and off. 0x5aad: request word 0x118fe0 = 218 (the spawner);
 *            0x5c6d: 0x146628 := 0x141060, stamp, state 1.
 *   0x5b39  a vehicle object is required in every state, and from state 3 on the player must sit in it, else off
 *          without a message (0x6aa5).
 *   state 2  0x5b64 in the helicopter: world point of the vehicle (sector * 32 + local), FUN_00164925(obj, h, 0):
 *            the helicopter is made invisible, word 0x146638 = 1, FUN_001649b1(prop model, point, 0, 0, key of
 *            "UFO") into the four-slot Spooner queue (0 -> 0x6a9d: message row 6 and off), 0x146600 := ring index,
 *            state 3, stamp. Not in the helicopter (0x62b0): after 10 frames, with no warp pending (0x1287a0)
 *            and not done before: flag 1 and FUN_0015c99e(ped, heli, seat -1); 301 frames after the stamp ->
 *            0x6a78 -> 0x5b1f: message row 6 and off.
 *   state 3  0x5df7: walk the Spooner ring (32 entries at 0x146640) from 0x146600 to its write index 0x14663c, at
 *            most 0x21 steps, and take the last entry whose model key is the prop. 0x5e6a: no live prop -> 0x5afe.
 *            0x5e85: 14 slots {prop, heli, -1, .rodata 0xd4060 = (0, -2.7, -1.3, 0, 0, 0, 0, 0), 0, 0, 0, 0, 2}:
 *            FREEZE_ENTITY_POSITION(prop, 0), ATTACH_ENTITY_TO_ENTITY, SET_ENTITY_COLLISION(prop, 0, 1, 0),
 *            FUN_00164aa7 into the roster, state 4.
 *   state 4  0x5f61: prop object gone -> off without a message (0x5b27).
 *
 * THE TEARDOWN, FUN_00164827: word 0x146638 = 0; a live prop gets DETACH_ENTITY(prop, 1, 1); FUN_00164b04 drops
 * it from the roster; FUN_00164b40(prop, 4) deletes it (FUN_0015e85c: game 0x20748c0, never the local ped object);
 * a live vehicle gets FUN_00164925 again; FUN_0016395b retires the helicopter (0 while the player still sits in
 * it, otherwise game 0x2cca6b0 deletes it); when the player is still inside, FUN_0016395b retires the spawner's
 * waiting slot 0x141040 and the helicopter is parked there (the active slot 0x141060 is not touched: it still
 * names the helicopter, so both slots do); then every word is cleared and the toggle goes off.
 *
 * FUN_00164925 sets a visibility flag (edx). A ped (type byte 3) gets native 0x6b60110 = SET_ENTITY_VISIBLE(Entity, BOOL)
 * with it (3 slots {entity, flag, 0}; the Invisible machine uses the same native with 0 at 0x2c2e6); anything else
 * takes lock 0xeab6f10 (game 0x401050), calls vtable slot 0x1e8 with (object, 2, flag, 0), asks game 0x8493b0 for
 * the driver record of the vehicle id (+0x9c) and calls game 0xc24f40(object, 0, 0, 0) when its +0x54 is non-zero,
 * then unlocks (game 0x401000). The two calls of the machine pass opposite flags: the flight start passes 0
 * (0x5b91: xorl %edx,%edx, then the call at 0x5bb1), so the helicopter body is invisible under the UFO; the teardown
 * passes 1 (0x648a8: pushq $1), so it is shown again before it is handed back. The meaning of the virtual call
 * is not known; it is transcribed as v0.6 makes it.
 *
 * FUN_0015c645(6) is the message row v0.6 shows before the teardown on five ways out: the toggle going off
 * (0x59e9 -> 0x5b1f), an unknown prop model (0x5a92 -> 0x5b1f), a wait that ran out (0x5b19 -> 0x5b1f: state 1,
 * state 3 and the 301 frames of state 2) and a full request queue (0x5be7 -> 0x6a9d). A helicopter that is gone or
 * left (0x5b4c -> 0x6aa5) and a prop that is gone in state 4 (0x5f6e -> 0x5b27) tear down without it.
 *
 * WORD 0x146638 has a second reader: the Invisible machine (.text 0x2c18b..0x2c19d) hides the player's vehicle
 * while it is set. self_effects.c does not read it yet; the machine above hides the helicopter itself.
 *
 * WHERE THE PORT MAPS DIFFERENTLY (no v0.6 address invented; every other call is the one v0.6 makes):
 *   - spawner request word 0x118fe0 and active handle 0x141060 are g_vsIdx and g_vsLast of hook_vehicle.inc
 *     (vehsub_effects.c writes g_vsIdx the same way); the heli arrives through the spawner's own warp.
 *   - the Spooner queue has four slots in v0.6 and one here (spooner_spawn.c): a busy Spooner is retried for
 *     at most K_WAIT frames where v0.6 switches off on a full queue at once, and the hide call and the flight
 *     flag follow the request once it is accepted. The ring walk of state 3 is replaced by the request's own result: a new object id
 *     (the ring index of v0.6) whose handle has the prop model.
 *   - the spawner's waiting slot 0x141040 is g_vsOld: hook_vehicle.inc veh_retire_last (= FUN_00163926, .text
 *     0x63926) parks a vehicle the player still sits in there and clears the tracked slot, and the 30-frame sweep of
 *     veh_spawn_tick (.text 0x5686..0x56d7) deletes it once the player leaves. A helicopter the player still sits in
 *     at the teardown is parked there exactly like v0.6 does; the tracked vehicle g_vsLast is not written.
 *   - FUN_0015c645(6) is the port's refusal sound fx_sound_fail(): sound(6) = kMenuSound[6] = 0xc9206cac, queued
 *     two frames ahead and played by hooks.c script_sounds with the same game call (.text 0x27d..0x2c4).
 *   - the texts of FUN_00125d72 ("ufo on", "ufo attached %x to heli %x", "ufo off (st %d)") are debug log lines
 *     with no port.
 */
#include "fun_ufo.h"
#include "fx.h"
#include "fun_menu.h"
#include "globals.h"
#include "spooner_spawn.h"

/* runtime.c warp_seat is FUN_0015c99e (.text 0x5c99e); declared here so runtime.h is not pulled in. */
void warp_seat(float x, float y, uint64_t* ped, intptr_t vehicle, int seat);

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_MODEL_VALID 0x70d1c90u /* db IS_MODEL_VALID(Hash64 model) -> BOOL, 0xF848F103C6D37271; v0.6 0x5a7c; 2 slots */
#define H_IN_VEHICLE 0x6eeeb50u /* tsv GET_VEHICLE_PED_IS_IN; v0.6 0x5a1b (tick) and 0x63995 (FUN_0016395b); 3 slots {ped, 0} */
#define H_SHOW_PED 0x6f60110u /* tsv hash 0x37B27ED0E86B4B03, db SET_ENTITY_VISIBLE(Entity, BOOL); v0.6 0x64940; 3 slots {entity, flag, 0}; ped branch */
#define H_FREEZE 0x6f641e0u /* db FREEZE_ENTITY_POSITION(Entity, BOOL); v0.6 0x5ef0; 3 slots {prop, 0} */
#define H_ATTACH 0x6f63bb0u /* tsv ATTACH_ENTITY_TO_ENTITY; v0.6 0x5f08; 14 slots */
#define H_COLLISION 0x6f62a10u /* db SET_ENTITY_COLLISION(Entity, BOOL, BOOL keepPhysics, BOOL); v0.6 0x5f1f; 5 slots {prop, 0, 1, 0} */
#define H_DETACH 0x6f5b310u /* db DETACH_ENTITY(Entity, BOOL, BOOL collision); v0.6 0x6486e; 4 slots {prop, 1, 1} */

/* ---- game data addresses and raw functions (no 0x400000 bias: pointer reads and naked calls) ---- */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5baf5: Entity -> object (offsets.h GAME_ENTITY_FROM_HANDLE), FUN_0015bae8 */
#define A_VEHICLE_DELETE 0x2cca6b0u /* v0.6 .text 0x639c3: FUN_0016395b deletes a vacated vehicle (offsets.h GAME_ENTITY_DELETE) */
#define A_OBJECT_DELETE 0x20748c0u /* v0.6 .text 0x5e882: the tail call of FUN_0015e85c (spooner_effects.c SPN_REMOVE_OBJECT) */
#define A_LOCAL_PED 0xe0dbcb0u /* v0.6 .text 0x64b91: local ped object pointer (offsets.h GAME_LOCAL_PED_POINTER), read through FUN_0015b09c */
#define A_LOCK 0x401050u /* v0.6 .text 0x64954: FUN_00164925 takes this lock before the virtual call on a non-ped */
#define A_LOCK_OBJECT 0xeab6f10u /* v0.6 .text 0x64959: the lock's object, the argument of both calls */
#define A_UNLOCK 0x401000u /* v0.6 .text 0x649a1: ... and releases it here */
#define A_VEHICLE_DRIVER 0x8493b0u /* v0.6 .text 0x6497f: vehicle id -> driver record */
#define A_SHOW_EXTRA 0xc24f40u /* v0.6 .text 0x64991: (vehicle, 0, 0, 0) when the driver record has +0x54 set */

/* ---- v0.6 constants ---- */
#define K_HELI_INDEX 218 /* 0x5aad: movl $0xda into the spawner request word; kVeh[218] at .rodata 0xf2bd0 */
#define K_HELI_MODEL UINT64_C(0x964e35f77d2e6f77) /* 0x5ac7: compared with the model of the spawner's active vehicle */
#define K_UFO_PROP UINT64_C(0x0fe0916fd0a26a71) /* 0x5a72 (IS_MODEL_VALID), 0x5bcc (spawn), 0x5e15 (model test) */
#define K_WAIT 0x385u /* 0x5b0a: 901 frames for the helicopter (state 1) and for the prop (state 3) */
#define K_RESEAT_DELAY 10u /* 0x62be: frames after the hand-over before the player is warped back */
#define K_RESEAT_TIMEOUT 0x12du /* 0x6a78: 301 frames */
#define K_TYPE 0x30u /* type byte of an entity object: 0x6492c, 0x6489a, 0x639a7, 0x64b88 */
#define K_TYPE_VEHICLE 2u /* 0x6489a, 0x639a7 */
#define K_TYPE_PED 3u /* 0x6492c */
#define K_TYPE_OBJECT 4u /* 0x6488a: FUN_00164b40(prop, 4) */
#define K_ARCHETYPE 0x20u /* FUN_0015cdff: object +0x20 is the model info */
#define K_MODEL_INFO 0x60u /* FUN_0015cdff: info +0x60 is the model key */
#define K_ID 0x9cu /* 0x64979: the entity id, the argument of the driver lookup */
#define K_POS_X 0x70u /* 0x5b71 / 0x6303: float x, y at +0x70 / +0x74 */
#define K_POS_Y 0x74u
#define K_POS_Z 0x78u /* 0x5ba6: float z */
#define K_SECTOR_XY 0x7cu /* 0x5b6c: int16 sector x at +0x7c, sector y at +0x7e */
#define K_SECTOR 32.0f /* .rodata 0xd3a74, read at 0x5b76 and 0x62eb */
#define K_SHOW_ARG 2u /* 0x6496b: pushq $2 -> second argument of the virtual call */
#define K_HIDE 0 /* 0x5b91: xorl %edx,%edx before the call of FUN_00164925 at 0x5bb1: the flight start hides the helicopter */
#define K_SHOW 1 /* 0x648a8: pushq $1 before the call at 0x648ae: the teardown shows it again */
#define K_VT_SHOW 0x1e8u /* 0x64973: callq *0x1e8(%rax): the virtual call on a non-ped */
#define K_DRIVER_FIELD 0x54u /* 0x6498b: cmpl $0, 0x54(%rax) */
#define K_BONE UINT64_MAX /* 0x5e98: orq $-1 into slot 4 */
#define K_ATTACH_TAIL 2u /* 0x5ee5: movq $2, 0x68(%r15): slot 13 */
#define K_OWNED_MAX 16 /* 0x64ad0: cmpq $0xf, %r15; 0x64cb1: cmpq $0x100 */
static const float kAttach[8] = {0.0f, -2.7f, -1.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}; /* .rodata 0xd4060 */

static int32_t s_state;    /* v0.6 0x1465f8 */
static int32_t s_stamp;    /* v0.6 0x1465fc */
static int32_t s_reseat;   /* v0.6 0x146600 */
static int32_t s_flight;   /* v0.6 0x146638 */
static FxEntity s_heli;    /* v0.6 0x146608 */
static FxEntity s_ufo;     /* v0.6 0x146618 */
static FxEntity s_oldveh;  /* v0.6 0x146628 */
static uint32_t s_spawn_id; /* the Spooner object id at the request: where v0.6 notes the ring index (0x5bed) */
static uint32_t s_refused; /* refused queue attempts: the port's bound for a busy one-slot Spooner */
static FxEntity s_owned[K_OWNED_MAX]; /* v0.6 0x146840 */

static float as_float(uint32_t bits)
{
	union {
		uint32_t u;
		float f;
	} v = {.u = bits};
	return v.f;
}

static int same(FxEntity a, FxEntity b)
{
	return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1];
}

/* FUN_0015b09c's acceptance test for a game pointer (0x5b09f..0x5b0c3): set, 8-byte aligned, in user space. */
static int pointer_ok(uint64_t p)
{
	return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

/* An entry of a vtable is code, not data. v0.6 tests nothing here (0x64960: movq (%rbx),%rax; 0x64973: callq *0x1e8(%rax)),
 * so the port refuses only a null or out-of-range address: the 8-byte alignment of FUN_0015b09c's test is a property
 * of data pointers and would reject a function the compiler placed on a four-byte boundary. */
static int code_ok(uint64_t p)
{
	return p >= 0x10000u && p < (uint64_t)1 << 47;
}

/* FUN_0015bae8: the object of a handle, 0 for a zero or unknown handle. */
static uintptr_t object_of(FxEntity handle)
{
	if (!(handle.slot[0] | handle.slot[1])) return 0;
	const uint64_t a[1] = {(uintptr_t)handle.slot};
	return (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, a, 1);
}

/* FUN_0015cdff: the model key of a handle (object +0x20 -> info +0x60), 0 without a live object. */
static uint64_t model_of(FxEntity handle)
{
	uintptr_t obj = object_of(handle);
	if (!obj) return 0;
	return fx_read64(fx_read64(obj + K_ARCHETYPE) + K_MODEL_INFO);
}

/* GET_VEHICLE_PED_IS_IN {ped, 0}, 3 slots: the vehicle of a ped (0x59f6..0x5a20 and 0x63995..0x6399d). */
static void player_vehicle(FxEntity player, FxEntity* vehicle)
{
	uint64_t out[4] = {0, 0, 0, 0};
	const uint64_t args[3] = {player.slot[0], player.slot[1], 0};
	fx_native(H_IN_VEHICLE, args, 3, out);
	vehicle->slot[0] = out[0];
	vehicle->slot[1] = out[1];
}

/* World point of an entity object: sector term on x/y (0x5b6c..0x5bab, 0x62eb..0x6311), plain z from +0x78. */
static void world_point(uintptr_t obj, float* x, float* y, float* z)
{
	int32_t cells = (int32_t)fx_read32(obj + K_SECTOR_XY); /* int16 +0x7c, int16 +0x7e */
	*x = as_float(fx_read32(obj + K_POS_X)) + K_SECTOR * (float)(int16_t)(cells & 0xffff);
	*y = as_float(fx_read32(obj + K_POS_Y)) + K_SECTOR * (float)(int16_t)((uint32_t)cells >> 16);
	if (z) *z = as_float(fx_read32(obj + K_POS_Z));
}

/* FUN_00164a6c: {handle, a, b, 0} through the dispatcher with a zeroed 32-byte output. */
static void handle_native(uintptr_t handler, FxEntity handle, uint64_t a, uint64_t b, int slots)
{
	uint64_t out[4] = {0, 0, 0, 0};
	const uint64_t args[5] = {handle.slot[0], handle.slot[1], a, b, 0};
	fx_native(handler, args, slots, out);
}

/* FUN_00164925: set the visibility flag of an entity (the helicopter with K_HIDE at 0x5bb1, with K_SHOW at 0x648ae). */
static void set_visible(uintptr_t obj, const FxEntity* handle, int flag)
{
	if ((fx_read32(obj + K_TYPE) & 0xffu) == K_TYPE_PED) { /* 0x6492c..0x6494c */
		handle_native(H_SHOW_PED, *handle, (uint64_t)(flag != 0), 0, 3);
		return;
	}
	const uint64_t lock[1] = {A_LOCK_OBJECT};
	fx_call(A_LOCK, lock, 1); /* 0x64954 */
	uintptr_t table = fx_read64(obj); /* 0x64960 */
	uintptr_t fn = pointer_ok(table) ? fx_read64(table + K_VT_SHOW) : 0; /* 0x64973 */
	if (code_ok(fn)) {
		const uint64_t call[4] = {obj, K_SHOW_ARG, (uint64_t)(flag != 0), 0};
		fx_call(fn, call, 4);
	}
	const uint64_t id[1] = {fx_read32(obj + K_ID)}; /* 0x64979 */
	uintptr_t driver = (uintptr_t)fx_call(A_VEHICLE_DRIVER, id, 1); /* 0x6497f */
	if (driver && fx_read32(driver + K_DRIVER_FIELD) != 0) { /* 0x6498b */
		const uint64_t extra[4] = {obj, 0, 0, 0};
		fx_call(A_SHOW_EXTRA, extra, 4); /* 0x64991 */
	}
	fx_call(A_UNLOCK, lock, 1); /* 0x649a1 */
}

/* FUN_0015e85c for an object: game 0x20748c0 deletes the entity (0x5e882). Its ped guard, game 0x4226d0 at
 * 0x5e876, is not reached from here: FUN_00164b40 only calls it when the type byte is the expected 4. */
static void delete_object(uintptr_t obj)
{
	const uint64_t a[1] = {obj};
	fx_call(A_OBJECT_DELETE, a, 1);
}

/* FUN_00164b40 without its scale restore (0x146940..0x146968 is the Funny car "scale" row): delete the entity of
 * a handle when it is live, of the expected type and not the local ped object, then clear the handle. */
static void typed_delete(FxEntity* handle, uint32_t type)
{
	uintptr_t obj = object_of(*handle);
	if (obj && (fx_read32(obj + K_TYPE) & 0xffu) == type) { /* 0x64b88 */
		uint64_t p = fx_read64(A_LOCAL_PED); /* FUN_0015b09c(0xe0dbcb0) at 0x64b91 */
		if ((pointer_ok(p) ? p : 0) != obj) delete_object(obj); /* 0x64b9e */
	}
	handle->slot[0] = handle->slot[1] = 0; /* 0x64ba8 */
}

/* FUN_0016395b: retire a spawned vehicle. 0 while the player still sits in it (the handle stays); otherwise a live
 * vehicle is deleted with game 0x2cca6b0, the handle is cleared and 1 is returned. */
static int retire(FxEntity* handle, FxEntity player)
{
	uintptr_t obj = object_of(*handle);
	FxEntity current = {{0, 0}};
	player_vehicle(player, &current); /* 0x63995: always asked, also for an empty handle */
	if (obj && (fx_read32(obj + K_TYPE) & 0xffu) == K_TYPE_VEHICLE) { /* 0x639a7 */
		if (obj == object_of(current)) return 0; /* 0x639b7..0x639ba */
		if ((fx_read32(obj + K_TYPE) & 0xffu) == K_TYPE_VEHICLE) { /* 0x639bc */
			const uint64_t a[1] = {obj};
			fx_call(A_VEHICLE_DELETE, a, 1); /* 0x639c3 */
		}
	}
	handle->slot[0] = handle->slot[1] = 0; /* 0x639cd */
	return 1;
}

/* FUN_00164c93: is the handle in the roster? */
int fun_ufo_owns(const uint64_t handle[2])
{
	if (!handle || !(handle[0] | handle[1])) return 0;
	FxEntity h = {{handle[0], handle[1]}};
	for (int i = 0; i < K_OWNED_MAX; ++i)
		if (same(s_owned[i], h)) return 1;
	return 0;
}

/* FUN_00164b04: clear every roster entry equal to the handle. */
static void owned_remove(FxEntity handle)
{
	if (!(handle.slot[0] | handle.slot[1])) return;
	for (int i = 0; i < K_OWNED_MAX; ++i)
		if (same(s_owned[i], handle)) s_owned[i] = (FxEntity){{0, 0}};
}

/* FUN_00164aa7: take a handle into the first roster entry whose object is dead; nothing when it is listed
 * already, when it is empty or when all 16 entries are alive. */
static void owned_add(FxEntity handle)
{
	if (!(handle.slot[0] | handle.slot[1]) || fun_ufo_owns(handle.slot)) return;
	for (int i = 0; i < K_OWNED_MAX; ++i)
		if (!object_of(s_owned[i])) {
			s_owned[i] = handle;
			return;
		}
}

/* 0x648c6..0x648dd: the player still sits in the helicopter. FUN_0016395b retires the spawner's waiting slot
 * (v0.6 0x141040, here g_vsOld) and the helicopter is parked there; the tracked vehicle g_vsLast (v0.6 0x141060)
 * is not touched. The 30-frame sweep of veh_spawn_tick deletes the parked helicopter once the player leaves it. */
static void hand_back(FxEntity player)
{
	FxEntity waiting = {{g_vsOld[0], g_vsOld[1]}};
	(void)retire(&waiting, player); /* 0x648d0: FUN_0016395b(0x141040, player) */
	g_vsOld[0] = s_heli.slot[0];     /* 0x648dd: 0x141040 := 0x146608 */
	g_vsOld[1] = s_heli.slot[1];
}

/* FUN_00164827: the teardown. `player` is the handle block v0.6 passes in rdi. */
static void teardown(FxEntity player)
{
	uintptr_t ufo = object_of(s_ufo);  /* 0x64834 */
	uintptr_t heli = object_of(s_heli); /* 0x64840 */
	s_flight = 0;                       /* 0x64852 */
	if (ufo) handle_native(H_DETACH, s_ufo, 1, 1, 4); /* 0x6485c..0x64876 */
	owned_remove(s_ufo);                /* 0x64885 */
	typed_delete(&s_ufo, K_TYPE_OBJECT); /* 0x64890 */
	if (heli && (fx_read32(heli + K_TYPE) & 0xffu) == K_TYPE_VEHICLE) set_visible(heli, &s_heli, K_SHOW); /* 0x64895.. 0x648ae */
	if (retire(&s_heli, player) == 0) hand_back(player); /* 0x648bd..0x648dd */
	s_ufo = s_oldveh = (FxEntity){{0, 0}}; /* 0x648fd */
	s_state = s_stamp = s_reseat = 0;       /* 0x64905 */
	s_heli = (FxEntity){{0, 0}};
	s_spawn_id = s_refused = 0;
	g_funFlyUfo = 0; /* 0x6490d */
}

/* The ways out that v0.6 announces with FUN_0015c645(6) before FUN_00164827: 0x5b1f (reached from 0x59e9, 0x5a92 and
 * the wait limit at 0x5b19) and 0x6a9d (the full queue at 0x5be7). The port's sound queue is that facility. */
static void teardown_notify(FxEntity player)
{
	fx_sound_fail(); /* FUN_0015c645(6) */
	teardown(player);
}

/* 0x5afe..0x5b19: (frame - stamp) unsigned below the limit -> keep waiting; at the limit the UFO is switched off. */
static int expired(uint32_t limit)
{
	return (uint32_t)((uint32_t)g_frame - (uint32_t)s_stamp) >= limit;
}

/* State 2 search (0x5df7..0x5e68): v0.6 walks the Spooner ring (32 entries at 0x146640) from the index noted at
 * the request to its write index and takes the newest entry whose model key is the prop (0x5e46). The open
 * Spooner has no ring: the result of the request itself is the candidate, a new object id whose handle has the
 * prop model. Anything else leaves the handle as it was. */
static void adopt_prop(void)
{
	if (spooner_spawn_state() != SPOONER_SPAWN_IDLE) return;
	uint32_t id = spooner_spawn_object_id();
	if (!id || id == s_spawn_id) return;
	uint64_t h[2] = {0, 0};
	spooner_spawn_handle(h);
	FxEntity handle = {{h[0], h[1]}};
	if ((h[0] | h[1]) && model_of(handle) == K_UFO_PROP) s_ufo = handle; /* 0x5e50..0x5e54 */
}

/* 0x5e85..0x5f5c: hang the prop under the helicopter. */
static void attach(void)
{
	const uint64_t args[14] = {
		s_ufo.slot[0], s_ufo.slot[1], /* vpermpd $0x4e over 0x146608: [prop, helicopter] */
		s_heli.slot[0], s_heli.slot[1],
		K_BONE, /* 0x5e98 */
		fx_xy(kAttach[0], kAttach[1]), fx_float(kAttach[2]), /* 0x5eb7: 32 bytes from .rodata 0xd4060 */
		fx_xy(kAttach[3], kAttach[4]), fx_float(kAttach[5]),
		0, 0, 0, 0, /* 0x5ea4..0x5eb5: slots 5..13 start as zero */
		K_ATTACH_TAIL, /* 0x5ee5 */
	};
	handle_native(H_FREEZE, s_ufo, 0, 0, 3); /* 0x5ef0 */
	uint64_t result[4] = {0, 0, 0, 0};
	fx_native(H_ATTACH, args, 14, result); /* 0x5f13 */
	handle_native(H_COLLISION, s_ufo, 0, 1, 5); /* 0x5f1f */
	owned_add(s_ufo); /* 0x5f31 */
	s_state = 4;      /* 0x5f36 */
}

/* 0x62b0..0x6322: the player is not in the helicopter. */
static void reseat(FxEntity player, uintptr_t heli)
{
	uint32_t elapsed = (uint32_t)((uint32_t)g_frame - (uint32_t)s_stamp);
	if (elapsed < K_RESEAT_DELAY || g_warp.active || s_reseat) { /* 0x62be, 0x62c7, 0x62d4 -> 0x6a70 */
		if (elapsed >= K_RESEAT_TIMEOUT) teardown_notify(player); /* 0x6a78 -> 0x5b0f -> 0x5b1f */
		return;
	}
	s_reseat = 1; /* 0x62e1 */
	float x, y;
	world_point(heli, &x, &y, 0); /* 0x62eb..0x6311 */
	warp_seat(x, y, player.slot, (intptr_t)heli, -1); /* 0x6317..0x631d, FUN_0015c99e */
}

int32_t fun_ufo_flight(void)
{
	return s_flight;
}

void fun_ufo_tick(void)
{
	if (g_tp.active) g_funFlyUfo = 0; /* 0x5996..0x599f */
	if (!s_state && !g_funFlyUfo) return; /* 0x59a9..0x59c3 */
	FxEntity player;
	if (!fx_player(&player)) return; /* 0x59c9..0x59e3 */
	if (!g_funFlyUfo) { /* 0x59e9 -> 0x5b1f */
		teardown_notify(player);
		return;
	}
	FxEntity vehicle = {{0, 0}};
	player_vehicle(player, &vehicle); /* 0x59f6..0x5a20 */
	uintptr_t heli = object_of(s_heli); /* 0x5a25 */
	uintptr_t ufo = object_of(s_ufo);   /* 0x5a31 */
	int in_heli = heli != 0 && heli == object_of(vehicle); /* 0x5a43..0x5a5d */

	if (s_state == 1) { /* 0x5a65 -> 0x5abb */
		FxEntity active = {{g_vsLast[0], g_vsLast[1]}};
		if (model_of(active) == K_HELI_MODEL && !same(active, s_oldveh)) { /* 0x5ad1..0x5af8 */
			s_heli = active; /* 0x5dc4 */
			s_state = 2;     /* 0x5dd2 */
			s_stamp = g_frame; /* 0x5ddc */
		} else if (expired(K_WAIT)) {
			teardown_notify(player); /* 0x5b19 -> 0x5b1f */
		}
		return;
	}
	if (s_state == 0) { /* 0x5a6a */
		uint64_t ok[4] = {0, 0, 0, 0};
		const uint64_t model[2] = {K_UFO_PROP, 0};
		fx_native(H_MODEL_VALID, model, 2, ok); /* 0x5a72..0x5a81, FUN_0015d01a */
		if (!(ok[0] & 1u)) { /* 0x5a90 -> 0x5b1f */
			teardown_notify(player);
			return;
		}
		/* Do not overwrite another menu or loader request while the spawner is busy. */
		if (g_vsIdx != -1 || *(volatile uintptr_t*)&g_vsReq) {
			teardown_notify(player);
			return;
		}
		g_vsIdx = K_HELI_INDEX; /* 0x5aad */
		s_oldveh.slot[0] = g_vsLast[0]; /* 0x5c6c..0x5c7c */
		s_oldveh.slot[1] = g_vsLast[1];
		s_stamp = g_frame; /* 0x5c8a */
		s_state = 1;      /* 0x5c92 */
		return;
	}
	/* states 2, 3 and 4: 0x5b39..0x5b4c */
	if (!heli || !(s_state < 3 || in_heli)) {
		teardown(player); /* 0x6aa5 */
		return;
	}
	if (s_state == 3) { /* 0x5b52 -> 0x5df7 */
		if (!ufo) {
			adopt_prop();
			if (!object_of(s_ufo)) { /* 0x5e6a..0x5e7f */
				if (expired(K_WAIT)) teardown_notify(player); /* 0x5e7f -> 0x5afe -> 0x5b1f */
				return;
			}
		}
		attach();
		return;
	}
	if (s_state == 4) { /* 0x5f61..0x5f74 */
		if (!ufo) teardown(player);
		return;
	}
	/* state 2 */
	if (!in_heli) { /* 0x5b64 -> 0x62b0 */
		reseat(player, heli);
		return;
	}
	float pos[3];
	world_point(heli, &pos[0], &pos[1], &pos[2]); /* 0x5b6c..0x5bab */
	s_spawn_id = spooner_spawn_object_id(); /* v0.6 notes the ring index here: 0x5bed */
	if (!spooner_spawn_request_loose_at(K_UFO_PROP, pos)) { /* 0x5be0: 0 there means a full queue */
		if (++s_refused >= K_WAIT) teardown_notify(player); /* v0.6 at once: 0x5be7 -> 0x6a9d */
		return;
	}
	s_refused = 0;
	set_visible(heli, &s_heli, K_HIDE); /* 0x5bb1: the helicopter body disappears under the UFO */
	s_flight = 1;                /* 0x5bbd */
	s_state = 3;              /* 0x5bf9 */
	s_stamp = g_frame;        /* 0x5ddc */
}

#ifdef FUN_UFO_TEST
void fun_ufo_reset(void)
{
	s_state = s_stamp = s_reseat = s_flight = 0;
	s_heli = s_ufo = s_oldveh = (FxEntity){{0, 0}};
	s_spawn_id = s_refused = 0;
	for (int i = 0; i < K_OWNED_MAX; ++i) s_owned[i] = (FxEntity){{0, 0}};
}

int32_t fun_ufo_state(void) { return s_state; }
int32_t fun_ufo_flight_word(void) { return s_flight; }
int32_t fun_ufo_stamp(void) { return s_stamp; }
int32_t fun_ufo_reseat(void) { return s_reseat; }
void fun_ufo_heli(uint64_t out[2]) { out[0] = s_heli.slot[0]; out[1] = s_heli.slot[1]; }
void fun_ufo_ufo(uint64_t out[2]) { out[0] = s_ufo.slot[0]; out[1] = s_ufo.slot[1]; }
void fun_ufo_old(uint64_t out[2]) { out[0] = s_oldveh.slot[0]; out[1] = s_oldveh.slot[1]; }
/* The code-pointer test of set_visible for a host test: no game address is involved. */
int fun_ufo_test_code_ok(uint64_t p) { return code_ok(p); }
/* FUN_00164aa7 for a test handle: the flight itself lists at most one entity, the roster bound needs more. */
void fun_ufo_test_add(const uint64_t handle[2]) { owned_add((FxEntity){{handle[0], handle[1]}}); }
#endif
