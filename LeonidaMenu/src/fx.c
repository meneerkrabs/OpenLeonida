/* Effect core for the PS5 target (contract: fx.h). The v0.6 area modules reach the game only through this file;
 * tests/fx_host_stub.c stands in for it in their host tests.
 *
 * Nothing here is new knowledge about the game. Game addresses come from offsets.h/natives.h by name, the pool
 * layouts live in fx_scan.c (each offset cited there), and every call below follows a call the menu already makes
 * on the console; the comment says which one. Runs on the script thread, like all native calls of the menu. */
#include "fx.h"
#include "fx_scan.h"
#include "offsets.h"
#include "runtime.h"

/* natives.h nat_result: zeroed 32-byte result, slot count as given. A null handler, a negative slot count, or
 * slots without an args pointer are refused (zeroed result) instead of handed to the game. */
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
	NativeResult result = {{0, 0, 0, 0}};
	if (handler && slots >= 0 && (args || !slots)) result = nat_result(handler, args, slots);
	if (!out) return;
	for (int i = 0; i < 4; ++i) out[i] = result.slot[i];
}

/* natives.h nat_float: binary32 bits in the low half of a zeroed slot */
uint64_t fx_float(float v)
{
	return nat_float(v);
}

/* teleport.c warp_tick: `float xy_values[2] = {x, y}; __builtin_memcpy(&xy, xy_values, sizeof(xy));`
 * (a union here, so no memcpy can be emitted) */
uint64_t fx_xy(float x, float y)
{
	union {
		float f[2];
		uint64_t u;
	} bits = {.f = {x, y}};
	return bits.u;
}

/* natives.h nat_vec3: the handler writes four contiguous floats at the start of the result */
FxVec3 fx_vec3(const uint64_t out[4])
{
	union {
		uint64_t u[2];
		float f[4];
	} bits = {.u = {0, 0}};
	if (out) {
		bits.u[0] = out[0];
		bits.u[1] = out[1];
	}
	return (FxVec3){bits.f[0], bits.f[1], bits.f[2]};
}

/* hook_vehicle.inc veh_valid */
int fx_valid(FxEntity e)
{
	return (e.slot[0] | e.slot[1]) != 0;
}

/* hook_vehicle.inc veh_player: nat_result(NATIVE_PLAYER_PED_ID, 0, 0), both result slots are the Entity.
 * tools/game/native_handlers.tsv: 0x707c1d0 PLAYER_PED_ID () -> Entity */
int fx_player(FxEntity* out)
{
	if (!out) return 0;
	NativeResult r = nat_result(NATIVE_PLAYER_PED_ID, 0, 0);
	out->slot[0] = r.slot[0];
	out->slot[1] = r.slot[1];
	return fx_valid(*out);
}

/* hook_vehicle.inc veh_coords: args {e0, e1, 1}, 3 slots, result through nat_vec3.
 * tools/game/native_handlers.tsv: 0x6f5d2e0 GET_ENTITY_COORDS (Entity p0, BOOL alive) -> Vector3 */
int fx_coords(FxEntity e, FxVec3* out)
{
	if (!out || !fx_valid(e)) return 0;
	uint64_t args[] = {e.slot[0], e.slot[1], 1};
	NativeVector3 v = nat_vec3(NATIVE_GET_ENTITY_COORDS, args, 3);
	out->x = v.x;
	out->y = v.y;
	out->z = v.z;
	return 1;
}

