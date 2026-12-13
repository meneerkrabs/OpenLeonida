/* Weapon > Gun modes and aim, game side of batch 8. See gunmode_aim.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF (leonida06-menu.elf), function .text 0x95f54..0x98a1e
 * (decompile: functions/0x195f54.c). Natives go through FUN_0015b9cf / FUN_0019cbe9 / FUN_0015d01a with the
 * game image offset in edi, so the H_ handlers below are offset + 0x400000 (the convention of
 * tools/game/native_handlers.tsv). A_ addresses are pointer reads and naked calls: no bias.
 *
 * Menu words (row value pointers of v0.6 p82): 0x182578 Aim snap, 0x18257c Laser sight, 0x182594 Laser colour,
 * 0x182580 Impact FX, 0x182584 Flamethrower; 0x158a28 is Fun guns "Shoot anywhere"; 0x14ea28 is the FPS patch
 * choice (patches_menu.h g_patchesFps); 0x128974 is the raw pad word (pad.h g_padButtons).
 *
 * Block order, with the instruction ranges:
 *   0x95fa4  gate: no row of the block set -> return (here: the five rows of this module)
 *   0x95fd8  FUN_0015c598: player ped and coords, none -> return (fx_player + fx_coords)
 *   0x96006  FUN_0016e7f8: GET_VEHICLE_PED_IS_IN {ped, 0}, set = in a vehicle
 *   0x96011  FUN_0015c18a: held weapon hash, 5 slots {ped0, ped1, &hash, 0, 0}
 *   0x96018  FUN_0019cba9: flags byte of that hash in the weapon list (+0x19), 0x10 when not listed
 *   0x96029..0x9604b, 0x96493..0x964a8  L2 latch 0x182620 = frame | 1: on foot bit 8 of the pad word with
 *            (flags & 0x11) == 0, in a vehicle 0x6c7db30 {0, 0} bit 0; never while blocked
 *   0x96051..0x96093  L2 window = not blocked, latch set and (frame - latch + 1) <= 8 (4 with an FPS patch)
 *   0x960a4  0x6c392e0 {ped0, ped1} bit 0: the game sees a shot
 *   0x960da..0x960f6, 0x96ba7  trigger state 0x1825b8 = shot, or R2 (bit 9) held while the flamethrower is
 *            OFF, on foot, not blocked and (flags & 0x13) == 0 (a plain gun: R2 counts as shooting)
 *   0x96310..0x9637e  flamethrower fire: on, on foot, not blocked -> pad mask 0x18231c |= 0x200; R2 held ->
 *            fire = 1, plus 0x6c7df70 {0, 0} with the result unused unless "Shoot anywhere" is set
 *   0x966a3..0x966c7  shot flag = the game sees a shot and (frame - 0x1825f0) >= 8
 *   0x96a77..0x96c5b  Aim snap: L2 window and the toggle; FUN_0019cc13 picks the living human ped closest to
 *            the aim ray (dot > 0.9, 2..120 m); heading and pitch of that point go to 0x6b1ec60 (2 floats)
 *   0x96c60..0x96d0a  laser latch = gun-mode flag (shot flag here) or (L2 window and Laser sight); latch set:
 *            ray FUN_0015ebd4 from cam + 0.5 * dir to cam + 300 * dir, mask 0x1f; hit -> end = hit point
 *   0x96e34..0x96f1e  muzzle: (L2 window and (Laser sight or fire)) or fire -> the weapon object of
 *            0x6d8d560 {ped0, ped1, 0}, asked again every frame with L2 and otherwise only on frame % 15 == 0
 *            or when the stored handle no longer resolves (0x96e75..0x96ec7); muzzle = object + 0.5 * dir;
 *            without an object the aim start = player + 1.2 * dir, z + 0.6
 *   0x96f25..0x96f5d  L2 window and Laser sight: FUN_0019cf9b(muzzle, laser end, palette 0xd4708[colour]),
 *            alpha 0xdc, only with both points in front of the camera (FUN_0015b36e)
 *   0x96f62..0x97186  fire: even frames FUN_0019d04b(0x48f634ad, 0xf9f1245b, muzzle, pitch - pi/2, heading,
 *            1.0); frame % 10 == 0: ray 12 m from the aim start; an entity hit that is not the player or his
 *            vehicle and passes FUN_0019d113 gets 0x6b54400 {hit, 1.0, 0, 0, 0}; a hit further than 4 m from
 *            the player (horizontal) explodes as type 2 on frame % 20 == 0 (FUN_0019d17a)
 *   0x97bad..0x97d47  gun-mode flag set and a shot: 0x1825f0 = frame; Impact FX 1..11 with the laser ray
 *            hit -> FUN_0019d04b(table[choice], ray point, 0, 0, 1.0) (gunmode_ptfx.c)
 *   0x44985..0x4499d, 0x49550..0x4957d  the pad mask of the frame is captured with its frame number and
 *            cleared; the pad hook hides those buttons for (frame - captured) <= 9 while not blocked
 *
 * Deviations from v0.6, all listed:
 *   - the slow-motion, night vision, invisible weapon, triggerbot, gun-mode, guided rocket, tenfold, fire
 *     ammo, airstrike and parachute parts of the same block are other rows and other modules
 *   - the camera direction is refused when its squared length is not in (0, 4): a port guard, v0.6 has none
 *   - the laser line and the head bone of the aim point are hooks (gunmode_aim.h); v0.6 projects and draws
 *     with its own renderer (FUN_0015b36e, FUN_0015b4d7, native 0x6b7f960) and its skeleton cache FUN_0015b716
 *   - the frame counter is the caller's (g_frame on the console); v0.6 reads 0x11a348 */
