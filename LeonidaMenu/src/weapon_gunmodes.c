/* Weapon > Gun modes and aim, game side. See weapon_gunmodes.h.
 *
 * EVIDENCE. Transcribed from the v0.6 menu-ELF (leonida06-menu.elf), the per-frame weapon block
 * .text 0x95f54..0x98a1e (Ghidra rebases the menu at 0x100000: functions/0x195f54.c), with the
 * helpers FUN_0019cba9 (.text 0x9cba9), 0x9cec4, 0x9cf1d, 0x9d04b, 0x9cf9b, 0x9d113, 0x5b635,
 * 0x5b90e, 0x64185, 0x6c56f. The dispatcher wrappers are menu 0x5b9cf / 0x5c160 (edi = game image
 * offset, rsi = args, edx = slots, rcx = out); runtime handler = image offset + 0x400000
 * (tools/game/native_handlers.tsv). Plain game calls and raw reads carry no bias.
 *
 * v0.6 state words (menu .bss) -> file statics here:
 *   0x182620 last aim frame|1     0x1825b0 previous aim latch   0x1825b8 previous shoot gate
 *   0x1825f0 last shot window     0x182628 last mode arm        0x1825f4 last triggerbot shot
 *   0x1825a4 grapple timer        0x1825ac tether state         0x1825a8 guided timer
 *   0x182660 guided rocket handle
 * Menu words: 0x182570 tenfold, 0x182574 guided, 0x18255c gun mode, 0x182590 prop #, 0x18256c
 * triggerbot, 0x182578 aim snap, 0x18257c laser, 0x182594 laser colour, 0x182580 impact fx,
 * 0x182584 flamethrower, 0x182588 firework muzzle (rows of tables/menu_weapon.c).
 *
 * High-fps word 0x14ea28 stays 0 like self_move.c: aim window 4 frames, shot window 8, guided 300.
 */
#include "weapon_gunmodes.h"
#include "weapon_menu.h"
#include "weapon_effects.h"

/* ---- natives (runtime = v0.6 image offset + 0x400000) ---- */
#define H_SHOOTING 0x70392e0u    /* v0.6 0x960a4: via 0x9cbe9, 2 slots {ped}, result bit 0 */
#define H_VEHICLE 0x6eeeb50u     /* v0.6 0x6e821: GET_VEHICLE_PED_IS_IN {ent, 0}, 3 slots (FUN_0016e7f8) */
#define H_HELD 0x717d7e0u        /* v0.6 0x5c1c2: 5 slots {ped, &hash, ped} (FUN_0015c18a) */
#define H_COORDS 0x6f5d2e0u      /* v0.6 0x6af5c: GET_ENTITY_COORDS {ent, 1}, 3 slots (FUN_0016af25) */
#define H_CAM_ORIGIN 0x6f1b410u  /* v0.6 0x67dac: 0 slots, XYZ in out[0..1] (FUN_00167d8f) */
#define H_RAY_START 0x70d06f0u   /* v0.6 0x5ec4d: wrapper FUN_0015ebd4, 8 slots */
#define H_RAY_RESULT 0x70cf0a0u  /* v0.6 0x5ecbb: wrapper FUN_0015ebd4, 6 slots */
#define H_AIM_WRITE 0x6f1ec60u   /* v0.6 0x96c56: 2 slots {heading|0, pitch|0}, the Aim snap camera write */
#define H_VEH_AIMING 0x707db30u  /* v0.6 0x96032: via 0x5d01a {ped, 0}, bit 0 */
#define H_PROJECTILE 0x6fc89d0u  /* v0.6 0x9cf88: FUN_0019cf1d, 12 slots */
#define H_PTFX_READY 0x70d25f0u  /* v0.6 0x9d06e: via 0x5d01a {asset, 0}, bit 0 (FUN_0019d04b) */
#define H_PTFX_SELECT 0x6f4f880u /* v0.6 0x9d096: via 0x5d01a {asset, 0} when ready */
#define H_PTFX_PLAY 0x6f4f730u   /* v0.6 0x9d0dd: 11 slots, the effect at a position */
#define H_PTFX_REQUEST 0x70d2140u /* v0.6 0x9d0fe: via 0x5d01a {asset, 0} while not ready, every 16th frame */
#define H_LINE_DRAW 0x6f7f960u   /* v0.6 0x5b6c0: FUN_0015b635, 10 slots, the screen-space line */
#define H_WEAPON_ENT 0x718d560u  /* v0.6 0x96ebd: {ped, 0}, 3 slots, out = the weapon entity handle */
#define H_IGNITE 0x6f54400u      /* v0.6 0x9711e: 5 slots {ent, 1.0f, 0, 0, 0}: sets the hit entity on fire */
#define H_EXPLOSION 0x6f54b00u   /* v0.6 0x9d1bb: FUN_0019d17a, ADD_OWNED_EXPLOSION, 9 slots */
#define H_FLAME 0x707df70u       /* v0.6 0x9635e: 2 slots {0, 0}, issued while R2 is held (Flamethrower) */
#define H_ACTIVATE 0x708f5f0u    /* v0.6 0x6c598: force wrapper FUN_0016c56f, 2 slots {ent} */
#define H_SET_VELOCITY 0x6f61490u /* v0.6 0x6c5de: force wrapper FUN_0016c56f, 4 slots {ent, xy, z} */
#define H_KNOCK 0x70374d0u       /* v0.6 0x973ef: via 0x689ee, 2 slots {ped}, Force mode ped check */
#define H_FIX 0x7195430u         /* v0.6 0x98204: SET_VEHICLE_FIXED {ent}, 2 slots (Repair) */
#define H_DOOR 0x71a3c20u        /* v0.6 0x98762: 3 slots {ent, 1} (Open doors) */
#define H_REV_A 0x7037670u       /* v0.6 0x98159: 2 slots {ent} (Revive) */
#define H_REV_B 0x703c8e0u       /* v0.6 0x98169: 2 slots {ent}, result feeds slot 2 of H_REV_C */
#define H_REV_C 0x6f5e690u       /* v0.6 0x98180: 7 slots {ent, result of H_REV_B, 0...} */
#define H_REV_D 0x7135e20u       /* v0.6 0x98195: 4 slots {ent, 0, 0} */
#define H_REV_E 0x712ba20u       /* v0.6 0x981c5: 4 slots {ent, 10.0f, 10} (only when FUN_00161d96 says so) */
#define H_SEATS 0x71ab1d0u       /* v0.6 0x97f4e: via 0x69ff0, 2 slots {ent}, the seat count (Delete) */
#define H_SEAT_FREE 0x7197c60u   /* v0.6 0x97f80: via 0x69ff0, 3 slots {ent, seat}, bit 0 (Delete) */
#define H_SPEED 0x6f5c270u       /* v0.6 0x96da2: GET_ENTITY_SPEED {ent}, 2 slots (Speed (aim)) */