int fx_exists(FxEntity e)
{
	if (!fx_valid(e)) return 0;
	uint64_t args[] = {e.slot[0], e.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(UINT64_C(0x6f5d230), args, 2, out);
	return (out[0] & 0xffu) != 0;
}

uint64_t fx_model(FxEntity e)
{
	if (!fx_valid(e)) return 0;
	uint64_t args[] = {e.slot[0], e.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(UINT64_C(0x6f5c1a0), args, 2, out);
	return out[0];
}

static int fx_finite(float v)
{
	uint32_t u;
	__builtin_memcpy(&u, &v, sizeof u);
	return (u & 0x7f800000u) != 0x7f800000u;
}

/* GET_ENTITY_HEADING: two entity slots, result float bits in lane 0. */
int fx_heading(FxEntity e, float* out)
{
	if (!out || !fx_valid(e)) return 0;
	uint64_t args[] = {e.slot[0], e.slot[1]};
	uint64_t r[4] = {0, 0, 0, 0};
	fx_native(UINT64_C(0x6f5eaf0), args, 2, r);
	uint32_t bits = (uint32_t)r[0];
	float v;
	__builtin_memcpy(&v, &bits, sizeof v);
	if (!fx_finite(v) || v < -360.0f || v > 360.0f) return 0;
	*out = v;
	return 1;
}

/* GET_WATER_HEIGHT: packed XY, float Z, pointer to u64 height; lane 0 low byte bool. */
int fx_water_height(float x, float y, float z, float* out)
{
	if (!out) return 0;
	uint64_t height = 0;
	uint64_t args[] = {fx_xy(x, y), fx_float(z), (uint64_t)(uintptr_t)&height};
	uint64_t r[4] = {0, 0, 0, 0};
	fx_native(UINT64_C(0x71731e0), args, 3, r);
	if (!(r[0] & 0xffu)) return 0;
	uint32_t bits = (uint32_t)height;
	float v;
	__builtin_memcpy(&v, &bits, sizeof v);
	if (!fx_finite(v)) return 0;
	*out = v;
	return 1;
}

/* Completed shape-test LOS: 1 even for a clean miss; out->hit tells which. */
int fx_los(float ax, float ay, float az, float bx, float by, float bz,
           const uint64_t* ignore, uint32_t flags, FxLos* out)
{
	if (!out) return 0;
	uint64_t start[8] = {
		fx_xy(ax, ay), fx_float(az), fx_xy(bx, by), fx_float(bz),
		flags, ignore ? ignore[0] : 0, ignore ? ignore[1] : 0, 0,
	};
	uint64_t id[4] = {0, 0, 0, 0};
	fx_native(GAME_SHAPE_TEST_LOS_PROBE, start, 8, id);
	int32_t hit = 0;
	float pos[3] = {0.0f, 0.0f, 0.0f};
	float material[4] = {0, 0, 0, 0};
	float normal[4] = {0, 0, 0, 0};
	uint64_t result[6] = {
		id[0], (uint64_t)(uintptr_t)&hit, (uint64_t)(uintptr_t)pos,
		(uint64_t)(uintptr_t)material, (uint64_t)(uintptr_t)normal, 0,
	};
	uint64_t r[4] = {0, 0, 0, 0};
	fx_native(GAME_SHAPE_TEST_RESULT, result, 6, r);
	if ((r[0] & 0xffu) != 2u) return 0;
	out->hit = hit != 0;
	out->x = out->hit ? pos[0] : 0.0f;
	out->y = out->hit ? pos[1] : 0.0f;
	out->z = out->hit ? pos[2] : 0.0f;
	if (out->hit && (!fx_finite(out->x) || !fx_finite(out->y) || !fx_finite(out->z))) return 0;
	return 1;
}

/* Pool objects -> Entity handles, in order; an object the game gives no handle for is dropped.
 * teleport.c warp_tick (ped pool object) and hook_vehicle.inc / runtime.c warp_seat (vehicle pool object):
 * `uint64_t entity[4] = {0}; ((void (*)(uintptr_t, uint64_t*, int))GAME_HANDLE_FROM_ENTITY)(object, entity, 2);` */
static int fx_handles(const FxScanHit* hits, int n, FxEntity* out)
{
	int stored = 0;
	for (int i = 0; i < n; ++i) {
		uint64_t entity[4] = {0, 0, 0, 0};
		if (!hits[i].object) continue;
		((void (*)(uintptr_t, uint64_t*, int))(uintptr_t)GAME_HANDLE_FROM_ENTITY)(hits[i].object, entity, 2);
		if (!(entity[0] | entity[1])) continue;
		out[stored].slot[0] = entity[0];
		out[stored].slot[1] = entity[1];
		++stored;
	}
	return stored;
}

/* hook_esp.inc esp_tick: local = *(uint8_t**)GAME_LOCAL_PED_POINTER, pool = *(uint8_t**)GAME_PED_POOL, both must
 * be set; the origin is the local ped object's own world point and that object is the one left out. */
int fx_nearby_peds(float radius, FxEntity* out, int max)
{
	if (!out || max <= 0) return 0;
	const uint8_t* local = *(const uint8_t* const*)(uintptr_t)GAME_LOCAL_PED_POINTER;
	const FxPool* pool = *(const FxPool* const*)(uintptr_t)GAME_PED_POOL;
	float origin[3];
	if (!local || !pool || !fx_scan_ped_origin(local, origin)) return 0;
	FxScanHit hits[FX_SCAN_MAX];
	int n = fx_scan_peds(pool, local, origin, radius, hits, max);
	return fx_handles(hits, n, out);
}

/* teleport.c warp_tick case 9 (nearest vehicle): pool = *(TeleportPool**)GAME_VEHICLE_POOL, the player position
 * comes from GET_ENTITY_COORDS of PLAYER_PED_ID. Per fx.h only the player is excluded, so the vehicle the player
 * sits in IS returned (skip = 0); a module that must spare it compares against GET_VEHICLE_PED_IS_IN itself. */
int fx_nearby_vehicles(float radius, FxEntity* out, int max)
{
	if (!out || max <= 0) return 0;
	const FxPool* pool = *(const FxPool* const*)(uintptr_t)GAME_VEHICLE_POOL;
	if (!pool) return 0;
	FxEntity player;
	FxVec3 pos;
	if (!fx_player(&player) || !fx_coords(player, &pos)) return 0;
	FxScanHit hits[FX_SCAN_MAX];
	int n = fx_scan_vehicles(pool, 0, pos.x, pos.y, radius, hits, max);
	return fx_handles(hits, n, out);
}

/* runtime.c sound (0x127f0) = sound_hash(kMenuSound[id]), queued for the script thread.
 * sound(3): kMenuSound[3], the menu's confirm sound (teleport_model.inc model_tick on a successful spawn).
 * sound(6): kMenuSound[6], the menu's refusal sound (teleport_model.inc model_tick `failed:`). */
void fx_sound_ok(void)
{
	sound(3);
}
void fx_sound_fail(void)
{
	sound(6);
}

/* Plain game function call. The four 32-byte integer aggregates of the Spooner creator are MEMORY class in the
 * x86-64 SysV ABI: they are passed on the stack, which is why this one address has its own call shape. */
typedef struct { _Alignas(32) uint64_t w[4]; } FxStack32;
typedef uint64_t (*FxRaw6)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*FxRawStack)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                              FxStack32, FxStack32, FxStack32, FxStack32);
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
	if (!fn || n < 0 || n > 6 || (n && !args)) return 0;
	uint64_t a[6] = {0};
	for (int i = 0; i < n; ++i) a[i] = args[i];
	if (fn == GAME_SPOONER_OBJECT_CREATE) { /* v0.6 .text 0x65841..0x65877 */
		if (n != 5) return UINT32_MAX;
		const FxStack32 z = {{0}};
		return ((FxRawStack)fn)(a[0], a[1], a[2], a[3], a[4], a[5], z, z, z, z);
	}
	return ((FxRaw6)fn)(a[0], a[1], a[2], a[3], a[4], a[5]);
}
/* Ten integer arguments: six in registers, four on the stack, as the SysV ABI prescribes. */
typedef uint64_t (*FxRaw10)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                            uint64_t, uint64_t, uint64_t, uint64_t);
uint64_t fx_call10(uintptr_t fn, const uint64_t* args, int n)
{
	if (!fn || n < 0 || n > 10 || (n && !args)) return 0;
	uint64_t a[10] = {0};
	for (int i = 0; i < n; ++i) a[i] = args[i];
	return ((FxRaw10)fn)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9]);
}