#include "gunmode_aim.h"
#include "gunmode_ptfx.h"
#include "fx.h"
#include "pad.h"
#include "patches_menu.h"
#include "weapon_effects.h"
#include "weapon_menu.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_VEHICLE_OF_PED  0x6eeeb50u /* GET_VEHICLE_PED_IS_IN; v0.6 0x9686a; 3 slots {ped0, ped1, 0} -> Entity */
#define H_HELD_WEAPON     0x717d7e0u /* hash 0x465FE2ABC5781BB4; v0.6 0x5c1c2 (FUN_0015c18a); 5 slots, hash out */
#define H_IS_AIMING_VEH   0x707db30u /* hash 0xB41E31626C906982; v0.6 0x96032; 2 slots {0, 0}, result bit 0 */
#define H_IS_SHOOTING     0x70392e0u /* hash 0x32F80E5ECB9E97D7; v0.6 0x960a4; 2 slots {ped0, ped1}, result bit 0 */
#define H_FLAME_SIDE_QUERY 0x707df70u /* hash 0x2A060376D68F6D60; v0.6 0x9635e; 2 slots {0, 0}, result unused */
#define H_CAM_ORIGIN      0x6f1b410u /* hash 0x13D4BE90ACAD1FDA; v0.6 0x67dac (FUN_00167d8f); 0 slots -> Vector3 */
#define H_CAM_WRITE       0x6f1ec60u /* hash 0x19A22EB794602C16; v0.6 0x96c56; 2 float slots {heading, pitch} */
#define H_RAY_START       0x70d06f0u /* hash 0x5CE1AA79C886F927; v0.6 0x5ec4d (FUN_0015ebd4); 8 slots */
#define H_RAY_GET         0x70cf0a0u /* hash 0xAEF704E212175383; v0.6 0x5ecbb; 6 slots */
#define H_WEAPON_OBJECT   0x718d560u /* hash 0x650F4A03C4C6F56C; v0.6 0x96ebd; 3 slots {ped0, ped1, 0} -> Entity */
#define H_IGNITE          0x6f54400u /* hash 0x5BB297DD3B238BE7; v0.6 0x9711e; 5 slots */
#define H_ADD_EXPLOSION   0x6f54b00u /* ADD_OWNED_EXPLOSION; v0.6 0x9d1bb (FUN_0019d17a); 9 slots */
#define H_ALT_PLAYER_PED  0x707c390u /* hash 0xDA47D31E9BE29968; v0.6 0x6b253 (FUN_0016b1a8); 0 slots -> Entity */

/* ---- game data addresses and raw functions (no 0x400000 bias) ---- */
#define A_ENTITY_FROM_HANDLE 0xaccc70u /* site .text 0x5baf5: Entity -> object, FUN_0015bae8 (offsets.h) */
#define A_LOCAL_PED 0xe0dbcb0u          /* site .text 0x9cc28: FUN_0015b09c, the local ped object (offsets.h) */
#define A_ENTITY_STATES 0xb4f6398u      /* site .text 0x9cc45: per-ped state bytes, 5 and up = animal (offsets.h) */
#define A_PED_POOL 0xe0ece80u           /* site .text 0x9cc52: ped pool (offsets.h GAME_PED_POOL) */
#define A_PED_SETTINGS 0x73a3c0u        /* site .text 0x5bfd6: FUN_0015bfc3, ped id -> settings object */
#define A_PED_MODEL_INFO 0x4226d0u      /* site .text 0x5c065: FUN_0015c049, model -> model info */
#define A_PED_LIVING 0x897140u          /* site .text 0x5c09c: FUN_0015c049, nonzero for a ped that can be hit */
#define A_VEHICLE_MODEL_INFO 0x422430u  /* site .text 0x65d08: FUN_00165cc8 */
#define A_CAM_FORWARD 0xdc26980u        /* site .text 0x67de5: camera forward vector, FUN_00167d8f */
#define A_FRAME_BUFFER 0xeab6fe8u       /* site .text 0x9cfad: 0/1 selector, FUN_0019cf9b draws below 2 (offsets.h) */

/* ---- v0.6 constants ---- */
#define K_PAD_L2 0x100u          /* 0x96499: bit 8 of the pad word */
#define K_PAD_R2 0x200u          /* 0x960ee and 0x96330: bit 9 of the pad word */
#define K_L2_WEAPON_MASK 0x11u   /* 0x9649c: held weapon flags that keep L2 from arming the latch */
#define K_FLAME_WEAPON_MASK 0x13u /* 0x96ba7: held weapon flags that keep R2 from counting as a shot */
#define K_L2_KEEP_LO 8u          /* 0x96083: L2 window length in frames at the game frame rate */
#define K_L2_KEEP_HI 4u          /* 0x96083: the same with an FPS patch active */
#define K_SHOT_SPACING 8u        /* 0x966c1: frames between two recorded shots */
#define K_FIRE_SPACING 8u        /* 0x96704: frames between two held-trigger Gun mode fires */
#define K_MODE_DUPLICATE 9       /* 0x966ec: fires on the trigger edge only */
#define K_MODE_TETHER 12         /* 0x966f2: the same */
#define K_WEAPON_REFRESH 15u     /* 0x96e86: without L2, frame % 15 re-asks the weapon object */
#define K_RAY_MASK 0x1fu         /* 0x96cde and 0x97080: trace mask of both rays */
#define K_POOL_LIMIT 0x1000u     /* 0x9cc77: the finder only runs while the pool has fewer than 4096 slots */
#define K_ANIMAL_STATE 5u        /* 0x9ccea: state byte >= 5 is an animal, the finder wants filter 0 */
#define K_HUMAN_MODEL 0xf6a70676u /* 0x9ccb6: archetype + 0x264 */
#define K_FLAG_FIELD 0x380000u   /* 0x9cd97 and 0x9d144: [obj+0xe8] & 0x380000 */
#define K_FLAG_SKIP 0x180000u    /* 0x9cd9e and 0x9d150: ... == 0x180000 skips the ped */
#define K_FLAG_WORDS 0x15c8u     /* FUN_0015bfc3: settings + 0x15c8 + 4 * (flag >> 5), bit flag & 31 */
#define K_PED_TYPE 3u            /* +0x30 */
#define K_VEHICLE_TYPE 2u
#define K_PAD_MASK_R2 0x200u     /* 0x96326: the flamethrower hides R2 from the game */
#define K_PAD_MASK_KEEP 9u       /* 0x4956d: the pad hook keeps a captured mask for (frame - captured) <= 9 */
#define K_LINK_A 0xbf91dae4145bb75dull /* FUN_0016b1a8: two link values that end the second-player test */
#define K_LINK_B 0x6b13b6b43f959856ull
#define K_LIST_DEFAULT 0x10u     /* FUN_0019cba9: flags of a hash that is not in the list */
#define K_SKIP_A 0x5595784fu     /* FUN_0019cba9: three hashes that count as not in the list */
#define K_SKIP_B 0xa2719263u
#define K_EXPLOSION_TYPE 2u      /* 0x9717e: the flamethrower ground explosion */
#define K_FLAME_DICT 0x48f634adu /* 0x96ff1: dictionary of the muzzle flame */
#define K_FLAME_PTFX 0xf9f1245bu /* 0x96ff6: particle of the muzzle flame */
#define K_CENTRE_BITS 0x3f666666u /* 0x96ab3: 0.9f, the least dot of an aim snap target */