/* ---- game data, no bias (raw reads and plain calls) ---- */
#define G_CAM_FORWARD 0xdc26980u /* site .text 0x67de5: camera forward XYZ floats */
#define G_ASSET_LOOKUP 0x1ed7be0u /* site .text 0x98905: plain call, edi = asset hash, rax = entry or 0 */
#define G_ENTITY_TO_OBJ 0xaccc70u /* site .text 0x5baf5: plain call, Entity -> object (FUN_0015bae8) */

/* ---- v0.6 constants (menu rodata and immediates) ---- */
#define K_MUZZLE_FWD 1.2f        /* 0xd3740: muzzle = P + 1.2 F */
#define K_MUZZLE_Z 0.6f          /* 0xd36ec: muzzle z lift */
#define K_RAY_NEAR 0.5f          /* 0xd3790: ray start = C + 0.5 F */
#define K_RAY_FAR 300.0f         /* 0xd39c8: ray end = C + 300 F */
#define K_RAY_FLAGS 0x1fu        /* 0x96cde pushq $0x1f: probe flags, slot 4 */
#define K_NO_HIT_DIST2 1000000000.0f /* 0xd3a14: dist2 when the ray found nothing */
#define K_TEN_COUNT 9            /* 0x97e08 pushq $9: extra projectiles per shot */
#define K_TEN_RAND 201u          /* 0x97e32 movl $0xc9: rand range, minus 100 -> -100..100 */
#define K_TEN_SPREAD 0.035f      /* 0xd3698: spread = |E - muzzle| * 0.035 / 100 */
#define K_TEN_DIV 100.0f         /* 0xd3a7c */
#define K_TEN_DAMAGE 25u         /* 0x97e24 pushq $0x19: projectile slot 4 */
#define K_TRIGGER_DAMAGE 100u    /* 0x96a60 pushq $0x64 */
#define K_TRIGGER_CONE 0x3f7f9db2u /* 0x969f9: finder argument 0.9985 */
#define K_SNAP_CONE 0x3f666666u  /* 0x96ab3: finder argument 0.9 */
#define K_REVIVE_CONE 0x3f7eb852u /* 0x980e6: finder argument 0.995 */
#define K_GATE_FRAMES 8u         /* 0x966c1 / 0x969ce: windows are >= 8 frames apart */
#define K_AIM_WINDOW 4u          /* 0x96083: leal 4(,%rax,4): recent-aim window, 8 at high fps */
#define K_FLAGS_SKIP 0x13u       /* 0x96ba7 / 0x9ceea: weapon flags that never aim */
#define K_FLAGS_DEFAULT 0x10u    /* 0x9cba9 default flags byte */
#define K_GUIDED_ASSET 0x1fef3cbdu /* 0x98988 / 0x989d7 */
#define K_GUIDED_DIST2 100.0f    /* 0xd3a7c: shoot further than 10 m */
#define K_GUIDED_TIMER 300       /* 0x98a75 movl $0x12c (0x258 at high fps) */
#define K_GUIDED_SEARCH 270      /* 0x975c6 movl $0x10e: the search window (0x21c at high fps) */
#define K_GUIDED_DAMAGE 100u     /* 0x98a60 pushq $0x64 */
#define K_GUIDED_SPEED 45.0f     /* 0xd3818: steering velocity */
#define K_GUIDED_EPS 0.01f       /* 0xd3858 */
#define K_GRAPPLE_RADIUS2 400.0f /* 0xd3704: FUN_0019d1d1 pick radius squared (20 m) */
#define K_PROP_COUNT 49          /* 0x98b6b cmpl $0x31 */
#define K_PROP_FWD 2.0f          /* 0xd37bc: the prop spawns 2 m in front of the muzzle */
#define K_PROP_SPEED 35.0f       /* 0xd37f4 */
#define K_PROP_LIFT 2.0f         /* 0xd37bc: velocity z lift */
#define K_LASER_ALPHA 0xdcu      /* 0x9d028 movl $0xdc,%esi: line alpha */
#define K_LASER_REACH 0.5f       /* 0xd3790: laser origin = weapon entity + 0.5 F */
#define K_WEAPON_REFRESH 15u     /* 0x96e86 pushq $0xf: weapon entity handle refresh period */
#define K_FIREWORK_SCALE 0.3f    /* 0xd39bc */
#define K_IMPACT_SCALE 1.0f      /* 0xd3650 */
#define K_PTFX_REQUEST_PERIOD 16u /* 0x9d0e9 testl $0xf,frame */
#define K_FLAME_PAD 0x200u       /* 0x96326 orl $0x200,[0x18231c]: R2 */
#define K_FLAME_ASSET 0x48f634adu /* 0x96ff1 movl $0x48f634ad,%edi: the flame particle asset */
#define K_FLAME_EFFECT 0xf9f1245bu /* 0x96ff6 movl $0xf9f1245b,%esi */
#define K_FLAME_PITCH (-1.57079625f) /* 0xd3648 */
#define K_FLAME_REACH 12.0f      /* 0xd3a80: the flame ray is 12 m long */
#define K_FLAME_FX_PERIOD 2u     /* 0x96f80 testb $1: the particle is played on even frames */
#define K_FLAME_RAY_PERIOD 10u   /* 0x9701b pushq $0xa */
#define K_FLAME_BLAST_PERIOD 20u /* 0x9716a pushq $0x14 */
#define K_FLAME_BLAST_DIST2 16.0f /* 0xd3728 */
#define K_FLAME_BLAST_TYPE 2u    /* 0x9717e pushq $2 */
#define K_PAD_R2_BIT 9u          /* 0x960ee / 0x96330 btl $9 */
#define K_PAD_L2_BIT 8u          /* 0x9649a shrl $8 */
#define K_KMH 3.6f               /* 0xd38c4 */
#define K_MPH 2.2369f            /* 0xd3ab0 */
#define K_SPEED_ROUND 0.5f       /* 0xd3790 */
#define K_PI 3.14159274f         /* 0xd39ec */
#define K_TWO_PI 6.28318548f     /* 0xd3604 */
#define K_HALF_PI 1.57079637f    /* 0xd383c */