/* rax:rdx as one 16-byte integer aggregate, which is how SysV returns two integer registers. */
FxPair fx_call_pair(uintptr_t fn, const uint64_t* args, int n)
{
	FxPair out = {0, 0};
	if (!fn || n < 0 || n > 6 || (n && !args)) return out;
	uint64_t a[6] = {0};
	for (int i = 0; i < n; ++i) a[i] = args[i];
	typedef FxPair (*FxRawPair)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
	out = ((FxRawPair)fn)(a[0], a[1], a[2], a[3], a[4], a[5]);
	return out;
}

/* v0.6 .text 0x65941/48 and 0x9bc11/18 save rax and low edx; acceptance
 * tests eax only. At 0x65974/7a and 0x9bc3c/42 the caller stores two zero
 * ymm blocks at pre-call rsp + 0x20 and + 0 (SysV callee rsp + 0x28/+8).
 * Both frames also zero rsp+0x40 (rbp-0x40 / rbp-0x30), hence 0x60 bytes
 * in those frames. At 0x3a05c..0x3a08d the same call explicitly reserves
 * and pops only 0x40. Only the common 0x40 is part of this wrapper.
 * rdi=&prepared, esi=0, rdx=scratch. The callee's read extent, meaning of
 * the zero fields and required scratch size are not measured on console. */