#define K_AIM_FORWARD 1.2f       /* .rodata 0xd3740: aim start along the aim */
#define K_AIM_UP 0.6f            /* .rodata 0xd36ec: aim start above the player */
#define K_RAY_NEAR 0.5f          /* .rodata 0xd3790: ray start and muzzle offset along the aim */
#define K_RAY_FAR 300.0f         /* .rodata 0xd39c8: ray length */
#define K_TARGET_MIN 2.0f        /* .rodata 0xd37bc: nearer than 2 m is no target (exclusive) */
#define K_TARGET_MAX 120.0f      /* .rodata 0xd390c: farther than 120 m is no target (exclusive) */
#define K_TARGET_EPS 0.01f       /* .rodata 0xd3858: dot = (d . aim) / (distance + 0.01) */
#define K_TARGET_UP 0.65f        /* .rodata 0xd3888: aim point = ped + 0.65 along z */
#define K_SECTOR 32.0f           /* .rodata 0xd3a74: navigation sector term of a ped point */
#define K_FLAME_REACH 12.0f      /* .rodata 0xd3a80: flamethrower ray length */
#define K_FLAME_FAR2 16.0f       /* .rodata 0xd3728: ground explosion from 4 m (horizontal, exclusive) */
#define K_FLAME_IGNITE_EVERY 10u /* 0x9701b */
#define K_FLAME_BLAST_EVERY 20u  /* 0x9716a */
#define K_PI 3.14159274f         /* .rodata 0xd39ec */
#define K_MINUS_TWO_PI -6.28318548f /* .rodata 0xd3988 */
#define K_TWO_PI 6.28318548f     /* .rodata 0xd3604 */
#define K_MINUS_PI -3.14159274f  /* .rodata 0xd38dc */
#define K_HALF_PI 1.57079637f    /* .rodata 0xd383c */
#define K_MINUS_HALF_PI -1.57079625f /* .rodata 0xd3648: the muzzle flame turns the pitch by -pi/2 */
#define K_POLY_A -0.0117212003f  /* .rodata 0xd3620: atan2 polynomial of FUN_0015b90e */
#define K_POLY_B 0.0526533201f   /* .rodata 0xd3a90 */
#define K_POLY_C -0.116432868f   /* .rodata 0xd3a68 */
#define K_POLY_D 0.193543464f    /* .rodata 0xd3930 */
#define K_POLY_E -0.332623482f   /* .rodata 0xd3934 */
#define K_POLY_F 0.999977231f    /* .rodata 0xd3938 */
#define K_EXPLOSION_DAMAGE 1.0f  /* .rodata 0xd3d20: ADD_OWNED_EXPLOSION slots 5..8 = {1.0, 1, 0, 0} */
#define K_EXPLOSION_AUDIBLE 1u
#define K_EXPLOSION_INVISIBLE 0u
#define K_EXPLOSION_SHAKE 0u
#define K_FLAME_SCALE 1.0f       /* 0x96fe2: 0xd3650 */

/* .rodata 0xfce40: the three config flags of FUN_0015bfc3, all three set = not a plain ped */
static const uint32_t kSettingsFlags[3] = {138u, 143u, 154u};

/* .rodata 0xd4708: "Laser colour" choice -> colour index. .rodata 0xea730: index -> RGB, three bytes each. */
static const uint8_t kLaserPalette[8] = {1u, 2u, 3u, 0u, 4u, 5u, 6u, 7u};
static const uint8_t kColourRgb[8][3] = {
	{255u, 255u, 255u}, {255u, 50u, 50u},  {60u, 255u, 90u},  {70u, 130u, 255u},
	{255u, 230u, 60u},  {255u, 90u, 200u}, {70u, 240u, 255u}, {255u, 150u, 40u},
};

static uint32_t s_l2Latch;      /* v0.6 0x182620: frame | 1 of the last L2 press, 0 = never */
static uint32_t s_trigger;      /* v0.6 0x1825b8: trigger state of the previous frame */
static uint32_t s_shotFrame;    /* v0.6 0x1825f0: frame of the last recorded shot */
static uint32_t s_fireStamp;    /* v0.6 0x182628: frame of the last Gun mode fire */
static FxEntity s_weaponObject; /* v0.6 0x184840: handle of the current weapon object */
static uint32_t s_padWanted;    /* v0.6 0x18231c: buttons this frame asked to hide */
static uint32_t s_padHeld;      /* v0.6 0x182320: the captured mask */
static uint32_t s_padFrame;     /* v0.6 0x182324: frame of the capture */
static GunmodeAimDraw s_draw;
static GunmodeAimExtra s_extra;