const uint8_t kGmLaserPalette[8] = {1, 2, 3, 0, 4, 5, 6, 7}; /* .rodata 0xd4708 */
const uint8_t kGmLaserRgb[9][3] = { /* .rodata 0xea730, index = palette byte */
	{255, 255, 255}, {255, 50, 50}, {60, 255, 90}, {70, 130, 255}, {255, 230, 60},
	{255, 90, 200}, {70, 240, 255}, {255, 150, 40}, {0, 0, 0},
};

const uint32_t kGmImpactAssets[12][2] = { /* .rodata 0x1022d0: {asset, effect}, index = Impact FX word */
	{0x00000000u, 0x00000000u}, {0x4f527c3cu, 0x52c2791fu}, {0x4f527c3cu, 0x11326bbcu},
	{0x4f527c3cu, 0xd5929c8du}, {0x48f634adu, 0xa0dba305u}, {0x48f634adu, 0xce43d22eu},
	{0xb6383a18u, 0xacc42462u}, {0xc27bfea1u, 0x638405bfu}, {0xc0fe6b9au, 0x2a14da01u},
	{0xc27bfea1u, 0x186898dcu}, {0xc27bfea1u, 0x4b3fe1c7u}, {0xc0fe6b9au, 0x03d2c5f7u},
};

const GmProp kGmProps[GM_PROP_COUNT] = { /* .rodata 0xfb260 (hash, name offset into 0xfafe0) */
	{0x54fb846b4b7d7821ull, "Bike ramp"},
	{0x5bf44c7b7cc9fe4full, "Bowling ramp"},
	{0xfb6b3117c230e686ull, "Explosive barrel"},
	{0x5d78aec35ae39b98ull, "Explosive jerry can"},
	{0xe76284a5dea5c857ull, "Explosive pumpkin"},
	{0x87b6f2ea54816d80ull, "Exploding watermelon"},
	{0xa547d832edf2e103ull, "Biohazard barrel"},
	{0x0e1145537e1fb77cull, "Lawn flamingo"},
	{0x992c7f4de2e27e16ull, "Inflatable flamingo"},
	{0x068c16b76d9bed91ull, "Inflatable alligator"},
	{0xa771f05517cd6fe8ull, "Stuffed alligator"},
	{0x3cd0fb9012983d63ull, "Inflatable ice cube"},
	{0xb76fdf33b290c7eaull, "Dinghy"},
	{0xe5f2391d468c4722ull, "Beach ball"},
	{0x2a416caecdfe9ac9ull, "Bowling ball"},
	{0xa7106ed7d653ac1eull, "Cannon ball"},
	{0x3505fbfe0f42198full, "Traffic cone"},
	{0xf58da3b9f8cc282eull, "Portable toilet"},
	{0x32486c93e6f55d94ull, "Toilet"},
	{0x562d22a2b2a59d6aull, "Dumpster"},
	{0xcf1460d522d05a67ull, "Shopping cart"},
	{0x94a3f84147ae8483ull, "Hay bale"},
	{0xa60020e0c5a8d3b3ull, "Garden gnome"},
	{0x290e06789ac035a1ull, "Tiki statue"},
	{0xc6bd7f71eabb3f0aull, "Jukebox"},
	{0xe59f5e488a5ed79full, "Piano"},
	{0x8fe45c3c4de4d871ull, "Soda machine"},
	{0x8f05406f0830a899ull, "ATM"},
	{0x8a71eb2c1c204212ull, "Fire hydrant"},
	{0x339846d537db3765ull, "Mailbox"},
	{0x4492d5e6432e8193ull, "Bench"},
	{0x2c89e0d0dc2be180ull, "Sofa"},
	{0x7b6178e02aee5083ull, "TV"},
	{0xc1114394a87fb245ull, "Surfboard"},
	{0x58fd5140111d2e7cull, "BBQ grill"},
	{0xbfbe1f3f93a833ceull, "Coffin"},
	{0x8015f102ccd47040ull, "Wheelchair"},
	{0xcc9bee44b7cb88a4ull, "Skull"},
	{0xced5a017fa6a2c9full, "Giant skull"},
	{0xeb20ccf9e20a45e8ull, "Giant tyre"},
	{0x725c3915dd86a26cull, "Donut"},
	{0xac1e7338ab198c8eull, "Gold bar"},
	{0x43ad0f7814c886a6ull, "Cash trolley"},
	{0xd0eb066852f87a30ull, "Cash bin bag"},
	{0xcc8b2ec5037e818dull, "Duffel bag"},
	{0x37dc370ee2ede8fcull, "Shipping container"},
	{0x6ef495cae5017fd8ull, "Street light"},
	{0x66f8cac5c977f896ull, "Shark jaw"},
	{0x21d04418acc5300dull, "Drum kit"},
};

const GmChoiceCall kGmChoiceCalls[] = {
	/* mode, slots, handler: every dispatcher call of the choice bodies .text 0x97ec8..0x98428 */
	{1, 2, H_SEATS}, {1, 3, H_SEAT_FREE},
	{2, 2, H_KNOCK}, {2, 2, H_ACTIVATE}, {2, 4, H_SET_VELOCITY},
	{3, 2, H_REV_A}, {3, 2, H_REV_B}, {3, 7, H_REV_C}, {3, 4, H_REV_D}, {3, 4, H_REV_E},
	{4, 2, H_FIX},
	{8, 3, H_DOOR},
	{13, 2, H_SPEED},
};
const int kGmChoiceCallCount = (int)(sizeof kGmChoiceCalls / sizeof kGmChoiceCalls[0]);

/* ---- state ---- */
static uint32_t s_rand = 0x9e3779b9u; /* word 0x118ff0 */
static uint32_t s_last_aim;           /* 0x182620 */
static int s_prev_latch;              /* 0x1825b0 */
static int s_prev_gate;               /* 0x1825b8 */
static uint32_t s_last_shot;          /* 0x1825f0 */
static uint32_t s_last_arm;           /* 0x182628 */
static uint32_t s_last_trigger;       /* 0x1825f4 */
static int s_guided_timer;            /* 0x1825a8 */
static FxEntity s_rocket;             /* 0x182660 */
static FxEntity s_weapon_ent;         /* 0x184840 */

void gm_reset(void)
{
	s_rand = 0x9e3779b9u;
	s_last_aim = 0; s_prev_latch = 0; s_prev_gate = 0;
	s_last_shot = 0; s_last_arm = 0; s_last_trigger = 0;
	s_guided_timer = 0;
	s_rocket = (FxEntity){{0, 0}};
	s_weapon_ent = (FxEntity){{0, 0}};
}

