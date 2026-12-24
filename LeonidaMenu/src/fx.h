#ifndef OL_FX_H
#define OL_FX_H
/* Shared effect contract for the v0.6 area modules (self/fun/bodyguard/spooner/consumables/weapon).
 * Effect code calls the game ONLY through these functions, so the same source runs on the PS5 (fx.c)
 * and in host tests (tests/fx_host_stub.c records every call).
 *
 * Native ABI of GTA VI PPSA38500 01.002.001 (see natives.h): arguments are raw 64-bit slots.
 *   Entity      = 2 slots (fx entity slot[0], slot[1])
 *   Vector3 arg = 2 slots: fx_xy(x, y) then fx_float(z)
 *   float       = fx_float(v) (zero-extended binary32), int/BOOL/Hash = the value
 *   Vector3 result = floats x,y,z,w packed in out[0..1] (use fx_vec3) */
#include <stdint.h>
typedef struct FxEntity { uint64_t slot[2]; } FxEntity;
typedef struct FxVec3 { float x, y, z; } FxVec3;
typedef struct FxLos { int hit; float x, y, z; } FxLos;
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]); /* out may be 0 */
uint64_t fx_float(float v);
uint64_t fx_xy(float x, float y);
FxVec3 fx_vec3(const uint64_t out[4]);
int fx_valid(FxEntity e);                 /* non-zero handle */
int fx_player(FxEntity* out);             /* PLAYER_PED_ID; 0 when there is none */
int fx_coords(FxEntity e, FxVec3* out);   /* GET_ENTITY_COORDS; 0 on a zero handle */
int fx_exists(FxEntity e);                /* DOES_ENTITY_EXIST; 0 on a zero handle */
uint64_t fx_model(FxEntity e);            /* GET_ENTITY_MODEL; 0 on a zero handle */
/* Read-only probes. The handlers follow the same PS5 native ABI used above. */
int fx_heading(FxEntity e, float* out);   /* GET_ENTITY_HEADING; 0 on invalid result */
int fx_water_height(float x, float y, float z, float* out); /* GET_WATER_HEIGHT; 1 with water height */
int fx_los(float ax, float ay, float az, float bx, float by, float bz,
           const uint64_t* ignore, uint32_t flags, FxLos* out); /* 1 when completed; out->hit separates hit/miss */
/* Entities within radius metres of the player, nearest first, player excluded. Returns the count. */
int fx_nearby_peds(float radius, FxEntity* out, int max);
int fx_nearby_vehicles(float radius, FxEntity* out, int max);
void fx_sound_ok(void);
void fx_sound_fail(void);
/* Plain game function (not a native) with 0..6 register arguments. The Spooner object creator (0x1fd8210) also reads
 * four 32-byte aggregates from the stack (v0.6 .text 0x6585d..0x6586f zeroes rsp+0/+0x20/+0x40/+0x60 before the call),
 * so for that one address the call carries a zero stack tail. Returns the low 64 bits of rax. */
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n);
/* Same call shape, but up to ten integer arguments. SysV passes the first six in registers and the
 * rest on the stack, which this wrapper does by using a ten-argument function pointer. Needed by rows
 * whose v0.6 call site passes more than six (for example the 9-argument racket grant). */
uint64_t fx_call10(uintptr_t fn, const uint64_t* args, int n);
/* Both integer return registers: rax and rdx. The ped create machine returns its result through
 * rax plus a second value in edx (v0.6 .text 0x65d1c callers read both). */
typedef struct FxPair { uint64_t rax, rdx; } FxPair;
FxPair fx_call_pair(uintptr_t fn, const uint64_t* args, int n);
/* Four integer arguments, then a zeroed MEMORY aggregate. The historic tail60
 * name is not a size: the two observed outgoing ped blocks total 0x40. */
#define FX_PED_TAIL_BYTES 0x40
uint64_t fx_call_tail20(uintptr_t fn, const uint64_t* args, int n);
uint64_t fx_call_tail60(uintptr_t fn, const uint64_t* args, int n);
uint64_t fx_read64(uintptr_t addr);
uint32_t fx_read32(uintptr_t addr);
/* Schrijven naar spelgeheugen. Nodig voor rijen die een veld in een game-object moeten
 * zetten en later moeten terugzetten (No recoil, No sway, Forcefield, Focus on any model).
 * Alleen gebruiken op een adres dat uit een bewezen v0.6-aanroep komt, nooit op een gok. */
void fx_write8(uintptr_t addr, uint8_t value);
void fx_write16(uintptr_t addr, uint16_t value);
void fx_write32(uintptr_t addr, uint32_t value);
/* Spelhandle (2 lanes) naar het entiteitsobject. 0 als de handle leeg is. Bewezen pad:
 * runtime.c gebruikt hetzelfde adres voor de voertuig- en bewakerflows. */
uintptr_t fx_entity_from_handle(const uint64_t* handle);
/* Ray zoals de v0.6-wrapper 0x5ebd4 hem doet: LOS-probe 0x70d06f0 (8 slots) en
 * GET_SHAPE_TEST_RESULT 0x70cf0a0 (6 slots, uitvoerpointers als slotwaarden). Geeft 1 bij
 * een treffer (status 2 en hit). hit_pos mag NULL zijn; anders krijgt het het raakpunt. */
int fx_ray(float ax, float ay, float az, float bx, float by, float bz,
           const uint64_t* ignore, uint32_t flags, float* hit_pos);
#endif