#ifdef GUNMODE_AIM_TEST
static int s_last;
static FxVec3 s_lastMuzzle, s_lastEnd;
void gunmode_aim_reset(void)
{
	s_l2Latch = s_trigger = s_shotFrame = s_fireStamp = s_padWanted = s_padHeld = s_padFrame = 0;
	s_weaponObject = (FxEntity){{0, 0}};
	s_last = 0;
}
int gunmode_aim_last(void) { return s_last; }
FxVec3 gunmode_aim_last_muzzle(void) { return s_lastMuzzle; }
FxVec3 gunmode_aim_last_end(void) { return s_lastEnd; }
#define REMEMBER(flags, muzzle, end) (s_last = (flags), s_lastMuzzle = (muzzle), s_lastEnd = (end), (void)0)
#else
#define REMEMBER(flags, muzzle, end) ((void)(flags), (void)(muzzle), (void)(end))
#endif

static float as_float(uint32_t bits)
{
	union {
		uint32_t u;
		float f;
	} v = {.u = bits};
	return v.f;
}

/* Square root without a library: the SSE2 instruction on the PS5 (x86-64), the builtin where the host tests
 * run (hooks.c esp_sqrt uses the same instruction form). */
static float fsqrt(float x)
{
#if defined(__x86_64__) || defined(__i386__)
	float out;
	__asm__("sqrtss %1, %0" : "=x"(out) : "x"(x));
	return out;
#else
	return __builtin_sqrtf(x);
#endif
}

/* FUN_0015b09c's acceptance test for a game pointer: set, 8-byte aligned, in user space. */
static int pointer_ok(uint64_t p)
{
	return p && !(p & 7u) && p >= 0x10000u && p < (uint64_t)1 << 47;
}

/* The range test v0.6 spells `x - 0x800000000000 > 0xffff80000000ffff`: a user-space pointer. */
static int user_pointer(uint64_t p)
{
	return p >= 0x10000u && p < 0x800000000000ull;
}

/* FUN_0015bae8: Entity -> object through game 0xaccc70; 0 for a null handle or a dead object. */
static uintptr_t resolve(FxEntity e)
{
	_Alignas(16) FxEntity handle = e;
	const uint64_t a[1] = {(uintptr_t)&handle};
	return fx_valid(e) ? (uintptr_t)fx_call(A_ENTITY_FROM_HANDLE, a, 1) : 0;
}

/* FUN_0015b322: slot `index` of the ped pool, 0 when the pool is absent or the slot is not live. */
static uintptr_t ped_at(uintptr_t pool, uint32_t index)
{
	if (!pointer_ok(pool) || index >= fx_read32(pool + 0x0c)) return 0;
	if (~fx_read32(fx_read64(pool + 0x20) + (uintptr_t)index * 4u) & 0x1ffffu) return 0;
	const uintptr_t base = fx_read64(pool);
	return base ? base + (uintptr_t)fx_read32(pool + 8) * index : 0;
}

/* FUN_0015bfc3 == 0: NOT all three config flags of kSettingsFlags set. */
static int plain_ped(uintptr_t ped)
{
	const uint64_t id[1] = {fx_read32(ped + 0x9c)};
	const uintptr_t settings = (uintptr_t)fx_call(A_PED_SETTINGS, id, 1);
	if (!pointer_ok(settings)) return 1; /* no settings object -> 0 */
	for (unsigned i = 0; i < 3; ++i) {
		const uint32_t flag = kSettingsFlags[i];
		const uint32_t word = fx_read32(settings + K_FLAG_WORDS + (uintptr_t)(flag >> 5) * 4u);
		if (!(word & (uint32_t)1 << (flag & 31u))) return 1; /* a clear bit ends the loop with 0 */
	}
	return 0; /* all three set: 1 or 2 */
}

/* FUN_0015c049: a ped object that can still be hit (type 3, model info, living). */
static int living_ped(uintptr_t obj)
{
	if ((fx_read32(obj + 0x30) & 0xffu) != K_PED_TYPE) return 0;
	const uint64_t model[1] = {fx_read32(obj + 0x9c)};
	if (!fx_call(A_PED_MODEL_INFO, model, 1)) return 0;
	if (!user_pointer(fx_read64(obj + 0x38)) || !fx_call(A_PED_LIVING, model, 1)) return 0;
	return 1;
}

/* FUN_00165cc8: the same for a vehicle object (type 2). */
static int living_vehicle(uintptr_t obj)
{
	if (!obj || (fx_read32(obj + 0x30) & 0xffu) != K_VEHICLE_TYPE) return 0;
	if (!user_pointer(fx_read64(obj + 0x38))) return 0;
	const uint64_t model[1] = {fx_read32(obj + 0x9c)};
	return fx_call(A_VEHICLE_MODEL_INFO, model, 1) != 0;
}

/* FUN_0016b1a8: 1 when the ped object is the ped of the handle (also after a model change). */
static int same_ped(uintptr_t ped, FxEntity handle)
{
	uint64_t link = 0;
	if (!ped) return 1;
	const uint64_t archetype = fx_read64(ped + 0x20);
	if (!(archetype & 7u) && user_pointer(archetype)) link = fx_read64(archetype + 0x60);
	if (ped == resolve(handle)) return 1;
	if (plain_ped(ped) && link != K_LINK_A && link != K_LINK_B) {
		uint64_t out[4] = {0, 0, 0, 0};
		fx_native(H_ALT_PLAYER_PED, 0, 0, out);
		return ped == resolve((FxEntity){{out[0], out[1]}});
	}
	return 1;
}

/* FUN_0019d113: 1 when the entity object is something the flamethrower may act on. */
static int valid_target(uintptr_t obj, FxEntity ped)
{
	const uint32_t type = fx_read32(obj + 0x30) & 0xffu;
	if (type == K_VEHICLE_TYPE && !living_vehicle(obj)) return 0;
	if (type == K_PED_TYPE && !living_ped(obj)) return 0;
	if ((fx_read32(obj + 0xe8) & K_FLAG_FIELD) == K_FLAG_SKIP) return 0;
	return type != K_PED_TYPE || !same_ped(obj, ped);
}