/* ---- shared pieces ---- */
uint32_t gm_rand(uint32_t n) /* FUN_00164185 */
{
	uint32_t x = s_rand;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	s_rand = x;
	return n ? x % n : 0u;
}

uint8_t gm_weapon_flags(uint32_t hash) /* FUN_0019cba9: last matching entry wins, no early exit */
{
	uint8_t flags = K_FLAGS_DEFAULT;
	for (unsigned i = 0; i < WEAPON_LIST_COUNT; ++i)
		if (kWeaponList[i].hash == hash) flags = kWeaponList[i].flags;
	if (hash == 0x5595784fu || hash == 0u || hash == 0xa2719263u) flags = K_FLAGS_DEFAULT;
	return flags;
}

uint32_t gm_held_hash(FxEntity ped) /* FUN_0015c18a: slots 3 and 4 repeat the ped (vmovups at 0x5c1b2) */
{
	uint32_t hash = 0;
	const uint64_t args[5] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)&hash, ped.slot[0], ped.slot[1]};
	fx_native(H_HELD, args, 5, 0);
	return hash;
}

int gm_in_vehicle(FxEntity ped) /* FUN_0016e7f8 */
{
	const uint64_t args[3] = {ped.slot[0], ped.slot[1], 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_VEHICLE, args, 3, out);
	return (out[0] | out[1]) != 0;
}

int gm_shooting(FxEntity ped) /* FUN_0019cbe9 at 0x960a4 */
{
	const uint64_t args[2] = {ped.slot[0], ped.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_SHOOTING, args, 2, out);
	return (int)(out[0] & 1u);
}

uint32_t gm_weapon_filter(FxEntity ped, float dist2) /* FUN_0019cec4 */
{
	const uint32_t hash = gm_held_hash(ped);
	const uint8_t flags = gm_weapon_flags(hash);
	if (flags & K_FLAGS_SKIP) return 0;
	if (!(flags & 4u)) return hash;
	if (!(dist2 > K_TEN_DIV)) return 0;        /* 0x9cef9: flag 4 weapons need more than 10 m */
	return gm_in_vehicle(ped) ? 0u : hash;
}

void gm_projectile(FxEntity ped, FxVec3 s, FxVec3 e, uint32_t asset, uint32_t damage) /* FUN_0019cf1d */
{
	const uint64_t args[12] = {fx_xy(s.x, s.y), fx_float(s.z), fx_xy(e.x, e.y), fx_float(e.z),
	                           damage, 1, asset, ped.slot[0], ped.slot[1], 1, 0xbf800000u, 1};
	fx_native(H_PROJECTILE, args, 12, 0);
}

float gm_heading(float a, float b) /* FUN_0015b90e: atan2(a, b), the polynomial 0xd3620..0xd3938 */
{
	const float aa = a < 0 ? -a : a, ab = b < 0 ? -b : b;
	const float hi = aa > ab ? aa : ab, lo = aa > ab ? ab : aa;
	if (!(hi != 0.0f)) return 0.0f;
	const float t = lo / hi, s = t * t;
	float r = t * (((((-0.0117212003f * s + 0.0526533201f) * s - 0.116432868f) * s + 0.193543464f) * s
	               - 0.332623482f) * s + 0.999977231f);
	if (ab < aa) r = K_HALF_PI - r;
	if (b < 0.0f) r = K_PI - r;
	return a < 0.0f ? -r : r;
}

static int ray_wrapper(FxVec3 s, FxVec3 e, FxEntity ignore, FxVec3* hit, FxEntity* ent) /* FUN_0015ebd4 */
{
	const uint64_t start[8] = {fx_xy(s.x, s.y), fx_float(s.z), fx_xy(e.x, e.y), fx_float(e.z),
	                           K_RAY_FLAGS, ignore.slot[0], ignore.slot[1], 0};
	uint64_t id[4] = {0, 0, 0, 0};
	fx_native(H_RAY_START, start, 8, id);
	int32_t flag = 0;
	float pos[4] = {0, 0, 0, 0}, normal[4] = {0, 0, 0, 0};
	uint64_t entity[4] = {0, 0, 0, 0};
	const uint64_t res[6] = {id[0], (uint64_t)(uintptr_t)&flag, (uint64_t)(uintptr_t)pos,
	                         (uint64_t)(uintptr_t)normal, (uint64_t)(uintptr_t)entity, 0};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_RAY_RESULT, res, 6, out);
	hit->x = pos[0]; hit->y = pos[1]; hit->z = pos[2];
	if (ent) *ent = (FxEntity){{entity[0], entity[1]}};
	return (int32_t)out[0] == 2 && flag != 0;
}

static uintptr_t obj_of(FxEntity e) /* FUN_0015bae8: handle -> object through game 0xaccc70 */
{
	if (!fx_valid(e)) return 0;
	const uint64_t arg[1] = {(uint64_t)(uintptr_t)&e};
	return (uintptr_t)fx_call(G_ENTITY_TO_OBJ, arg, 1);
}

static float f_of(uint32_t bits) { union { uint32_t u; float f; } v = {.u = bits}; return v.f; }