typedef struct { _Alignas(32) uint64_t w[8]; } FxStack64;
_Static_assert(sizeof(FxStack32) == 32 && _Alignof(FxStack32) == 32, "short tail");
_Static_assert(sizeof(FxStack64) == FX_PED_TAIL_BYTES && _Alignof(FxStack64) == 32, "ped start tail");
typedef uint64_t (*FxRawTail20)(uint64_t, uint64_t, uint64_t, uint64_t, FxStack32);
typedef uint64_t (*FxRawTail60)(uint64_t, uint64_t, uint64_t, uint64_t, FxStack64);
uint64_t fx_call_tail20(uintptr_t fn, const uint64_t* args, int n)
{
	if (!fn || n < 0 || n > 4 || (n && !args)) return 0;
	uint64_t a[4] = {0};
	for (int i = 0; i < n; ++i) a[i] = args[i];
	const FxStack32 z = {{0}};
	return ((FxRawTail20)fn)(a[0], a[1], a[2], a[3], z);
}
uint64_t fx_call_tail60(uintptr_t fn, const uint64_t* args, int n)
{
	if (!fn || n < 0 || n > 4 || (n && !args)) return 0;
	uint64_t a[4] = {0};
	for (int i = 0; i < n; ++i) a[i] = args[i];
	const FxStack64 z = {{0}};
	return ((FxRawTail60)fn)(a[0], a[1], a[2], a[3], z);
}

uint64_t fx_read64(uintptr_t addr) { return *(const volatile uint64_t*)addr; }
uint32_t fx_read32(uintptr_t addr) { return *(const volatile uint32_t*)addr; }
void fx_write8(uintptr_t addr, uint8_t value) { *(volatile uint8_t*)addr = value; }
void fx_write16(uintptr_t addr, uint16_t value) { *(volatile uint16_t*)addr = value; }
void fx_write32(uintptr_t addr, uint32_t value) { *(volatile uint32_t*)addr = value; }

/* Spelhandle naar entiteit. Het adres is hetzelfde als GAME_ENTITY_FROM_HANDLE in offsets.h,
 * dat de voertuig- en bewakerflows al gebruiken; hier staat het los, zodat een module die
 * offsets.h niet includeert het ook kan pakken. */
uintptr_t fx_entity_from_handle(const uint64_t* handle)
{
	if (!handle || !(handle[0] | handle[1])) return 0;
	return ((uintptr_t (*)(const void*))(uintptr_t)GAME_ENTITY_FROM_HANDLE)(handle);
}

/* Ray: LOS-probe plus uitslag. De twee aanroepen en de uitvoerpointers volgen de v0.6-wrapper
 * 0x5ebd4 (self_swim.c gebruikt hetzelfde paar op 0x40642). */
int fx_ray(float ax, float ay, float az, float bx, float by, float bz,
           const uint64_t* ignore, uint32_t flags, float* hit_pos)
{
	uint64_t start[8] = {
		fx_xy(ax, ay), fx_float(az),
		fx_xy(bx, by), fx_float(bz),
		flags,
		ignore ? ignore[0] : 0, ignore ? ignore[1] : 0, 0,
	};
	uint64_t id[4] = {0, 0, 0, 0};
	fx_native(GAME_SHAPE_TEST_LOS_PROBE, start, 8, id);

	int32_t hit = 0;
	float pos[3] = {0.0f, 0.0f, 0.0f};
	float material[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	float normal[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	uint64_t result[6] = {
		id[0],
		(uint64_t)(uintptr_t)&hit, (uint64_t)(uintptr_t)pos,
		(uint64_t)(uintptr_t)material, (uint64_t)(uintptr_t)normal, 0,
	};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(GAME_SHAPE_TEST_RESULT, result, 6, out);

	int ok = ((int32_t)out[0] == 2 && hit != 0);
	if (ok && hit_pos) {
		hit_pos[0] = pos[0]; hit_pos[1] = pos[1]; hit_pos[2] = pos[2];
	}
	return ok;
}