/* FUN_0015b296: local offset (x, y, z) of a ped object as a world point. */
static FxVec3 ped_point(uintptr_t ped, float x, float y, float z)
{
	const float sx = 1.0f + as_float(fx_read32(ped + 0x5c));
	const float sz = 1.0f + as_float(fx_read32(ped + 0x6c));
	const float lx = x * sx, ly = y * sx, lz = z * sz;
	const int32_t cells = (int32_t)fx_read32(ped + 0x7c); /* int16 +0x7c, int16 +0x7e */
	return (FxVec3){
		as_float(fx_read32(ped + 0x40)) * lx + as_float(fx_read32(ped + 0x50)) * ly +
		        as_float(fx_read32(ped + 0x60)) * lz + as_float(fx_read32(ped + 0x70)) +
		        K_SECTOR * (float)(int16_t)(uint32_t)cells,
		as_float(fx_read32(ped + 0x44)) * lx + as_float(fx_read32(ped + 0x54)) * ly +
		        as_float(fx_read32(ped + 0x64)) * lz + as_float(fx_read32(ped + 0x74)) +
		        K_SECTOR * (float)(int16_t)((uint32_t)cells >> 16),
		as_float(fx_read32(ped + 0x48)) * lx + as_float(fx_read32(ped + 0x58)) * ly +
		        as_float(fx_read32(ped + 0x68)) * lz + as_float(fx_read32(ped + 0x78)),
	};
}

/* FUN_0019cba9: flags byte of a held weapon hash in the v0.6 weapon list. */
static uint32_t weapon_flags(uint32_t hash)
{
	uint32_t flags = K_LIST_DEFAULT;
	if (hash == K_SKIP_A || hash == 0u || hash == K_SKIP_B) return K_LIST_DEFAULT;
	for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i)
		if (kWeaponList[i].hash == hash) flags = kWeaponList[i].flags;
	return flags;
}

/* FUN_0015b90e (.text 0x5b90e): atan2(y, x) in radians. */
static float angle_of(float y, float x)
{
	const float ay = y < 0.0f ? -y : y, ax = x < 0.0f ? -x : x;
	const int steep = ay > ax;
	const float hi = steep ? ay : ax;
	if (!(hi > 0.0f)) return 0.0f;
	const float t = (steep ? ax : ay) / hi, s = t * t;
	float a = t * (((((K_POLY_A * s + K_POLY_B) * s + K_POLY_C) * s + K_POLY_D) * s + K_POLY_E) * s + K_POLY_F);
	if (steep) a = K_HALF_PI - a;
	if (x < 0.0f) a = K_PI - a;
	return a == 0.0f ? 0.0f : (y < 0.0f ? -a : a);
}

/* FUN_00167d8f: camera position and forward vector. */
static void camera(FxVec3* pos, FxVec3* dir)
{
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_CAM_ORIGIN, 0, 0, out);
	*pos = fx_vec3(out);
	dir->x = as_float(fx_read32(A_CAM_FORWARD));
	dir->y = as_float(fx_read32(A_CAM_FORWARD + 4));
	dir->z = as_float(fx_read32(A_CAM_FORWARD + 8));
}

/* FUN_0015ebd4 (0x5ebd4): shape cast from `from` to `to`, the player ignored, mask 0x1f. Returns 1 for a hit;
 * *point is the hit position output either way, *entity the hit entity. */
static int trace(FxEntity ped, FxVec3 from, FxVec3 to, FxVec3* point, FxEntity* entity)
{
	uint64_t out[4] = {0, 0, 0, 0};
	const uint64_t ray[8] = {fx_xy(from.x, from.y), fx_float(from.z), fx_xy(to.x, to.y), fx_float(to.z),
		                      K_RAY_MASK, ped.slot[0], ped.slot[1], 0};
	fx_native(H_RAY_START, ray, 8, out);
	if ((int32_t)out[0] <= 0) return 0;
	uint32_t hit = 0;
	uint64_t position[4] = {0}, normal[4] = {0}, handle[4] = {0};
	const uint64_t result[6] = {out[0], (uintptr_t)&hit, (uintptr_t)position, (uintptr_t)normal,
		                        (uintptr_t)handle, 0};
	fx_native(H_RAY_GET, result, 6, out);
	if ((uint32_t)out[0] != 2u) return 0;
	*point = fx_vec3(position);
	*entity = (FxEntity){{handle[0], handle[1]}};
	return hit != 0;
}

/* FUN_0019cc13 (0x9cc13): the living human ped best aligned with the aim ray. Returns its object, 0 when none.
 * *dot is the least alignment on the way in and the winner's on the way out; *point gets the aim point. */
static uintptr_t find_target(FxVec3 pos, FxVec3 dir, FxEntity ped, uint32_t animals, float* dot, FxVec3* point)
{
	const uintptr_t local = fx_read64(A_LOCAL_PED);
	const uintptr_t states = fx_read64(A_ENTITY_STATES);
	const uintptr_t pool = fx_read64(A_PED_POOL);
	uint32_t count = pool ? fx_read32(pool + 0x0c) : 0;
	if (count >= K_POOL_LIMIT) count = 0;
	uintptr_t best = 0;
	for (uint32_t i = 0; i < count; ++i) {
		const uintptr_t p = ped_at(pool, i);
		if (!p) continue;
		const uintptr_t archetype = fx_read64(p + 0x20);
		if (!archetype || p == local || fx_read32(archetype + 0x264) != K_HUMAN_MODEL) continue;
		if (!plain_ped(p)) continue;
		/* 0x9ccdb..0x9ccf3: the ped counts for the filter its state byte says (> 4: animal); filter 1 wants those */
		const uint32_t isAnimal =
			states && (fx_read32(states + (uintptr_t)(fx_read32(p + 0x9c) & 0x1ffffu)) & 0xffu) >= K_ANIMAL_STATE;
		if (isAnimal != animals) continue;
		const FxVec3 q = ped_point(p, 0.0f, 0.0f, K_TARGET_UP);
		const float dx = q.x - pos.x, dy = q.y - pos.y, dz = q.z - pos.z;
		const float distance = fsqrt(dz * dz + dx * dx + dy * dy);
		if (!(K_TARGET_MIN < distance) || !(distance < K_TARGET_MAX)) continue;
		const float align = (dy * dir.y + dx * dir.x + dz * dir.z) / (distance + K_TARGET_EPS);
		if (!(align > *dot)) continue;
		if ((fx_read32(p + 0xe8) & K_FLAG_FIELD) == K_FLAG_SKIP) continue;
		if (!animals && same_ped(p, ped)) continue; /* 0x9cdb0: the player test only runs for filter 0 */
		*dot = align;
		best = p;
	}
	if (!best) return 0;
	*point = ped_point(best, 0.0f, 0.0f, K_TARGET_UP);
	if (s_draw.head && (fx_read32(best + 0xb0) & 0x10u)) (void)s_draw.head(best, point);
	return best;
}