/* v0.6 .text 0x95fd8..0x96846 and 0x96c85..0x96d2f. need_ray (r14b) = window | arm | mode-13 tick | !latch | laser. */
int gm_frame_build(GmFrame* f, int need_ray)
{
	if (!fx_player(&f->ped)) return 0;
	const uint64_t q[3] = {f->ped.slot[0], f->ped.slot[1], 1};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_COORDS, q, 3, out);             /* FUN_0015c598 -> coords {ped, 1} */
	f->pos = fx_vec3(out);
	out[0] = out[1] = out[2] = out[3] = 0;
	fx_native(H_CAM_ORIGIN, 0, 0, out);         /* FUN_00167d8f */
	f->cam = fx_vec3(out);
	f->fwd.x = f_of(fx_read32(G_CAM_FORWARD));
	f->fwd.y = f_of(fx_read32(G_CAM_FORWARD + 4));
	f->fwd.z = f_of(fx_read32(G_CAM_FORWARD + 8));
	f->muzzle.x = f->fwd.x * K_MUZZLE_FWD + f->pos.x;
	f->muzzle.y = f->fwd.y * K_MUZZLE_FWD + f->pos.y;
	f->muzzle.z = f->fwd.z * K_MUZZLE_FWD + (f->pos.z + K_MUZZLE_Z);
	const FxVec3 s = {f->cam.x + K_RAY_NEAR * f->fwd.x, f->cam.y + K_RAY_NEAR * f->fwd.y, f->cam.z + K_RAY_NEAR * f->fwd.z};
	const FxVec3 e = {f->cam.x + K_RAY_FAR * f->fwd.x, f->cam.y + K_RAY_FAR * f->fwd.y, f->cam.z + K_RAY_FAR * f->fwd.z};
	f->ped_obj = obj_of(f->ped);                /* FUN_0015bae8 at 0x95ff7 (-0x1a0) */
	{ const uint64_t vq[3] = {f->ped.slot[0], f->ped.slot[1], 0}; uint64_t vo[4] = {0, 0, 0, 0};
	  fx_native(H_VEHICLE, vq, 3, vo);          /* 0x96875: the vehicle object (-0x68) */
	  f->veh_obj = obj_of((FxEntity){{vo[0], vo[1]}}); }
	f->end = e; f->hit = e; f->have_hit = 0; f->dist2 = K_NO_HIT_DIST2;
	if (need_ray) {
		f->have_hit = ray_wrapper(s, e, f->ped, &f->hit, 0);
		if (f->have_hit) {
			f->end = f->hit;
			const float dx = f->hit.x - f->pos.x, dy = f->hit.y - f->pos.y, dz = f->hit.z - f->pos.z;
			f->dist2 = dx * dx + dy * dy + dz * dz; /* 0x97bc4..0x97bfa */
		}
	}
	return 1;
}

int gm_vehicle_aiming(void) /* 0x96032: FUN_0015d01a(0x6c7db30, 0): args {0, 0}, bit 0 */
{
	const uint64_t a[2] = {0, 0};
	uint64_t o[4] = {0, 0, 0, 0};
	fx_native(H_VEH_AIMING, a, 2, o);
	return (int)(o[0] & 1u);
}

/* ---- gates ---- */
/* 0x96029..0x96093. last_aim is set (frame | 1) when L2 is down on foot (flags & 0x11 == 0) or the vehicle
 * aim native says so; the latch holds for 4 frames after it. */
int gm_aim_latch(uint32_t frame, uint32_t pad, uint8_t flags, int menu_open, int in_vehicle)
{
	if (!menu_open) {
		if (in_vehicle ? gm_vehicle_aiming() : (((pad >> K_PAD_L2_BIT) & 1u) && !(flags & 0x11u)))
			s_last_aim = frame | 1u;
	}
	return !menu_open && s_last_aim != 0 && (frame - s_last_aim + 1u) <= K_AIM_WINDOW;
}

int gm_aim_edge(int latch) /* 0x960b7 / 0x96787: latch while the previous latch was 0 */
{
	const int edge = latch && !s_prev_latch;
	s_prev_latch = latch;
	return edge;
}

int gm_shoot_gate(int shooting, int menu_open, int in_vehicle, uint32_t pad, uint8_t flags) /* 0x960d5..0x96ba7 */
{
	if (shooting) return 1;
	if (!menu_open && !in_vehicle && !g_weapon.flamethrower && ((pad >> K_PAD_R2_BIT) & 1u))
		return (flags & K_FLAGS_SKIP) == 0;
	return 0;
}

int gm_shot_window(uint32_t frame, int shooting) /* 0x966b5..0x966cd, last = frame at 0x97c4b */
{
	if (!shooting) return 0;
	const int w = (frame - s_last_shot) >= K_GATE_FRAMES;
	if (w) s_last_shot = frame;
	return w;
}

/* -0x100 at 0x97c0e: the mode on an armed tick, else 0. 0x966a0..0x9670a computes the arm byte:
 * a fresh gate arms every mode, a held gate re-arms every 8th frame except Duplicate (9) and Tether (12). */
int gm_mode_arm(int mode, int gate, uint32_t frame)
{
	const int fresh = gate && !s_prev_gate;
	s_prev_gate = gate;
	int arm;
	if (!gate || fresh || mode == 0) arm = fresh && mode != 0;
	else arm = mode != 9 && mode != 12 && (frame - s_last_arm) >= K_GATE_FRAMES;
	if (arm) s_last_arm = frame;
	return arm ? mode : 0;
}

/* 0x965df..0x96660 + 0x96b80..0x96ba2: what a mode change resets. */
int gm_mode_cleanup(int mode, int latch, GmModeState* st)
{
	if (mode == 6) st->tether_state = 0;                  /* Grapple keeps 0x1825a4, clears 0x1825ac */
	else {
		st->grapple_timer = 0;
		if (mode != 12) st->tether_state = 0;             /* Tether keeps 0x1825ac */
	}
	if (mode == 11 && latch) return 0;                    /* Magnet keeps its list while aiming */
	return 1;                                             /* 0x96601: wipe the 0x80 bytes at 0x182690 */
}

const char* gm_mode_name(int mode)
{
	static const char* const n[14] = {"Off", "Delete", "Force", "Revive", "Repair", "Info", "Grapple", "Paint",
	                                  "Open doors", "Duplicate", "Objects", "Magnet", "Tether", "Speed (aim)"};
	return mode >= 0 && mode < 14 ? n[mode] : "";
}

/* ---- row 0: Tenfold bullets, 0x97d7b..0x97eb8 ---- */
int gm_tenfold_fire(const GmFrame* f, int window)
{
	if (!g_weapon.tenfoldBullets || !window) return 0;
	const uint32_t hash = gm_weapon_filter(f->ped, f->dist2);
	if (!hash) return 0;
	const float dx = f->end.x - f->muzzle.x, dy = f->end.y - f->muzzle.y, dz = f->end.z - f->muzzle.z;
	const float s = __builtin_sqrtf(dx * dx + dy * dy + dz * dz) * K_TEN_SPREAD / K_TEN_DIV;
	for (int i = 0; i < K_TEN_COUNT; ++i) {
		const int32_t rx = (int32_t)gm_rand(K_TEN_RAND) - 100;
		const int32_t ry = (int32_t)gm_rand(K_TEN_RAND) - 100;
		const FxVec3 t = {f->end.x + s * (float)rx, f->end.y + s * (float)ry, 0.0f};
		const int32_t rz = (int32_t)gm_rand(K_TEN_RAND) - 100;
		const FxVec3 e = {t.x, t.y, f->end.z + s * (float)rz};
		gm_projectile(f->ped, f->muzzle, e, hash, K_TEN_DAMAGE);
	}
	return K_TEN_COUNT;
}

