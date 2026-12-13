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
void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4]); /* out may be 0 */
uint64_t fx_float(float v);
uint64_t fx_xy(float x, float y);
FxVec3 fx_vec3(const uint64_t out[4]);
int fx_valid(FxEntity e);                 /* non-zero handle */
int fx_player(FxEntity* out);             /* PLAYER_PED_ID; 0 when there is none */
int fx_coords(FxEntity e, FxVec3* out);   /* GET_ENTITY_COORDS; 0 on a zero handle */
/* Entities within radius metres of the player, nearest first, player excluded. Returns the count. */
int fx_nearby_peds(float radius, FxEntity* out, int max);
int fx_nearby_vehicles(float radius, FxEntity* out, int max);
void fx_sound_ok(void);
void fx_sound_fail(void);
/* Plain game function (not a native) with 0..6 register arguments. The Spooner object creator (0x1fd8210) also reads
 * four 32-byte aggregates from the stack (v0.6 .text 0x6585d..0x6586f zeroes rsp+0/+0x20/+0x40/+0x60 before the call),
 * so for that one address the call carries a zero stack tail. Returns the low 64 bits of rax.
 * GAME_APPEARANCE_APPLY (0x6048470) reads two such aggregates: n must be 6 (request id, mode, then nothing in
 * rdx..r9) and both callback objects arrive zeroed (v0.6 .text 0x5fc32..0x5fc54); another count returns 0. */
uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n);
uint64_t fx_read64(uintptr_t addr);
uint32_t fx_read32(uintptr_t addr);
/* Schrijven naar spelgeheugen. Nodig voor rijen die een veld in een game-object moeten
 * zetten en later moeten terugzetten (No recoil, No sway, Forcefield, Focus on any model).
 * Alleen gebruiken op een adres dat uit een bewezen v0.6-aanroep komt, nooit op een gok.
 * De breedste schrijfactie die past bij de v0.6-instructie: fx_write8 bij een movb (Self > Stance "Crouch",
 * v0.6 .text 0x8cebc), niet een breder woord dat de buurbytes meeneemt. */
void fx_write8(uintptr_t addr, uint8_t value);
void fx_write16(uintptr_t addr, uint16_t value);
void fx_write32(uintptr_t addr, uint32_t value);
#endif