/* .text 0x96a77..0x96c5b: turn the camera towards the best target. */
static void aim_snap(FxEntity ped, uintptr_t player, FxVec3 cam, FxVec3 dir)
{
	float dot = as_float(K_CENTRE_BITS);
	FxVec3 target;
	const uintptr_t best = find_target(cam, dir, ped, 0, &dot, &target);
	if (!best || !player) return;
	const float dx = target.x - cam.x, dy = target.y - cam.y, dz = target.z - cam.z;
	const float wanted = angle_of(-dx, dy);
	const float current = angle_of(-as_float(fx_read32(player + 0x50)), as_float(fx_read32(player + 0x54)));
	float turn = wanted - current;
	if (turn > K_PI) turn += K_MINUS_TWO_PI; /* 0x96b73 */
	else if (turn < K_MINUS_PI) turn += K_TWO_PI; /* 0x96bf7..0x96c08 */
	const float pitch = angle_of(dz, fsqrt(dx * dx + dy * dy));
	const uint64_t args[2] = {fx_float(turn), fx_float(pitch)};
	fx_native(H_CAM_WRITE, args, 2, 0);
}

uint32_t gunmode_aim_weapon_flags(uint32_t hash) { return weapon_flags(hash); }

uintptr_t gunmode_aim_find(FxVec3 cam, FxVec3 dir, FxEntity ped, uint32_t animals, float minDot, FxVec3* point)
{
	float dot = minDot;
	return find_target(cam, dir, ped, animals, &dot, point);
}

uintptr_t gunmode_aim_resolve(FxEntity e) { return resolve(e); }
int gunmode_aim_pointer_ok(uint64_t p) { return pointer_ok(p); }
int gunmode_aim_living_ped(uintptr_t obj) { return living_ped(obj); }
int gunmode_aim_living_vehicle(uintptr_t obj) { return living_vehicle(obj); }
int gunmode_aim_same_ped(uintptr_t obj, FxEntity ped) { return same_ped(obj, ped); }
float gunmode_aim_sqrt(float x) { return fsqrt(x); }

void gunmode_aim_set_extra(const GunmodeAimExtra* extra)
{
	s_extra = extra ? *extra : (GunmodeAimExtra){0, 0, 0, 0, 0};
}

void gunmode_aim_set_draw(const GunmodeAimDraw* draw)
{
	s_draw = draw ? *draw : (GunmodeAimDraw){0, 0, 0};
}

int gunmode_aim_laser_colour(int32_t choice)
{
	return kLaserPalette[choice > 7 ? 0 : (choice < 0 ? 0 : choice)]; /* 0x96f34: above 7 reads entry 0 */
}

void gunmode_aim_laser_rgb(int colour, uint8_t rgb[3])
{
	const unsigned i = colour > 0 && colour < 8 ? (unsigned)colour : 0u;
	rgb[0] = kColourRgb[i][0];
	rgb[1] = kColourRgb[i][1];
	rgb[2] = kColourRgb[i][2];
}

uint32_t gunmode_aim_pad_mask(uint32_t frame, int blocked)
{
	if (!s_padHeld || blocked || frame - s_padFrame > K_PAD_MASK_KEEP) return 0;
	return s_padHeld;
}

#define K_NO_HIT_DIST2 1.0e9f /* .rodata 0xd3a14: [rbp-0x2c] when the aim ray hit nothing */