/* ---- row 1: Guided rocket ---- */
void gm_guided_idle(void) { if (!g_weapon.guidedRocket) s_guided_timer = 0; } /* 0x96624 */
int gm_guided_timer(void) { return s_guided_timer; }
void gm_guided_set_handle(FxEntity rocket) { s_rocket = rocket; }

/* 0x984b9..0x98a94, only inside the shot window (0x984b9: cmpb $0,-0xd8; je 0x98a0d). The word on, the timer idle,
 * no vehicle object (-0x68, 0x988d3) and the hit further than 10 m. 1 = rocket fired, 0 = gated, -1 = denied
 * (v0.6 plays the error tone 0x5c645(6) and falls through to the Airstrike block). */
int gm_guided_spawn(const GmFrame* f, int window)
{
	if (!window || !g_weapon.guidedRocket || s_guided_timer != 0 || f->veh_obj || !(f->dist2 > K_GUIDED_DIST2)) return 0;
	const uint64_t asset[1] = {K_GUIDED_ASSET};
	if (!fx_call(G_ASSET_LOOKUP, asset, 1)) return -1;    /* 0x98911: no entry for the asset */
	if (g_weapon.bulletType || g_weapon.airstrikeGun) return -1;               /* 0x98916 / 0x9891f */
	if ((gm_weapon_flags(gm_held_hash(f->ped)) & 0x17u) != 0) return -1;      /* 0x98928..0x9893a */
	/* 0x98a1f..0x98a49: FUN_0019d1d1(ped obj, P, 1) marks the nearby peds in the 0x20-byte bitmap at 0x182600
	 * (BLOCKER: object-pool scan not ported); the bitmap clear is not kept. */
	gm_projectile(f->ped, f->muzzle, f->end, K_GUIDED_ASSET, K_GUIDED_DAMAGE);
	s_guided_timer = K_GUIDED_TIMER;                       /* 0x98a6e..0x98a86 */
	s_rocket = (FxEntity){{0, 0}};                         /* 0x98a8c: handle cleared */
	return 1;
}

static void force_apply(FxEntity e, int activate, float x, float y, float z) /* FUN_0016c56f */
{
	if (activate) { const uint64_t a[2] = {e.slot[0], e.slot[1]}; fx_native(H_ACTIVATE, a, 2, 0); }
	const uint64_t v[4] = {e.slot[0], e.slot[1], fx_xy(x, y), fx_float(z)};
	fx_native(H_SET_VELOCITY, v, 4, 0);
}

/* 0x97498..0x975ed. With a live rocket object: timer-- (0 ends it), then the rocket is pushed towards C + 300 F
 * at 45 m/s. With a dead handle the timer drops to 0. With an empty handle the v0.6 pool scan FUN_0019d1d1 +
 * FUN_0015ce1b look for the rocket (BLOCKER: feed it with gm_guided_set_handle before this call); the search gives
 * up once the timer is at or below 270 and the handle is still empty. */
void gm_guided_steer(const GmFrame* f)
{
	if (s_guided_timer == 0) return;
	const uintptr_t obj = obj_of(s_rocket);                /* 0x974a5..0x974b1 */
	if (obj) {
		if (--s_guided_timer == 0) return;                 /* 0x974ba */
		const uint64_t q[3] = {s_rocket.slot[0], s_rocket.slot[1], 1};
		uint64_t out[4] = {0, 0, 0, 0};
		fx_native(H_COORDS, q, 3, out);                    /* 0x974cd: FUN_0016af25 */
		const FxVec3 r = fx_vec3(out);
		const float tx = f->fwd.x * K_RAY_FAR + f->cam.x, ty = f->fwd.y * K_RAY_FAR + f->cam.y,
		            tz = f->fwd.z * K_RAY_FAR + f->cam.z;
		const float dx = tx - r.x, dy = ty - r.y, dz = tz - r.z;
		const float len = __builtin_sqrtf(dx * dx + dy * dy + dz * dz) + K_GUIDED_EPS;
		force_apply(s_rocket, 0, dx / len * K_GUIDED_SPEED, dy / len * K_GUIDED_SPEED, dz / len * K_GUIDED_SPEED);
		return;
	}
	if (fx_valid(s_rocket)) { s_guided_timer = 0; return; } /* 0x9757e..0x975ed: handle without object */
	const int old = s_guided_timer--;                      /* 0x975b2..0x975c0 */
	if (old <= K_GUIDED_SEARCH && !fx_valid(s_rocket)) s_guided_timer = 0;
}

/* ---- row 2: dispatcher bodies whose natives are fully decoded ---- */
void gm_mode_revive(FxEntity ent, int extra) /* 0x98141..0x981d7; extra = FUN_00161d96 result */
{
	const uint64_t e2[2] = {ent.slot[0], ent.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_REV_A, e2, 2, 0);
	fx_native(H_REV_B, e2, 2, out);
	const uint64_t c[7] = {ent.slot[0], ent.slot[1], out[0], 0, 0, 0, 0};
	fx_native(H_REV_C, c, 7, 0);
	const uint64_t d[4] = {ent.slot[0], ent.slot[1], 0, 0};
	fx_native(H_REV_D, d, 4, 0);
	if (extra) {
		const uint64_t x[4] = {ent.slot[0], ent.slot[1], 0x41200000u, 10};
		fx_native(H_REV_E, x, 4, 0);
	}
}

void gm_mode_repair(FxEntity ent) /* 0x981fa..0x98209 */
{
	const uint64_t a[2] = {ent.slot[0], ent.slot[1]};
	fx_native(H_FIX, a, 2, 0);
}

void gm_mode_doors(FxEntity ent) /* 0x98741..0x98767 */
{
	const uint64_t a[3] = {ent.slot[0], ent.slot[1], 1};
	fx_native(H_DOOR, a, 3, 0);
}

int gm_speed_aim(FxEntity ent, int* kmh, int* mph) /* 0x96da2..0x96dfa */
{
	const uint64_t a[2] = {ent.slot[0], ent.slot[1]};
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(H_SPEED, a, 2, out);
	const float v = f_of((uint32_t)out[0]);
	*kmh = (int)(v * K_KMH + K_SPEED_ROUND);
	*mph = (int)(v * K_MPH + K_SPEED_ROUND);
	return 1;
}

