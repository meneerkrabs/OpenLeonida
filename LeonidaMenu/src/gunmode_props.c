/* Prop table and Objects mode (gun mode 10) of the v0.6 Weapon Menu. See gunmode_props.h.
 *
 * EVIDENCE. leonida06-menu.elf, FUN_00195f54 .text 0x95f54..0x98a1e (decompile: functions/0x195f54.c). Natives go
 * through FUN_0015b9cf / FUN_0019cbe9 with the game image offset in edi, so the H_ handlers below are offset +
 * 0x400000 (the convention of tools/game/native_handlers.tsv). A_ addresses are pointer reads and naked calls: no bias.
 *
 *   0x98b58  mode 10: cmpl $0xa, r12d (the effective mode, see gunmode_modes.c) with the slider word 0x182590
 *   0x98b5e  slider <= 0       -> random   (jle 0x98c39)
 *   0x98b6b  slider > 0x31     -> random   (jg  0x98c39)
 *   0x98b7a  slider 1..49      -> index = slider - 1
 *   0x98c39  random: FUN_00164185(0x31): xorshift32 of .data 0x118ff0, result % 49
 *   0x98c43..0x98cb0  spawn = aimStart + 2.0 * dir (.rodata 0xd37bc); velocity (0x98c8c..0x98ca8) = 35.0 * dir.xy
 *            (.rodata 0xd37f4), 35.0 * dir.z + 2.0 for z; FUN_0019d302: at least two free queue slots, else refused
 *   0x98cb9..0x98cea  entry = 0xfb260 + 16 * index: u64 model, u16 name offset (+8) into the pool at 0xfafe0;
 *            FUN_001649b1(model, &spawn, &velocity, 0, name) queues the spawn, 0 = refused -> sound(6) (0x98d31)
 *   0x98cf3..0x98d26  accepted: pending counter 0x1825bc + 1, stamp 0x182634 = frame | 1
 *   0x96634..0x96669  any mode but 10 clears the counter (0x96669); mode 10: (frame - stamp + 1) > 0x12c (0x258 with
 *            an FPS patch) clears it (0x96660). Both only run when the block runs at all: the OR gate at 0x95f54..0x95fbe
 *            does not contain the word 0x1825bc, so with Gun mode Off and every other row off a stale counter stays
 *   0x968ed..0x9699c  while the counter is set: the next spawned object (type byte 4 at +0x30) within 8 m (64.0,
 *            .rodata 0xd3608, strictly) of the player gets FUN_0016c56f(35 dir.x, 35 dir.y, 35 dir.z + 2,
 *            handle, 1): native 0x6c8f5f0 {handle}, then SET_ENTITY_VELOCITY 0x6b61490 4 slots; counter - 1
 *
 * Deviations from v0.6, all listed:
 *   - the spawn goes through spooner_spawn.c (one request at a time, its own model request and the Spooner
 *     freeze finish), not through FUN_001649b1's four-entry queue and its ring of recent handles (0x146640): the
 *     prop is recognised as the object that spooner_spawn adopted after the request was accepted. With the Spooner
 *     "freeze" toggle on that finish freezes the prop, so the velocity then has no visible effect (v0.6 has the
 *     same freeze step in its own finish, FUN_00164d83 .text 0x651b1)
 *   - FUN_0019d302 (two free queue slots) is the single request slot of spooner_spawn_request_loose_at
 *   - the xorshift state is this module's own copy (v0.6 shares 0x118ff0 between every effect), seeded like it
 *   - the frame counter is the caller's (g_frame on the console); v0.6 reads 0x11a348 */
#include "gunmode_props.h"
#include "spooner_spawn.h"
#include "weapon_menu.h"

#define H_ENTITY_CONTROL 0x708f5f0u /* hash 0x0F1DF8CF8EFCEE52; v0.6 0x6c598 (FUN_0016c56f); 2 slots {handle} */
#define H_SET_VELOCITY 0x6f61490u    /* SET_ENTITY_VELOCITY; v0.6 0x6c5de (FUN_0016c56f); 4 slots */

#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5baf5: Entity -> object, FUN_0015bae8 (offsets.h) */