void gunmode_aim_tick(uint32_t frame, int blocked, int dispatcherFlag)
{
	/* 0x44985..0x4499d: last frame's request is captured for the pad hook, then the word is cleared */
	s_padHeld = s_padWanted;
	s_padFrame = frame;
	s_padWanted = 0;
	REMEMBER(0, ((FxVec3){0, 0, 0}), ((FxVec3){0, 0, 0}));

	const int laser = g_weapon.laserSight != 0;
	const int flame = g_weapon.flamethrower != 0;
	const int extra = s_extra.active && s_extra.active();
	if (!laser && !flame && !g_weapon.aimSnap && !g_weapon.impactFx && !extra && !g_weapon.gunMode) return; /* 0x95fa4..0x95fbe */

	FxEntity ped;
	FxVec3 pos;
	if (!fx_player(&ped) || !fx_coords(ped, &pos)) return; /* 0x95fd8..0x95fea */
	uint64_t out[4] = {0, 0, 0, 0};
	const uintptr_t player = resolve(ped); /* 0x95ff7 */
	const uint64_t vehicleArgs[3] = {ped.slot[0], ped.slot[1], 0};
	fx_native(H_VEHICLE_OF_PED, vehicleArgs, 3, out); /* FUN_0016e7f8, 0x96006 */
	const FxEntity vehicle = {{out[0], out[1]}};
	const int inVehicle = fx_valid(vehicle) != 0;
	uint32_t held = 0;
	const uint64_t heldArgs[5] = {ped.slot[0], ped.slot[1], (uintptr_t)&held, 0, 0};
	fx_native(H_HELD_WEAPON, heldArgs, 5, 0); /* FUN_0015c18a, 0x96011 */
	const uint32_t flags = weapon_flags(held); /* FUN_0019cba9, 0x96018 */

	/* L2 latch and window */
	if (!blocked) {
		int pressed;
		if (inVehicle) {
			const uint64_t zero[2] = {0, 0};
			fx_native(H_IS_AIMING_VEH, zero, 2, out);
			pressed = (out[0] & 1u) != 0; /* 0x96032..0x96040 */
		} else {
			pressed = !(flags & K_L2_WEAPON_MASK) && (g_padButtons & K_PAD_L2) != 0; /* 0x96493..0x964a8 */
		}
		if (pressed) s_l2Latch = frame | 1u; /* 0x96042 */
	}
	const uint32_t l2Window =
		!blocked && s_l2Latch && frame - s_l2Latch + 1u <= (g_patchesFps ? K_L2_KEEP_HI : K_L2_KEEP_LO);

	/* trigger state and shot flag */
	fx_native(H_IS_SHOOTING, ped.slot, 2, out);
	const int shooting = (out[0] & 1u) != 0;
	const int trigger = shooting || (!blocked && !inVehicle && !flame && (g_padButtons & K_PAD_R2) &&
		                              !(flags & K_FLAME_WEAPON_MASK));
	const int triggerEdge = !s_trigger;  /* [rbp-0x80], .text 0x960d1: the previous state was 0 */
	s_trigger = trigger ? 1u : 0u;       /* 0x1825b8 */
	const int shotFlag = shooting && frame - s_shotFrame >= K_SHOT_SPACING; /* [rbp-0xd8] */
	/* 0x966d3..0x9670a: the Gun mode fire gate (dl). Rising edge, or held and 8 frames since the last fire. */
	const int32_t gunMode = g_weapon.gunMode;
	int gunFire = 0;
	if (gunMode != 0 && trigger) {
		if (triggerEdge) gunFire = 1;
		else if (gunMode != K_MODE_DUPLICATE && gunMode != K_MODE_TETHER && frame - s_fireStamp >= K_FIRE_SPACING)
			gunFire = 1;
	}
	const int gunFlag = shotFlag || gunFire || ((dispatcherFlag & 1) != 0);

	/* flamethrower fire, 0x96310..0x9637e */
	int fire = 0;
	if (flame && !blocked && !inVehicle) {
		s_padWanted |= K_PAD_MASK_R2;
		if (g_padButtons & K_PAD_R2) {
			fire = 1;
			if (!g_weapon.shootAnywhere) {
				const uint64_t zero[2] = {0, 0};
				fx_native(H_FLAME_SIDE_QUERY, zero, 2, 0); /* result unused in v0.6 */
			}
		}
	}

	FxVec3 cam, dir;
	camera(&cam, &dir); /* FUN_00167d8f, 0x967cf */
	const float length2 = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
	if (!(length2 > 0.0f && length2 < 4.0f)) return; /* port guard, see the header */

	/* aim start, 0x967d4..0x96846 */
	const FxVec3 aimStart = {pos.x + K_AIM_FORWARD * dir.x, pos.y + K_AIM_FORWARD * dir.y,
		                     pos.z + K_AIM_UP + K_AIM_FORWARD * dir.z};

	/* the sibling effects of the block, 0x96624..0x96a6b: Guided rocket reset, Objects pending state, Triggerbot */
	const int hooked = s_extra.early || s_extra.mid || s_extra.shot || s_extra.run;
	GunmodeAimFrame gf = {0};
	if (hooked) {
		gf.frame = frame;
		gf.blocked = blocked;
		gf.ped = ped;
		gf.pos = pos;
		gf.player = player;
		gf.vehicle = vehicle;
		gf.vehicleObj = resolve(vehicle); /* 0x9687d: [rbp-0x68] */
		gf.inVehicle = inVehicle;
		gf.held = held;
		gf.heldFlags = flags;
		gf.l2Window = (int)l2Window;
		gf.shooting = shooting;
		gf.shotFlag = shotFlag;
		gf.trigger = trigger;
		gf.triggerEdge = triggerEdge;
		gf.cam = cam;
		gf.dir = dir;
		gf.aimStart = aimStart;
		gf.gunMode = gunMode;
		if (s_extra.early) s_extra.early(&gf);
	}

	/* Aim snap, 0x96a77 */
	if (l2Window && g_weapon.aimSnap) aim_snap(ped, player, cam, dir);

	/* laser latch and ray, 0x96c60..0x96d0a */
	const int latch = gunFlag || (l2Window && laser);
	/* [rbp-0x120]: {0, 0, (float) r12d} until a ray writes its hit point into the same cell */
	FxVec3 rayPoint = {0.0f, 0.0f, as_float(l2Window ? 1u : 0u)};
	FxEntity rayEntity = {{0, 0}};
	int rayHit = 0;
	const FxVec3 near = {cam.x + K_RAY_NEAR * dir.x, cam.y + K_RAY_NEAR * dir.y, cam.z + K_RAY_NEAR * dir.z};
	const FxVec3 far = {cam.x + K_RAY_FAR * dir.x, cam.y + K_RAY_FAR * dir.y, cam.z + K_RAY_FAR * dir.z};
	FxVec3 laserEnd = far;
	if (latch) {
		rayHit = trace(ped, near, far, &rayPoint, &rayEntity);
		if (rayHit) laserEnd = rayPoint; /* 0x96d04: a hit ends the line at the hit point */
	}

	/* muzzle, 0x96e34..0x96f1e */
	FxVec3 muzzle = aimStart;
	if ((l2Window && (laser || fire)) || fire) {
		/* 0x96e75: with L2 always asked again; else kept unless frame % 15 == 0 or the handle is gone */
		const int keep = !l2Window && frame % K_WEAPON_REFRESH != 0 && resolve(s_weaponObject) != 0;
		if (!keep) {
			const uint64_t ask[3] = {ped.slot[0], ped.slot[1], 0};
			s_weaponObject = (FxEntity){{0, 0}};
			fx_native(H_WEAPON_OBJECT, ask, 3, out);
			s_weaponObject = (FxEntity){{out[0], out[1]}};
		}
		FxVec3 object;
		if (resolve(s_weaponObject) && fx_coords(s_weaponObject, &object))
			muzzle = (FxVec3){object.x + K_RAY_NEAR * dir.x, object.y + K_RAY_NEAR * dir.y,
			                   object.z + K_RAY_NEAR * dir.z};
	}

	/* laser line, 0x96f25..0x96f5d through FUN_0019cf9b */
	if (l2Window && laser && s_draw.line && s_draw.project && fx_read32(A_FRAME_BUFFER) < 2u) {
		float x0, y0, x1, y1;
		if (s_draw.project(muzzle, &x0, &y0) && s_draw.project(laserEnd, &x1, &y1))
			s_draw.line(x0, y0, x1, y1, gunmode_aim_laser_colour(g_weapon.laserColour), GUNMODE_LASER_ALPHA);
	}

	/* flamethrower effects, 0x96f62..0x97186 */
	if (fire) {
		if (!(frame & 1u)) {
			const float heading = angle_of(-dir.x, dir.y);
			const float pitch = angle_of(dir.z, fsqrt(dir.x * dir.x + dir.y * dir.y));
			(void)gunmode_ptfx_fire(K_FLAME_DICT, K_FLAME_PTFX, muzzle, pitch + K_MINUS_HALF_PI, heading,
			                        K_FLAME_SCALE, frame);
		}
		if (frame % K_FLAME_IGNITE_EVERY == 0) {
			const FxVec3 reach = {aimStart.x + K_FLAME_REACH * dir.x, aimStart.y + K_FLAME_REACH * dir.y,
			                      aimStart.z + K_FLAME_REACH * dir.z};
			FxVec3 hitPoint = {0.0f, 0.0f, 0.0f}; /* [rbp-0x220] (entity) is zeroed first */
			FxEntity hitEntity = {{0, 0}};
			const int hit = trace(ped, aimStart, reach, &hitPoint, &hitEntity);
			const uintptr_t object = hit ? resolve(hitEntity) : 0;
			const uintptr_t ownVehicle = resolve(vehicle); /* [rbp-0x68], 0x9687d */
			if (object && object != player && object != ownVehicle && valid_target(object, ped)) {
				const uint64_t ignite[5] = {fx_xy(hitPoint.x, hitPoint.y), fx_float(hitPoint.z),
					                        fx_float(K_EXPLOSION_DAMAGE), 0, 0};
				fx_native(H_IGNITE, ignite, 5, 0);
			}
			const float ex = hitPoint.x - pos.x, ey = hitPoint.y - pos.y;
			/* 0x97128..0x97142: no entity, the player, his vehicle, or an entity FUN_0019d113 accepts */
			const int ground = !object || object == player || object == ownVehicle || valid_target(object, ped);
			if (hit && ground && ex * ex + ey * ey > K_FLAME_FAR2 && frame % K_FLAME_BLAST_EVERY == 0) {
				const uint64_t blast[9] = {ped.slot[0], ped.slot[1], fx_xy(hitPoint.x, hitPoint.y),
				                           fx_float(hitPoint.z), K_EXPLOSION_TYPE, fx_float(K_EXPLOSION_DAMAGE),
				                           K_EXPLOSION_AUDIBLE, K_EXPLOSION_INVISIBLE, K_EXPLOSION_SHAKE};
				fx_native(H_ADD_EXPLOSION, blast, 9, 0);
			}
		}
	}

	if (hooked && s_extra.mid) s_extra.mid(&gf); /* 0x97498..0x975f4: steering of the guided rocket */
	/* Impact FX, 0x97bad..0x97d47: a recorded shot (the gun-mode flag here) and the laser ray hit */
	if (shotFlag) {
		s_shotFrame = frame; /* 0x97c4b..0x97c51 */
		if (g_weapon.impactFx > 0 && g_weapon.impactFx < 12 && rayHit)
			(void)gunmode_ptfx_impact(g_weapon.impactFx, rayPoint, frame);
	}
	if (gunFire) s_fireStamp = frame; /* 0x97c3f */
	if (hooked && (shotFlag || gunFire)) { /* 0x97bad: the block only runs for a recorded shot or a Gun mode fire */
		const uintptr_t hitObject = rayHit ? resolve(rayEntity) : 0; /* 0x96d3b */
		gf.hit = rayEntity;
		gf.target = (hitObject == gf.vehicleObj || hitObject == player) ? 0 : hitObject; /* 0x96d49..0x96d68 */
		gf.rayPoint = rayPoint;
		gf.laserEnd = laserEnd;
		gf.rayHit = rayHit;
		gf.dist2 = rayHit ? (rayPoint.x - pos.x) * (rayPoint.x - pos.x) + (rayPoint.y - pos.y) * (rayPoint.y - pos.y) +
		                        (rayPoint.z - pos.z) * (rayPoint.z - pos.z)
		                  : K_NO_HIT_DIST2; /* 0x97bba..0x97c0e */
		gf.fire = gunFire;
		gf.mode = gunFire ? gunMode : 0; /* 0x97c14..0x97c22: r12d, 0 unless the gate fired */
		if (shotFlag && s_extra.shot) s_extra.shot(&gf);
		if (s_extra.run) s_extra.run(&gf);
	}
	REMEMBER((l2Window ? 1 : 0) | (latch ? 2 : 0) | (rayHit ? 4 : 0) | (fire ? 8 : 0) | (shotFlag ? 16 : 0) |
	             (triggerEdge ? 32 : 0),
	         muzzle, laserEnd);
}