/* ---- row 3: Objects ---- */
int gm_prop_index(int word) /* 0x98b5e..0x98b82 */
{
	if (word > 0 && word <= K_PROP_COUNT) return word - 1;
	return (int)gm_rand(K_PROP_COUNT);                     /* 0x98c39: pushq $0x31, FUN_00164185 */
}

const GmProp* gm_prop_pick(int mode, int word)
{
	return mode == 10 ? &kGmProps[gm_prop_index(word)] : 0;
}

void gm_prop_throw(const GmFrame* f, float pos[3], float vel[3]) /* 0x98c43..0x98cb0 */
{
	pos[0] = f->fwd.x * K_PROP_FWD + f->muzzle.x;
	pos[1] = f->fwd.y * K_PROP_FWD + f->muzzle.y;
	pos[2] = f->fwd.z * K_PROP_FWD + f->muzzle.z;
	vel[0] = f->fwd.x * K_PROP_SPEED;
	vel[1] = f->fwd.y * K_PROP_SPEED;
	vel[2] = f->fwd.z * K_PROP_SPEED + K_PROP_LIFT;
}

/* ---- rows 4 and 5 ---- */
int gm_triggerbot_fire(const GmFrame* f, uint32_t frame, int latch, const FxVec3* aim) /* 0x969b5..0x96a77 */
{
	if (!latch || !g_weapon.triggerbot || !aim) return 0;
	if ((frame - s_last_trigger) < K_GATE_FRAMES) return 0;
	const float dx = aim->x - f->pos.x, dy = aim->y - f->pos.y, dz = aim->z - f->pos.z;
	const uint32_t hash = gm_weapon_filter(f->ped, dx * dx + dy * dy + dz * dz);
	if (!hash) return 0;
	gm_projectile(f->ped, f->muzzle, *aim, hash, K_TRIGGER_DAMAGE);
	s_last_trigger = frame;
	return 1;
}

int gm_snap_write(const GmFrame* f, int edge, const FxVec3* aim, int have_obj, float m50, float m54) /* 0x96a84..0x96c5b */
{
	if (!g_weapon.aimSnap || !edge || !aim || !have_obj) return 0;
	const float dx = aim->x - f->cam.x, dy = aim->y - f->cam.y, dz = aim->z - f->cam.z;
	float d = gm_heading(-dx, dy) - gm_heading(-m50, m54);
	if (d > K_PI) d += -K_TWO_PI;
	else if (d < -K_PI) d += K_TWO_PI;
	const float pitch = gm_heading(dz, __builtin_sqrtf(dx * dx + dy * dy));
	const uint64_t a[2] = {fx_float(d), fx_float(pitch)};
	fx_native(H_AIM_WRITE, a, 2, 0);
	return 1;
}

/* ---- rows 6 and 7 ---- */
int gm_laser_palette(int word) /* 0x96f2e..0x96f59: only an upper bound is tested */
{
	return kGmLaserPalette[(word < 0 || word > 7) ? 0 : word]; /* v0.6 tests only > 7; negative never occurs (menu 0..7) */
}

void gm_laser_pack(int palette, const float p[5], uint64_t s[10]) /* FUN_0015b635 */
{
	s[0] = 0xffffffffffffffffull;
	for (int i = 0; i < 4; ++i) s[1 + i] = fx_float(p[i]);   /* the two screen points */
	s[5] = fx_float(p[4]);                                    /* thickness from FUN_0015b4d7 */
	s[6] = kGmLaserRgb[palette][0];
	s[7] = kGmLaserRgb[palette][1];
	s[8] = kGmLaserRgb[palette][2];
	s[9] = K_LASER_ALPHA;
}

/* 0x96e60..0x96f20: the weapon-origin block. It runs when the aim latch is set and the laser or the flame
 * is on, or when the flame is held without the latch. The weapon entity handle (0x184840) is re-read
 * on the aim edge, every 15th frame, or when its object is gone; the origin is the weapon position + 0.5 F, else the muzzle.
 * Returns 1 when the block ran. */
int gm_weapon_origin(const GmFrame* f, int latch, int edge, uint32_t frame, int flame_held, FxVec3* out)
{
	*out = f->muzzle;
	const int run = latch ? (g_weapon.laserSight || flame_held) : flame_held;
	if (!run) return 0;
	if (edge || frame % K_WEAPON_REFRESH == 0 || !obj_of(s_weapon_ent)) { /* 0x96e75..0x96e9e */
		const uint64_t a[3] = {f->ped.slot[0], f->ped.slot[1], 0};
		uint64_t o[4] = {0, 0, 0, 0};
		s_weapon_ent = (FxEntity){{0, 0}};
		fx_native(H_WEAPON_ENT, a, 3, o);
		s_weapon_ent = (FxEntity){{o[0], o[1]}};
	}
	if (obj_of(s_weapon_ent)) {
		const uint64_t q[3] = {s_weapon_ent.slot[0], s_weapon_ent.slot[1], 1};
		uint64_t o[4] = {0, 0, 0, 0};
		fx_native(H_COORDS, q, 3, o);
		const FxVec3 w = fx_vec3(o);
		out->x = f->fwd.x * K_LASER_REACH + w.x;
		out->y = f->fwd.y * K_LASER_REACH + w.y;
		out->z = f->fwd.z * K_LASER_REACH + w.z;
	}
	return 1;
}

/* 0x96f20..0x96f5d: with the latch and the laser on, FUN_0019cf9b draws origin -> E in the palette colour. */
int gm_laser_tick(const GmFrame* f, int latch, const FxVec3* origin, GmLaser* out)
{
	out->active = 0;
	if (!latch || !g_weapon.laserSight) return 0;
	out->start = *origin; out->end = f->end;
	out->palette = gm_laser_palette(g_weapon.laserColour);
	for (int i = 0; i < 3; ++i) out->rgb[i] = kGmLaserRgb[out->palette][i];
	out->alpha = (uint8_t)K_LASER_ALPHA;
	out->active = 1;
	return 1;
}

/* ---- rows 8 and 10: FUN_0019d04b ---- */
static int ptfx_flag(uintptr_t h, uint32_t asset)
{
	const uint64_t a[2] = {asset, 0};
	uint64_t o[4] = {0, 0, 0, 0};
	fx_native(h, a, 2, o);
	return (int)(o[0] & 1u);
}