#define K_RNG_SEED 0x9e3779b9u    /* .data 0x118ff0 */
#define K_PROP_RANDOM_RANGE 0x31u /* 0x98c39: pushq $0x31 */
#define K_PROP_COUNT_LIMIT 0x31   /* 0x98b71: cmpl $0x31 */
#define K_MODE_OBJECTS 10         /* 0x96634: cmpl $0xa */
#define K_EXPIRE_LO 0x12cu        /* 0x96646: movl $0x12c, %edx: 300 frames */
#define K_EXPIRE_HI 0x258u        /* 0x9664b: movl $0x258, %esi: 600 frames with an FPS patch (cmovel at 0x96659) */
#define K_OBJECT_TYPE 4u          /* 0x9691f: cmpb $4, 0x30(%rax) */
#define K_AHEAD 2.0f              /* .rodata 0xd37bc: spawn distance along the aim, and the z lift of the velocity */
#define K_SPEED 35.0f             /* .rodata 0xd37f4 */
#define K_NEAR2 64.0f             /* .rodata 0xd3608: the prop must be nearer than 8 m (squared, xy) */

const GunmodeProp kGunmodeProps[GUNMODE_PROP_COUNT] = {
{0x54fb846b4b7d7821ull, "Bike ramp"}, /* 1 */
	{0x5bf44c7b7cc9fe4full, "Bowling ramp"}, /* 2 */
	{0xfb6b3117c230e686ull, "Explosive barrel"}, /* 3 */
	{0x5d78aec35ae39b98ull, "Explosive jerry can"}, /* 4 */
	{0xe76284a5dea5c857ull, "Explosive pumpkin"}, /* 5 */
	{0x87b6f2ea54816d80ull, "Exploding watermelon"}, /* 6 */
	{0xa547d832edf2e103ull, "Biohazard barrel"}, /* 7 */
	{0x0e1145537e1fb77cull, "Lawn flamingo"}, /* 8 */
	{0x992c7f4de2e27e16ull, "Inflatable flamingo"}, /* 9 */
	{0x068c16b76d9bed91ull, "Inflatable alligator"}, /* 10 */
	{0xa771f05517cd6fe8ull, "Stuffed alligator"}, /* 11 */
	{0x3cd0fb9012983d63ull, "Inflatable ice cube"}, /* 12 */
	{0xb76fdf33b290c7eaull, "Dinghy"}, /* 13 */
	{0xe5f2391d468c4722ull, "Beach ball"}, /* 14 */
	{0x2a416caecdfe9ac9ull, "Bowling ball"}, /* 15 */
	{0xa7106ed7d653ac1eull, "Cannon ball"}, /* 16 */
	{0x3505fbfe0f42198full, "Traffic cone"}, /* 17 */
	{0xf58da3b9f8cc282eull, "Portable toilet"}, /* 18 */
	{0x32486c93e6f55d94ull, "Toilet"}, /* 19 */
	{0x562d22a2b2a59d6aull, "Dumpster"}, /* 20 */
	{0xcf1460d522d05a67ull, "Shopping cart"}, /* 21 */
	{0x94a3f84147ae8483ull, "Hay bale"}, /* 22 */
	{0xa60020e0c5a8d3b3ull, "Garden gnome"}, /* 23 */
	{0x290e06789ac035a1ull, "Tiki statue"}, /* 24 */
	{0xc6bd7f71eabb3f0aull, "Jukebox"}, /* 25 */
	{0xe59f5e488a5ed79full, "Piano"}, /* 26 */
	{0x8fe45c3c4de4d871ull, "Soda machine"}, /* 27 */
	{0x8f05406f0830a899ull, "ATM"}, /* 28 */
	{0x8a71eb2c1c204212ull, "Fire hydrant"}, /* 29 */
	{0x339846d537db3765ull, "Mailbox"}, /* 30 */
	{0x4492d5e6432e8193ull, "Bench"}, /* 31 */
	{0x2c89e0d0dc2be180ull, "Sofa"}, /* 32 */
	{0x7b6178e02aee5083ull, "TV"}, /* 33 */
	{0xc1114394a87fb245ull, "Surfboard"}, /* 34 */
	{0x58fd5140111d2e7cull, "BBQ grill"}, /* 35 */
	{0xbfbe1f3f93a833ceull, "Coffin"}, /* 36 */
	{0x8015f102ccd47040ull, "Wheelchair"}, /* 37 */
	{0xcc9bee44b7cb88a4ull, "Skull"}, /* 38 */
	{0xced5a017fa6a2c9full, "Giant skull"}, /* 39 */
	{0xeb20ccf9e20a45e8ull, "Giant tyre"}, /* 40 */
	{0x725c3915dd86a26cull, "Donut"}, /* 41 */
	{0xac1e7338ab198c8eull, "Gold bar"}, /* 42 */
	{0x43ad0f7814c886a6ull, "Cash trolley"}, /* 43 */
	{0xd0eb066852f87a30ull, "Cash bin bag"}, /* 44 */
	{0xcc8b2ec5037e818dull, "Duffel bag"}, /* 45 */
	{0x37dc370ee2ede8fcull, "Shipping container"}, /* 46 */
	{0x6ef495cae5017fd8ull, "Street light"}, /* 47 */
	{0x66f8cac5c977f896ull, "Shark jaw"}, /* 48 */
	{0x21d04418acc5300dull, "Drum kit"}, /* 49 */
};