void gm_ptfx(uint32_t asset, uint32_t effect, FxVec3 pos, float rx, float ry, float scale, uint32_t frame)
{
	if (ptfx_flag(H_PTFX_READY, asset)) {
		(void)ptfx_flag(H_PTFX_SELECT, asset);
		const uint64_t a[11] = {effect, fx_xy(pos.x, pos.y), fx_float(pos.z), fx_float(rx), fx_float(ry),
		                        fx_float(scale), 0, 0, 0, 0, 0};
		fx_native(H_PTFX_PLAY, a, 11, 0);
	} else if ((frame & (K_PTFX_REQUEST_PERIOD - 1u)) == 0) {
		(void)ptfx_flag(H_PTFX_REQUEST, asset);
	}
}

int gm_impact_fx(const GmFrame* f, int window, uint32_t frame) /* 0x97cfb..0x97d4c, needs a ray hit */
{
	const int w = g_weapon.impactFx;
	if (!window || !f->have_hit || w <= 0 || w >= 12) return 0;
	gm_ptfx(kGmImpactAssets[w][0], kGmImpactAssets[w][1], f->hit, 0.0f, 0.0f, K_IMPACT_SCALE, frame);
	return 1;
}

int gm_firework_muzzle(const GmFrame* f, int window, uint32_t frame) /* 0x97d4c..0x97d7b */
{
	if (!window || !g_weapon.fireworkMuzzle) return 0;
	gm_ptfx(kGmImpactAssets[1][0], kGmImpactAssets[1][1], f->muzzle, 0.0f, 0.0f, K_FIREWORK_SCALE, frame);
	return 1;
}

/* ---- row 9: Flamethrower ---- */
/* 0x96310..0x96380: the R2 gate. While the word is on and neither the menu nor a vehicle owns the pad the
 * R2 bit is ORed into the pad override word 0x18231c (returned); R2 held sets the flame flag, and with the
 * aim-state word 0x158a28 at 0 the trigger native 0x707df70 {0, 0} fires. */
uint32_t gm_flame_tick(int menu_open, int in_vehicle, uint32_t pad, uint32_t aim_state, int* held)
{
	*held = 0;
	if (!g_weapon.flamethrower || menu_open || in_vehicle) return 0;
	if ((pad >> K_PAD_R2_BIT) & 1u) {
		*held = 1;
		if (aim_state == 0) {
			const uint64_t a[2] = {0, 0};
			fx_native(H_FLAME, a, 2, 0);
		}
	}
	return K_FLAME_PAD;
}

static int (*s_target_valid)(uintptr_t obj, FxEntity ped);
void gm_set_target_valid(int (*fn)(uintptr_t obj, FxEntity ped)) { s_target_valid = fn; } /* FUN_0019d113 */

/* 0x96f62..0x97186, while the flame is held (origin from gm_weapon_origin). */
int gm_flame_effects(const GmFrame* f, uint32_t frame, const FxVec3* origin)
{
	int issued = 0;
	if ((frame & (K_FLAME_FX_PERIOD - 1u)) == 0) {            /* even frames: the particle */
		const float horiz = __builtin_sqrtf(f->fwd.x * f->fwd.x + f->fwd.y * f->fwd.y);
		const float pitch = gm_heading(f->fwd.z, horiz);
		const float yaw = gm_heading(-f->fwd.x, f->fwd.y);
		gm_ptfx(K_FLAME_ASSET, K_FLAME_EFFECT, *origin, pitch + K_FLAME_PITCH, yaw, 1.0f, frame);
		++issued;
	}
	if (frame % K_FLAME_RAY_PERIOD) return issued;            /* 0x97015: every 10th frame */
	const FxVec3 end = {f->muzzle.x + f->fwd.x * K_FLAME_REACH, f->muzzle.y + f->fwd.y * K_FLAME_REACH,
	                    f->muzzle.z + f->fwd.z * K_FLAME_REACH};
	FxVec3 hit = {0, 0, 0};
	FxEntity ent = {{0, 0}};
	const int ok = ray_wrapper(f->muzzle, end, f->ped, &hit, &ent);
	const uintptr_t obj = obj_of(ent);
	const int own = obj == f->ped_obj || obj == f->veh_obj;
	const int valid = obj && s_target_valid && s_target_valid(obj, f->ped);
	if (obj && !own && valid) {                               /* 0x970e7..0x97123 */
		const uint64_t a[5] = {ent.slot[0], ent.slot[1], 0x3f800000u, 0, 0};
		fx_native(H_IGNITE, a, 5, 0);
		++issued;
	}
	if (!ok || (obj && !own && !valid)) return issued;
	if (obj && own) { /* falls through to the blast check at 0x9713e */ }
	const float dx = hit.x - f->pos.x, dy = hit.y - f->pos.y;
	if (dx * dx + dy * dy > K_FLAME_BLAST_DIST2 && frame % K_FLAME_BLAST_PERIOD == 0) {
		const uint64_t e[9] = {f->ped.slot[0], f->ped.slot[1], fx_xy(hit.x, hit.y), fx_float(hit.z),
		                       K_FLAME_BLAST_TYPE, 0x3f800000u, 1, 0, 0};
		fx_native(H_EXPLOSION, e, 9, 0);
		++issued;
	}
	return issued;
}

/* ---- blockers ---- */
static const char* const kBlockers[GM_ROWS] = {
	"",
	"FUN_0019d1d1 (.text 0x9d1d1) object-pool scan is not ported: the rocket handle (0x182660) comes from gm_guided_set_handle",
	"object-pool scan FUN_0019d1d1 and target finder FUN_0019cc13, class helpers 0x65cc8/0x69c26/0x69d27/0x5c049/0x6b1a8 and the plain delete/paint/duplicate calls (and the Open-doors follow-up helper 0x6d5d7) are not ported: only arm, cleanup, call table, Revive, Repair, Open doors native, Speed (aim) are built",
	"spawn queue FUN_001649b1 / FUN_0019d302 (Spooner creator) is not ported: table, bounds and spawn pos/vel only",
	"target finder FUN_0019cc13 is not ported: the aim point is a caller input",
	"target finder FUN_0019cc13 is not ported: the aim point is a caller input",
	"world-to-screen projection FUN_0015b113/FUN_0015b36e and line thickness FUN_0015b4d7 are not ported: the draw call stays unissued",
	"",
	"",
	"pad override word 0x18231c has no writer in this port (gm_flame_tick returns the mask) and the target validity FUN_0019d113 (class helpers 0x65cc8/0x5c049/0x6b1a8) is a caller hook: without it no entity is ignited and no blast fires at a hit entity",
	"",
};

const char* gm_blocker(int row) { return row >= 0 && row < GM_ROWS ? kBlockers[row] : ""; }
int gm_row_count(void) { return GM_ROWS; }