static uint32_t s_rng = K_RNG_SEED;
static int s_pending;          /* v0.6 0x1825bc, here 0 or 1: spooner_spawn takes one request at a time */
static uint32_t s_stamp;       /* v0.6 0x182634: frame | 1 of the accepted spawn */

#ifdef GUNMODE_PROPS_TEST
void gunmode_props_reset(void)
{
	s_rng = K_RNG_SEED;
	s_pending = 0;
	s_stamp = 0;
}
int gunmode_props_pending(void) { return s_pending; }
#endif

uint32_t gunmode_rng(uint32_t n)
{
	uint32_t x = s_rng;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	s_rng = x;
	return n ? x % n : 0u;
}

uint32_t gunmode_prop_pick(int32_t slider)
{
	if (slider > 0 && slider <= K_PROP_COUNT_LIMIT) return (uint32_t)(slider - 1); /* 0x98b7a: ebx = slider - 1 */
	return gunmode_rng(K_PROP_RANDOM_RANGE);                                        /* 0x98c39 */
}

int gunmode_props_throw(uint32_t frame, FxVec3 aimStart, FxVec3 dir)
{
	const uint32_t index = gunmode_prop_pick(g_weapon.propIndex); /* the row value word 0x182590 */
	const float at[3] = {K_AHEAD * dir.x + aimStart.x, K_AHEAD * dir.y + aimStart.y, K_AHEAD * dir.z + aimStart.z};
	if (!spooner_spawn_request_loose_at(kGunmodeProps[index].model, at)) return 0; /* 0x98d31: refusal sound */
	s_pending = 1;           /* 0x98cf3..0x98d17: counter + 1 */
	s_stamp = frame | 1u;    /* 0x98d1d..0x98d26 */
	return 1;
}

static uintptr_t resolve(FxEntity e)
{
	_Alignas(16) FxEntity handle = e;
	const uint64_t a[1] = {(uintptr_t)&handle};
	return fx_valid(e) ? (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, a, 1) : 0;
}

void gunmode_props_tick(uint32_t frame, int32_t mode, FxVec3 pos, FxVec3 dir, int fps)
{
	if (mode != K_MODE_OBJECTS) s_pending = 0; /* 0x96669 */
	else if (s_pending && frame - s_stamp + 1u > (fps ? K_EXPIRE_HI : K_EXPIRE_LO)) s_pending = 0; /* 0x96640..0x96667 */
	if (!s_pending) return;
	if (spooner_spawn_state() != SPOONER_SPAWN_IDLE) return; /* the request is still being built */
	uint64_t now[2];
	spooner_spawn_handle(now); /* zeroed by every new request, set once the object was adopted */
	const FxEntity prop = {{now[0], now[1]}};
	if (!fx_valid(prop)) return;
	const uintptr_t obj = resolve(prop);
	FxVec3 at;
	if (!obj || (fx_read32(obj + 0x30) & 0xffu) != K_OBJECT_TYPE || !fx_coords(prop, &at)) return; /* 0x9691f, FUN_0016af25 */
	const float dx = at.x - pos.x, dy = at.y - pos.y;
	if (!(K_NEAR2 > dy * dy + dx * dx)) return; /* 0x9695d..0x96966 */
	const uint64_t control[2] = {prop.slot[0], prop.slot[1]};
	fx_native(H_ENTITY_CONTROL, control, 2, 0);
	const uint64_t velocity[4] = {prop.slot[0], prop.slot[1], fx_xy(K_SPEED * dir.x, K_SPEED * dir.y),
	                              fx_float(K_SPEED * dir.z + K_AHEAD)};
	fx_native(H_SET_VELOCITY, velocity, 4, 0);
	s_pending = 0; /* 0x96985: decl 0x1825bc */
}
