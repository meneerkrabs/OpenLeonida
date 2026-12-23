/* Bodyguard Menu, the eleven rows left open by bodyguard_extra.c / bodyguard_effects.c / bodyguard_attack2.c.
 * Transcription of leonida06-menu.elf. Native dispatcher is menu 0x5b9cf/0x5c160 (edi = handler, rsi = args, edx = slots,
 * rcx = out): runtime handler = immediate + 0x400000, tools/v06_port.py --verify checks every "v0.6 0x<site>" define.
 * Raw game functions/data (FUN_0015bae8 -> 0xaccc70, 0x422430, ...) are called with their ELF immediate unchanged, so
 * their defines cite "site .text 0x.." (no bias) and are pinned by tests/test_bodyguard_more.py instead.
 *
 * ROW                          v0.6 code                                     STATE
 *  Add nearest empty car 74/1  .text 0xf339..0xf6bd, FUN_0016b7b8 (0x6b7b8) built
 *  Add my car            74/2  .text 0xf2bd..0xf32d, FUN_0016b7b8           built (v0.6 only registers it, owned = 0)
 *  Remove convoy cars    74/3  .text 0xf287..0xf37c + upkeep 0x1055d..0x10626 built (upkeep deletes only owned cars)
 *  Pet                58/2061  group 8 case 0xd, creation kind 3 0x44cb8     built (spawn through ol_model_spawn_*)
 *  Chauffeur to wp    58/2062  group 8 case 0xe                              INERT: vehicle creator FUN_0019bc68
 *  Dismiss chauffeur  58/2063  group 8 case 0xf                              built, vacuous until a chauffeur exists
 *  Type animation       53/3   prompt 3, .text 0x1d644/0x21970 -> 0x71949    built for Play on = Me, Sync = Off
 *  Type facial anim     53/4   prompt 4, same path, native 0x703b2f0         built for Play on = Me
 *  Become nearest animal 58/2065 group 8 case 0x11                           built (writes g_mdl saved/previous ped)
 *  Tennis swing       58/2067  group 8 case 0x13                             swing built, racket grant INERT
 *  Type weapon name for guards 53/6 prompt 6, .text 0x1d42d..0x1d5d4, 0x2df34 built once a guard list is bound
 * Deviations: toasts are recorded (bodyguard_more_message), the port has no toast primitive; the spawned pet appears
 * where ol_model_spawn_* puts it (3 m ahead) instead of player + forward * 2.0. */
#include "bodyguard_more.h"
#include "bodyguard_menu.h"
#include "bodyguard_effects.h"
#include "bodyguard_attack2.h"
#include "anim_effects.h"
#include "weapon_effects.h"
#include "tables.h"
#include "osk.h"
#include "offsets.h"
#include "globals.h"

/* ---- natives (runtime = v0.6 immediate + 0x400000) ---- */
#define BM_N_PLAYER_VEHICLE 0x6eeeb50u /* v0.6 0xf1f1: GET_VEHICLE_PED_IS_IN {ped, 0} 3 slots -> Entity */
#define BM_N_LAST_VEHICLE   0x719f040u /* v0.6 0xf2c9: 0 slots -> Entity (the "my car" lane) */
#define BM_N_CHANGE_PED     0x707c7a0u /* v0.6 0x3f2ec: CHANGE_PLAYER_PED {0, ped, 0, 0, 0} 6 slots -> bit 0 */
#define BM_N_HAS_WEAPON     0x71791b0u /* v0.6 0x60d1c: FUN_00160ce9 {ped, weapon, 0, 0} 5 slots -> bit 0 */
#define BM_N_WEAPON_READY   0x71791b0u /* v0.6 0x2fe42: equipment poll, same native */
#define BM_N_WEAPON_GIVE    0x717ebc0u /* v0.6 0x2fe8c: equipment give, 8 slots */
#define BM_N_GIVE_CTX       0x717a0b0u /* v0.6 0x6b462: FUN_0016b345 {ped, 0x8171d92, 0x66532dd} 4 slots */
#define BM_N_REL_GROUP      0x705db90u /* v0.6 0x9eed2: FUN_0019f039 {ped, group hash} 3 slots */
#define BM_N_NO_EVENTS      0x7064320u /* v0.6 0x9ef89: FUN_0019f039 {ped, 1} 3 slots */
#define BM_N_GROUP_OF       0x703dc40u /* v0.6 0x44d0d: {player} 2 slots -> group (2 result slots) */
#define BM_N_GROUP_JOIN     0x7045990u /* v0.6 0x44d3b: {ped, group lo, group hi} 4 slots */
#define BM_N_PET_TASK       0x713c070u /* v0.6 0x44db1: pet follow task, 14 slots */
#define BM_N_TASK_DRIVE     0x7133f10u /* v0.6 0x9bf99: FUN_0019bec5 with waypoint, 9 slots */
#define BM_N_TASK_WANDER    0x7133b20u /* v0.6 0x9bfdb: FUN_0019bec5 without waypoint, 7 slots */
#define BM_N_FACE           0x703b2f0u /* v0.6 0x1e349: facial animation {ped, clip, dict} 4 slots */
#define BM_N_DICT_EXISTS    0x70d1830u /* v0.6 0x1d967: _DOES_ANIM_DICT_EXIST {dict} 1 slot */
#define BM_N_DICT_REQUEST   0x70d12e0u /* v0.6 0x1d9ab: REQUEST_ANIM_DICT {dict} 1 slot */
#define BM_N_DICT_LOADED    0x70d1940u /* v0.6 0x1d920: HAS_ANIM_DICT_LOADED {dict} 1 slot */
#define BM_N_DICT_REMOVE    0x70d0d30u /* v0.6 0x1d999: REMOVE_ANIM_DICT {dict} 1 slot */
#define BM_N_TASK_PLAY      0x713e140u /* v0.6 0x1e656: TASK_PLAY_ANIM {ped, block} 3 slots */
#define BM_N_IS_PED         0x6f5b4f0u /* roster liveness, same native bodyguard_effects.c uses */
#define BM_N_STOP_ANIM      0x711d1c0u /* STOP_ANIM_TASK, as anim_effects.c */
#define BM_N_IS_PLAYING     0x6f63630u /* IS_ENTITY_PLAYING_ANIM, as anim_effects.c */

/* ---- raw game functions and data (ELF immediate, no bias) ---- */
#define BM_F_HANDLE_FROM_OBJ 0xc962f0u  /* site .text 0x5ce39: FUN_0015ce1b (obj, out, flag 0 then 2) */
#define BM_F_DELETE_VEHICLE  0x2cca6b0u /* site .text 0x639c3: FUN_0016395b deletes a vehicle object */
#define BM_F_VEH_LAYOUT      0x422430u  /* site .text 0x65d08: vehicle id -> layout (FUN_00165cc8, FUN_0015ee68) */
#define BM_F_VEH_SEATS       0x4029d0u  /* site .text 0xf555: vehicle id -> seat array, entries at +0x84 */
#define BM_F_PED_ELIGIBLE_A  0x4226d0u  /* site .text 0x5c065: FUN_0015c049 */
#define BM_F_PED_ELIGIBLE_B  0x897140u  /* site .text 0x5c09c: FUN_0015c049 */
#define BM_F_PED_INVENTORY   0x1edff60u /* site .text 0x2df95: guard inventory object, [+0x18] must be a pointer */
#define BM_A_VEH_POOL        0xdc27180u /* site .text 0xf339: vehicle pool */
#define BM_A_POOL_A          0xeb58108u /* site .text 0x5c1de: FUN_0015c1d8 */
#define BM_A_POOL_B          0xea3a6c0u /* site .text 0x5c1e8: FUN_0015c1d8 */
#define BM_A_CTX_ARRAY       0xc71ee78u /* site .text 0x6b356: script context array pointer */
#define BM_A_CTX_COUNT       0xc71ee80u /* site .text 0x6b391: u16 count */

/* ---- data constants (no site verification; pinned against the ELF in the test) ---- */
#define BM_CONVOY_RADIUS2   1600.0f /* .rodata 0xd3950 = 40 m squared */
#define BM_ANIMAL_RADIUS2   900.0f  /* .rodata 0xd399c = 30 m squared */
#define BM_SECTOR           32.0f   /* .rodata 0xd3a74 */
#define BM_UPKEEP_WAIT      0x1c2u  /* .text 0x105e0: cmpl $0x1c2 */
#define BM_HUMAN_CLASS      0xf6a70676u /* archetype + 0x264 */
#define BM_GROUP_GUARD      0xa448ef1cu /* FUN_0019f039 .text 0x9f053 */
#define BM_CTX_ID           0x8171d92u
#define BM_CTX_ARG          0x66532ddu
#define BM_CTX_MAGIC        0xa72fa80ull
#define BM_RACKET           0x7b806aceu /* Tennis Racket, kWeaponList index 100 */
#define BM_TENNIS_DICT      0xa9e09b7au /* .text 0x4544c: FUN_00171805(0xa9e09b7a, 0, 0) */
#define BM_TASK_FLAGS       0x104083u   /* FUN_0019bec5 slot constant */
#define BM_TASK_RADIUS      0x41200000u /* 10.0f */
#define BM_LOAD_TICKS       300
#define BM_JOB_STALL        600
#define BM_EQUIP_PHASE      15
#define BM_ROSTER_MAX       32          /* v0.6 roster 0x283e30: 0x20 entries */
enum { BM_KIND_PET = 3, BM_KIND_CHAUFFEUR = 5 };
enum { BM_PROMPT_ANIM = 3, BM_PROMPT_FACE = 4, BM_PROMPT_GUARD_WEAPON = 6 };

/* kModels indices of the three pet hashes at .rodata 0x102260 (checked against tables/decoded.c in the test). */
static const int kPetModel[3] = {419, 414, 399};
static const uint8_t kChauffeurSpeed[3] = {15, 30, 45}; /* .rodata 0x102278 */

static const char kMsgNoCarNear[] = "No empty car within 40 m";       /* 0xe37d2 */
static const char kMsgConvoyFull[] = "The convoy is full (8 cars)";   /* v0.7.1 text; v0.6 0xe64bd said 3 */
static const char kMsgCarAdded[] = "Convoy car added";               /* 0xe4dc4 */
static const char kMsgNoOwnCar[] = "No car of yours to add";         /* 0xdbea4 */
static const char kMsgCarJoins[] = "Your car joins the convoy once you are out of it"; /* 0xe23b3 */
static const char kMsgNoAnimal[] = "No animal within 30 m";          /* 0xe46ab */
static const char kMsgReturnBody[] = "Return to your body before saving"; /* 0xe5cdd */
static const char kMsgRacketAsk[] = "Tennis: adds a racket to your saved weapons. Press again"; /* 0xe5140 */
static const char kMsgPlayOnMe[] = "Animations: set Play on = me for the swing"; /* 0xe277e */

/* v0.6 FUN_0016b345 grant value per kWeaponList entry, .rodata 0xf8c20 (0x6f words) */
static const uint32_t kAmmo[WEAPON_LIST_COUNT] = {
	0x6ad6a697u, 0x120dd084u, 0x218d1b9bu, 0x56942dedu, 0x25df60b3u, 0x086fe8e8u,
	0xf54dc2eau, 0xf98c69fcu, 0x0b5a2363u, 0x4d962bb7u, 0x2e6b942du, 0x985d9d85u,
	0xee6e6e53u, 0x24de69e6u, 0x974ce4e8u, 0xb457ddecu, 0xefca4c63u, 0x10a512dcu,
	0x475fc6ebu, 0x09c23e69u, 0x742ab553u, 0x14374787u, 0x097f53adu, 0x09bac92du,
	0x43530bb0u, 0x2bcfb20au, 0xa50658fcu, 0xa99deb62u, 0x3e1d1cf3u, 0x38bcf7b8u,
	0xe6ff6be3u, 0x13063edeu, 0xb5717120u, 0xae11dba5u, 0x98ae91c3u, 0x0ae05fb7u,
	0xba1880bau, 0xc8f6b31du, 0x5f99671cu, 0x57f5acd1u, 0x06d4222du, 0x43a642c7u,
	0xf454b5bau, 0xb5f1f0bfu, 0x85c04711u, 0x41614431u, 0xae75aedbu, 0x09e378feu,
	0x636719b7u, 0xbe776f6au, 0x85e99abeu, 0x087c514fu, 0x48f1a820u, 0xb66cd0a9u,
	0xe079f2a8u, 0xe3de6b57u, 0x400f8bb1u, 0x3dc9a051u, 0xed91b978u, 0xc0d07de1u,
	0x20751c7cu, 0x66e5cbb0u, 0xa6dc2f7fu, 0xa8dd9075u, 0x2d41f098u, 0x2ed3826au,
	0xcc57d712u, 0xad58b854u, 0x02dafeafu, 0x4f7b3770u, 0x70c76554u, 0xcfca330bu,
	0x90dfafceu, 0x213d04f1u, 0xf49ee9d4u, 0x3ebd451cu, 0xe374e2b9u, 0x712ac488u,
	0xd3b62165u, 0x75828886u, 0x3cef87eeu, 0x10139f89u, 0x82b1c22au, 0x523c8dc6u,
	0x9213a203u, 0x16e9b2a8u, 0x53dc197fu, 0x2e6b55b2u, 0x1229c973u, 0xf9c11f71u,
	0x656e540bu, 0x133a5789u, 0x4c2b9285u, 0x4831bc23u, 0x6842f488u, 0x563a56b8u,
	0x92681488u, 0xfc7f22adu, 0x1d95e4b8u, 0xb0311fd8u, 0xde99368bu, 0xd63a3bbcu,
	0x9867643bu, 0xf91bf1a8u, 0x3387f7c9u, 0x3f50746fu, 0x8603b6c8u, 0xc508a0cau,
	0x3ad86e4du, 0xcd0575a9u, 0x4b701a1cu,
};
/* pre-finalizer hash of every weapon display name, .rodata 0xf0180 + entry.w16: (h * 9 >> 11 ^ h * 9) of the raw hash.
 * The display-name blob itself is not in this port; the v0.6 compare (0x1d4f3) only needs this value. */
static const uint32_t kNamePre[WEAPON_LIST_COUNT] = {
	0x2a1dcdfbu, 0xeea9a0d2u, 0xbbb84f84u, 0xfc6e2f41u, 0x6bb5e75bu, 0xbfdc7c79u,
	0xaf551c9eu, 0xd3637d20u, 0x8800d57du, 0x80205479u, 0x10de1b7du, 0xeb7abddcu,
	0xda29339au, 0xcc0f7d85u, 0x898a2e4cu, 0x0b72568cu, 0xcf9dcda5u, 0x02b9c869u,
	0xfeb7361cu, 0x33bb8990u, 0xb4dec80bu, 0x48d53442u, 0xacf04fd3u, 0x7f6890b4u,
	0xc574f539u, 0x8b5046afu, 0x1b4524c2u, 0x3862d898u, 0x813eddb9u, 0x6e8602c9u,
	0xaaf63396u, 0xf0d48724u, 0xb607cfe5u, 0x129765ebu, 0xe262ee45u, 0x1f365ed0u,
	0xdd79f22bu, 0x1c72dbecu, 0x1ebea800u, 0x95367bfau, 0x401b3ec7u, 0x33bb07e5u,
	0x332fd9a8u, 0xc6531403u, 0x7f9e3ac0u, 0xadca93bcu, 0x9c4154f8u, 0xdbd69930u,
	0x900fe2bbu, 0x60725b4cu, 0xfb847c57u, 0x96643454u, 0x35c22708u, 0xd820f2e9u,
	0x84d756fbu, 0x09a78521u, 0xb37c934au, 0xa570add3u, 0xb5175888u, 0x8e88f576u,
	0xade826beu, 0x3225f44au, 0xacf8725eu, 0xaf763051u, 0x42bae5dbu, 0x41cd3679u,
	0x58e9fe9du, 0x06182568u, 0xe01234e8u, 0xe9e4717bu, 0x7aaa6033u, 0x773b700fu,
	0x3169bc5fu, 0x3d893d63u, 0x47941402u, 0xa8eba40au, 0x3ea86dd4u, 0xc504f3ddu,
	0xe9992f35u, 0x32b5b4dcu, 0x96480909u, 0xc1fe88c3u, 0xb8d4599fu, 0xe8d77172u,
	0xacf92edau, 0x4d92158du, 0x5a66f01bu, 0xc54aee6du, 0xbd081469u, 0xbdf42f06u,
	0x5f1b8826u, 0xcd4aa747u, 0x8759b1abu, 0x61d6363fu, 0x85ba6764u, 0xfd949fa6u,
	0x793f254du, 0x23d947a7u, 0x19ae07a0u, 0xd26ebfb2u, 0xb87aa28du, 0x436da276u,
	0x77d79569u, 0x3f91d21du, 0x839cd3cdu, 0x7e7d4db6u, 0x179bcaf3u, 0x50c22491u,
	0xe8a9b5eeu, 0x60ea340eu, 0x194c8b0au,
};

/* ------------------------------------------------------------------------------------------------ state */
typedef struct { FxEntity h; uint8_t owned, release; uint32_t stamp; } CvSlot;
typedef struct { FxEntity e; uint8_t kind; } RosterEntry;
typedef struct { FxEntity e; uint32_t weapon; unsigned ticks; } EquipEntry;
typedef struct { int state; FxEntity ped; uint32_t dict, clip; int ticks, loop; } HashPlay; /* 0 free 1 loading 2 playing */

static CvSlot s_cv[BM_CONVOY_SLOTS];
static RosterEntry s_roster[BM_ROSTER_MAX];
static EquipEntry s_equip[BM_GUARD_MAX];
static struct { int active, waiting, ticks, kind, model; } s_job;
static HashPlay s_hp;
static uint8_t s_block[ANIM_BLOCK_SIZE];
static struct { uint32_t dict, clip; FxEntity ped; int loading, ticks; } s_face;
static int s_prompt;               /* 0 none, else the open OSK prompt id (v0.6 DAT_0014cd70) */
static uint32_t s_tennis_stamp;    /* v0.6 DAT_0028428c */
static int s_animal_body;          /* v0.6 DAT_00284134 */
static uint64_t s_posted;
static const char* s_message;
static BmGuardList s_guards;

/* ------------------------------------------------------------------------------------------------ helpers */
static int same(FxEntity a, FxEntity b) { return a.slot[0] == b.slot[0] && a.slot[1] == b.slot[1]; }
/* FUN_0015b09c acceptance test for a game pointer: set, 8-byte aligned, in user space. */
static int ptr_ok(uint64_t p) { return p && !(p & 7u) && p >= 0x10000u && p < ((uint64_t)1 << 47); }
static uintptr_t gptr(uintptr_t addr) { uint64_t v = fx_read64(addr); return ptr_ok(v) ? (uintptr_t)v : 0; }
static uintptr_t obj_of(FxEntity e) { return fx_valid(e) ? fx_entity_from_handle(e.slot) : 0; } /* FUN_0015bae8 */
static float as_float(uint32_t bits) { union { uint32_t u; float f; } v = {.u = bits}; return v.f; }
static void msg(const char* text) { s_message = text; }

/* FUN_0015c1d8: both handle pools keep 0x200 entries of headroom. */
static int pool_room(uintptr_t addr)
{
	uintptr_t p = gptr(addr);
	return p && fx_read32(p + 0x10) + 0x200u < fx_read32(p + 0xc);
}

/* FUN_0015ce1b: object -> handle through game 0xc962f0 (flag 0, then flag 2 when the pools have room). */
static FxEntity handle_of(uintptr_t obj)
{
	FxEntity h = {{0, 0}};
	if (!obj || !fx_read64(obj + 0x20)) return h;
	uint64_t a[3] = {obj, (uintptr_t)&h, 0};
	fx_call(BM_F_HANDLE_FROM_OBJ, a, 3);
	if (!(h.slot[0] | h.slot[1]) && pool_room(BM_A_POOL_A) && pool_room(BM_A_POOL_B)) {
		a[2] = 2;
		fx_call(BM_F_HANDLE_FROM_OBJ, a, 3);
	}
	return h;
}

static uint64_t layout_of(uintptr_t obj)
{
	uint64_t a[1] = {fx_read32(obj + 0x9c)};
	return fx_call(BM_F_VEH_LAYOUT, a, 1);
}

/* FUN_00165cc8: vehicle object with a layout. */
static int veh_valid(uintptr_t o)
{
	if (!o || (fx_read32(o + 0x30) & 0xffu) != 2) return 0;
	if (!ptr_ok(fx_read64(o + 0x38))) return 0;
	return layout_of(o) != 0;
}

/* FUN_0015ee68: seat count byte of the vehicle layout. */
static unsigned seat_total(uintptr_t o)
{
	uintptr_t l = (uintptr_t)layout_of(o);
	if (!l) return 0;
	uint64_t s = fx_read64(l + 0x670);
	if (!s) s = fx_read64(l + 0x668);
	return s ? (fx_read32((uintptr_t)s + 0x83c) >> 8) & 0xffu : 0;
}

/* FUN_0015ea2c: seat entry (0x1ffff = empty). */
static uint32_t seat_entry(uintptr_t o, unsigned i)
{
	uint64_t a[1] = {fx_read32(o + 0x9c)};
	uintptr_t s = (uintptr_t)fx_call(BM_F_VEH_SEATS, a, 1);
	return (i < 0x10u && s) ? fx_read32(s + 0x84 + 4u * i) & 0x1ffffu : 0x1ffffu;
}

/* FUN_0016b877: every seat empty. */
static int seats_empty(uintptr_t o)
{
	unsigned n = seat_total(o);
	if (n > 0x10u) n = 0x10u;
	for (unsigned i = 0; i < n; ++i)
		if (seat_entry(o, i) != 0x1ffffu) return 0;
	return 1;
}

/* FUN_0015ee07 over kVeh (.rodata 0xf1e30, 16-byte rows, flag byte +0xd). */
int bm_vehicle_class(uint64_t model)
{
	if (!model) return 0;
	for (unsigned i = 0; i < sizeof kVeh / sizeof kVeh[0]; ++i) {
		if (((uint64_t)kVeh[i].u_00 | ((uint64_t)kVeh[i].u_04 << 32)) != model) continue;
		unsigned flags = (kVeh[i].u_0c >> 8) & 0xffu;
		if (flags & 4u) return 3;
		if (flags & 8u) return 4;
		if (!(flags & 3u)) return (i - 0x9fu < 0x1bu) + 1;
		return 0;
	}
	return 0;
}

static int veh_class(uintptr_t o)
{
	uintptr_t info = (uintptr_t)fx_read64(o + 0x20);
	if (!info) return 0;
	return bm_vehicle_class(fx_read64(info + 0x60));
}

static void obj_xy(uintptr_t o, float* x, float* y)
{
	uint32_t cells = fx_read32(o + 0x7c); /* int16 +0x7c, int16 +0x7e */
	*x = as_float(fx_read32(o + 0x70)) + BM_SECTOR * (float)(int16_t)(cells & 0xffffu);
	*y = as_float(fx_read32(o + 0x74)) + BM_SECTOR * (float)(int16_t)(cells >> 16);
}

static FxEntity player_vehicle(FxEntity ped)
{
	uint64_t a[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
	fx_native(BM_N_PLAYER_VEHICLE, a, 3, out);
	return (FxEntity){{out[0], out[1]}};
}

static int alive(FxEntity e)
{
	uint64_t a[2] = {e.slot[0], e.slot[1]}, out[4] = {0, 0, 0, 0};
	if (!fx_valid(e)) return 0;
	fx_native(BM_N_IS_PED, a, 2, out);
	return (int)(out[0] & 1u);
}

/* ------------------------------------------------------------------------------------------------ hashing */
uint32_t bm_joaat_raw(uint32_t seed, const char* text)
{
	uint32_t h = seed;
	for (; text && *text; ++text) { /* FUN_001669bf: ASCII upper case folded, h = (h + c) * 0x401, h ^= h >> 6 */
		uint32_t c = (uint8_t)*text;
		if (c - 0x41u < 0x1au) c += 0x20;
		h = (h + c) * 0x401u;
		h ^= h >> 6;
	}
	return h;
}

static uint32_t pre_final(uint32_t raw) { uint32_t h9 = raw * 9u; return (h9 >> 11) ^ h9; }
uint32_t bm_joaat_final(uint32_t raw) { return pre_final(raw) * 0x8001u; }

/* 0x1d16a..0x1d195: leading spaces skipped, trailing spaces cut. Returns the first character. */
static char* trim(char* text)
{
	while (*text == ' ') ++text;
	char* end = text;
	while (*end) ++end;
	while (end > text && end[-1] == ' ') *--end = 0;
	return text;
}

int bm_split_dict_clip(char* text, const char** dict, const char** clip)
{
	char* p = text;
	while (*p && *p != ' ') ++p;
	if (!*p) return 0;       /* 0x1d64d: end of text without a space -> "no match" */
	*p++ = 0;                /* 0x1d716 */
	while (*p == ' ') ++p;   /* 0x1d71a */
	if (!*p) return 0;
	*dict = text;
	*clip = p;
	return 1;
}

int bm_weapon_find(const char* text)
{
	if (!text) return -1;
	uint32_t raw = bm_joaat_raw(0, text), h = bm_joaat_final(raw), pre = pre_final(raw);
	uint32_t hs = bm_joaat_final(bm_joaat_raw(bm_joaat_raw(0, "weaponspec_"), text));
	uint32_t hw = bm_joaat_final(bm_joaat_raw(bm_joaat_raw(0, "weapon_"), text));
	for (int i = 0; i < WEAPON_LIST_COUNT; ++i) {
		const WeaponListEntry* e = &kWeaponList[i];
		if (e->hash == h || e->hash == hs) return i; /* 0x1d4b7..0x1d4c8 */
		if (kNamePre[i] == pre) return i;            /* 0x1d4ce..0x1d4f7 */
		if (!(e->flags & 0x20u) && (e->w08 == h || e->w08 == hw)) return i; /* 0x1d4fd..0x1d519 */
	}
	return -1;
}

uint32_t bm_grant_ammo(int index) { return index >= 0 && index < WEAPON_LIST_COUNT ? kAmmo[index] : 0; }

/* ------------------------------------------------------------------------------------------------ pure task builders */
int bm_pet_task(FxEntity pet, FxEntity player, uint64_t args[14])
{
	for (int i = 0; i < 14; ++i) args[i] = 0;
	args[0] = pet.slot[0];
	args[1] = pet.slot[1];
	args[2] = player.slot[0];
	args[3] = player.slot[1];
	args[4] = 0xbfc000003f800000ull; /* .rodata 0xd44a0: {1.0f, -1.5f} */
	args[6] = 0x40000000u;           /* .rodata 0xd4480 as sign-extended qwords: {2.0f, -1, 2.0f, 1} */
	args[7] = ~UINT64_C(0);
	args[8] = 0x40000000u;
	args[9] = 1;
	return 14;
}

int bm_chauffeur_task(FxEntity ped, FxEntity vehicle, int speed_choice, int has_waypoint, float wx, float wy, float z,
                      uint64_t args[9], uintptr_t* handler)
{
	for (int i = 0; i < 9; ++i) args[i] = 0;
	args[0] = ped.slot[0];
	args[1] = ped.slot[1];
	args[2] = vehicle.slot[0];
	args[3] = vehicle.slot[1];
	unsigned index = (speed_choice < 0 || speed_choice > 2) ? 0u : (unsigned)speed_choice; /* 0x9bf04..0x9bf21 */
	uint64_t speed = fx_float((float)kChauffeurSpeed[index]);
	if (!has_waypoint) {
		args[4] = speed;
		args[5] = BM_TASK_FLAGS;
		args[6] = 0;
		*handler = BM_N_TASK_WANDER;
		return 7;
	}
	args[4] = fx_xy(wx, wy);
	args[5] = fx_float(z);
	args[6] = speed;
	args[7] = BM_TASK_FLAGS;
	args[8] = BM_TASK_RADIUS;
	*handler = BM_N_TASK_DRIVE;
	return 9;
}

int bm_tennis_step(int has_racket, uint32_t now, uint32_t* stamp, int flag_set, int play_on)
{
	if (!has_racket) {
		if (*stamp) {
			uint32_t window = flag_set ? 0xb4u : 0x5au; /* DAT_0024ea28 == 0 -> 0x5a */
			if (now - *stamp < window) {
				*stamp = 0;
				return BM_TENNIS_GIVE_PLAY;
			}
		}
		*stamp = now | 1u;
		return BM_TENNIS_ASK;
	}
	return play_on == 0 ? BM_TENNIS_PLAY : BM_TENNIS_PLAY_ON_MSG;
}

/* ------------------------------------------------------------------------------------------------ convoy */
/* FUN_0016b7b8: 1 added, 0 already in the convoy, -1 full. */
int bodyguard_more_convoy_add(FxEntity h, int owned)
{
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i)
		if (same(h, s_cv[i].h) && !s_cv[i].release) return 0;
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i) {
		if (obj_of(s_cv[i].h)) continue; /* an empty slot is one whose handle no longer resolves */
		s_cv[i].h = h;
		s_cv[i].owned = (uint8_t)owned;
		s_cv[i].release = 0;
		s_cv[i].stamp = 0;
		return 1;
	}
	return -1;
}

static int convoy_report(int added, const char* ok_text, const char* zero_text)
{
	if (added > 0) {
		msg(ok_text);
		fx_sound_ok(); /* rbx = 3 on both lanes */
		return 1;
	}
	msg(added < 0 ? kMsgConvoyFull : zero_text);
	fx_sound_fail();
	return 0;
}

/* 0xf339..0xf6bd */
static int convoy_nearest(void)
{
	FxEntity ped;
	FxVec3 pos;
	if (!fx_player(&ped) || !fx_coords(ped, &pos)) return 0;
	uintptr_t own = obj_of(player_vehicle(ped));
	uintptr_t pool = gptr(BM_A_VEH_POOL), base = 0, slots = 0;
	unsigned count = 0;
	if (pool) {
		base = (uintptr_t)fx_read64(pool);
		slots = (uintptr_t)fx_read64(pool + 0x20);
		if (base && slots) count = fx_read32(pool + 0xc);
	}
	float best = BM_CONVOY_RADIUS2;
	uintptr_t pick = 0;
	if (count > 0x400u) count = 0; /* 0xf4d0: cmpl $0x400 / ja -> no scan */
	for (unsigned i = 0; i < count; ++i) {
		if (~fx_read32(slots + 4u * i) & 0x1ffffu) continue;
		uintptr_t o = base + (uintptr_t)fx_read32(pool + 8) * i;
		if (o == own) continue;                                        /* 0xf50c */
		if (!veh_valid(o)) continue;                                   /* 0xf51a: FUN_00165cc8 */
		if ((fx_read32(o + 0xe8) & 0x380000u) == 0x180000u) continue;   /* 0xf534 */
		if (!seat_total(o)) continue;                                  /* 0xf542: FUN_0015ee68 */
		if (seat_entry(o, 0) != 0x1ffffu) continue;                    /* 0xf54f..0xf56e: seat 0 taken */
		if (veh_class(o) > 2) continue;                                /* 0xf577: FUN_0015ee07 */
		float x, y;
		obj_xy(o, &x, &y);
		float dx = x - pos.x, dy = y - pos.y, d2 = dx * dx + dy * dy;
		if (!(d2 < best)) continue;                                    /* 0xf5c4 */
		FxEntity h = handle_of(o);
		int dup = 0;
		for (int k = 0; k < BM_CONVOY_SLOTS; ++k) dup |= same(h, s_cv[k].h); /* 0xf5fa..0xf61a */
		if (dup) continue;
		if (h.slot[0] | h.slot[1]) { best = d2; pick = o; }            /* 0xf643 */
	}
	if (!pick) {
		msg(kMsgNoCarNear);
		fx_sound_fail();
		return 0;
	}
	return convoy_report(bodyguard_more_convoy_add(handle_of(pick), 0), kMsgCarAdded, kMsgNoCarNear);
}

/* 0xf2bd..0xf32d */
static int convoy_mine(void)
{
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(BM_N_LAST_VEHICLE, 0, 0, out);
	FxEntity h = {{out[0], out[1]}};
	uintptr_t o = obj_of(h);
	if (!o || !veh_valid(o) || !seat_total(o)) {
		msg(kMsgNoOwnCar);
		fx_sound_fail();
		return 0;
	}
	return convoy_report(bodyguard_more_convoy_add(h, 0), kMsgCarJoins, kMsgNoOwnCar);
}

/* 0xf287..0xf37c */
static int convoy_remove(void)
{
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i) {
		if (!fx_valid(s_cv[i].h)) continue;
		s_cv[i].release = 1;
		s_cv[i].stamp = (uint32_t)g_frame;
	}
	fx_sound_ok(); /* FUN_0015c645(3) */
	return 1;
}

/* FUN_0016395b: delete the vehicle unless the player sits in it, then empty the slot. */
static void release_vehicle(CvSlot* s, FxEntity ped)
{
	uintptr_t o = obj_of(s->h);
	if (o && (fx_read32(o + 0x30) & 0xffu) == 2) {
		if (o == obj_of(player_vehicle(ped))) return;
		uint64_t a[1] = {o};
		fx_call(BM_F_DELETE_VEHICLE, a, 1);
	}
	s->h = (FxEntity){{0, 0}};
}

/* per-frame upkeep 0x1055d..0x10626. The loop is gated by r13b (0x80(%rsp), written in the action entry at 0xf24b and
 * reloaded at 0x10709); its producer for the per-frame entry is not traced, so the forced-delete branch it selects
 * (0x1059d..0x105a2) is not modelled. Only cars this module added (owned = 0) pass through, and for those the
 * release path below is the whole of v0.6's behaviour. */
static void convoy_upkeep(void)
{
	int any = 0;
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i) any |= fx_valid(s_cv[i].h);
	FxEntity ped;
	if (!any || !fx_player(&ped)) return;
	uintptr_t pv = obj_of(player_vehicle(ped));
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i) {
		CvSlot* s = &s_cv[i];
		if (!fx_valid(s->h)) continue;
		uintptr_t o = obj_of(s->h);
		if (o) {
			if (!s->release) continue;                                                              /* 0x105a4 */
			if (s->owned && !seats_empty(o) && (uint32_t)g_frame - s->stamp <= BM_UPKEEP_WAIT) continue; /* 0x105c5..0x105e5 */
			if (s->owned && o != pv && seats_empty(o)) release_vehicle(s, ped);                      /* 0x105e7..0x10614 */
		}
		s->h = (FxEntity){{0, 0}};                                                                  /* 0x10619 */
		s->owned = s->release = 0;
		s->stamp = 0;
	}
}

/* ------------------------------------------------------------------------------------------------ roster, pets */
static int roster_add(FxEntity e, int kind)
{
	for (int i = 0; i < BM_ROSTER_MAX; ++i)
		if (!s_roster[i].kind) { s_roster[i].e = e; s_roster[i].kind = (uint8_t)kind; return 1; }
	return 0;
}

static int rostered(uintptr_t o)
{
	for (int i = 0; i < BM_ROSTER_MAX; ++i)
		if (s_roster[i].kind && obj_of(s_roster[i].e) == o) return 1;
	return 0;
}

/* FUN_0019b039(mask): remove roster peds of the kinds in the mask. */
static int sweep(unsigned mask)
{
	int n = 0;
	for (int i = 0; i < BM_ROSTER_MAX; ++i) {
		if (!s_roster[i].kind || !((mask >> s_roster[i].kind) & 1u)) continue;
		if (alive(s_roster[i].e)) { ol_bodyguard_ped_remove(s_roster[i].e); ++n; }
		s_roster[i].kind = 0;
	}
	return n;
}

int bodyguard_more_delete_spawned(void) { return sweep((1u << BM_KIND_PET) | (1u << BM_KIND_CHAUFFEUR)); }
int bodyguard_more_pets(void) { int n = 0; for (int i = 0; i < BM_ROSTER_MAX; ++i) n += s_roster[i].kind == BM_KIND_PET; return n; }

/* creation kind 3 (.text 0x44cb8..0x44ec0): guard group natives, group join, follow task */
static void pet_setup(FxEntity ped, FxEntity player)
{
	uint64_t g[3] = {ped.slot[0], ped.slot[1], BM_GROUP_GUARD};
	fx_native(BM_N_REL_GROUP, g, 3, 0);
	uint64_t e[3] = {ped.slot[0], ped.slot[1], 1};
	fx_native(BM_N_NO_EVENTS, e, 3, 0);
	if (ol_bodyguard_group_ready()) {
		uint64_t p[2] = {player.slot[0], player.slot[1]}, group[4] = {0, 0, 0, 0};
		fx_native(BM_N_GROUP_OF, p, 2, group);
		uint64_t j[4] = {ped.slot[0], ped.slot[1], group[0], group[1]};
		fx_native(BM_N_GROUP_JOIN, j, 4, 0);
	}
	if (ol_bodyguard_task_room()) {
		uint64_t t[14];
		bm_pet_task(ped, player, t);
		fx_native(BM_N_PET_TASK, t, 14, 0);
	}
}

static int busy_elsewhere(void) { return bodyguard_effects_busy() || ba2_busy(); }

static int job_start(int kind, int model)
{
	if (s_job.active || busy_elsewhere()) { fx_sound_fail(); return 0; } /* FUN_0019bb8a: FUN_0015c645(6) */
	s_job.active = 1;
	s_job.waiting = s_job.ticks = 0;
	s_job.kind = kind;
	s_job.model = model;
	return 1;
}

static void job_end(int made)
{
	s_job.active = s_job.waiting = 0;
	if (made) fx_sound_ok(); else fx_sound_fail(); /* FUN_0019afe3: 3 + 3 * (nothing made) */
}

static void job_tick(void)
{
	if (!s_job.active) return;
	FxEntity player;
	if (!fx_player(&player)) { job_end(0); return; }
	if (!s_job.waiting) {
		int r = ol_model_spawn_request(s_job.model);
		if (r > 0) { s_job.waiting = 1; s_job.ticks = 0; }
		else if (r < 0 || ++s_job.ticks > BM_JOB_STALL) job_end(0);
		return;
	}
	FxEntity ped = {{0, 0}};
	int st = ol_model_spawn_take(&ped);
	if (st == 0) { if (++s_job.ticks > BM_JOB_STALL) job_end(0); return; }
	s_job.waiting = 0;
	if (st < 0 || same(ped, player) || !alive(ped) || !roster_add(ped, s_job.kind)) { job_end(0); return; }
	if (s_job.kind == BM_KIND_PET) pet_setup(ped, player);
	s_job.active = 0; /* count 1 */
}

/* ------------------------------------------------------------------------------------------------ become animal */
static int ped_eligible(uintptr_t o) /* FUN_0015c049 */
{
	if ((fx_read32(o + 0x30) & 0xffu) != 3) return 0;
	uint64_t a[1] = {fx_read32(o + 0x9c)};
	if (!fx_call(BM_F_PED_ELIGIBLE_A, a, 1)) return 0;
	if (!ptr_ok(fx_read64(o + 0x38))) return 0;
	return fx_call(BM_F_PED_ELIGIBLE_B, a, 1) != 0;
}

static int ped_alive(uintptr_t o) /* FUN_0019be7f */
{
	uintptr_t states = gptr(GAME_ENTITY_STATES);
	return states && (fx_read32(states + (fx_read32(o + 0x9c) & 0x1ffffu)) & 0xffu) < 5u;
}

static int become_animal(void)
{
	FxEntity player;
	FxVec3 pos;
	if (!fx_player(&player) || !fx_coords(player, &pos)) return 0;
	uintptr_t me = obj_of(player), pool = gptr(GAME_PED_POOL);
	unsigned cap = pool ? fx_read32(pool + 0xc) : 0;
	if (cap > 0x1000u) cap = 0x1000u;
	float best = BM_ANIMAL_RADIUS2;
	uintptr_t pick = 0;
	for (unsigned i = 0; i < cap; ++i) { /* FUN_0015b322 + the filters at 0xf1dc..0xf2a4 */
		uintptr_t slots = (uintptr_t)fx_read64(pool + 0x20), base = (uintptr_t)fx_read64(pool);
		if (!ptr_ok(slots) || !base || (~fx_read32(slots + 4u * i) & 0x1ffffu)) continue;
		uintptr_t o = base + (uintptr_t)fx_read32(pool + 8) * i;
		uint64_t arch = fx_read64(o + 0x20);
		if (arch < 0x10000u || arch >= ((uint64_t)1 << 47) || (arch & 7u)) continue;
		if (o == me || (fx_read32(o + 0x30) & 0xffu) != 3) continue;
		if (fx_read32((uintptr_t)arch + 0x264) == BM_HUMAN_CLASS) continue; /* animals only */
		if (!ped_alive(o) || (fx_read32(o + 0xe8) & 0x380000u) == 0x180000u || !ped_eligible(o)) continue;
		if (rostered(o)) continue;
		float x, y;
		obj_xy(o, &x, &y);
		float dx = x - pos.x, dy = y - pos.y, d2 = dx * dx + dy * dy;
		if (d2 < best) { best = d2; pick = o; }
	}
	if (!pick) { msg(kMsgNoAnimal); return 0; }
	FxEntity animal = handle_of(pick);
	uint64_t a[6] = {0, animal.slot[0], animal.slot[1], 0, 0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(BM_N_CHANGE_PED, a, 6, out);
	if (!(out[0] & 1u)) { fx_sound_fail(); return 0; } /* LAB_0013e8c0 */
	if (!(g_mdl.saved_ped_id[0] | g_mdl.saved_ped_id[1])) { /* DAT_002525d0/d8: only when nothing is saved yet */
		g_mdl.saved_ped_id[0] = player.slot[0];
		g_mdl.saved_ped_id[1] = player.slot[1];
	}
	g_mdl.previous_ped_id[0] = animal.slot[0]; /* the ped the Return row compares the current player against */
	g_mdl.previous_ped_id[1] = animal.slot[1];
	s_animal_body = 1;
	msg(kMsgReturnBody);
	fx_sound_ok();
	return 1;
}

int bodyguard_more_animal_body(void) { return s_animal_body; }

/* ------------------------------------------------------------------------------------------------ animation requests */
static void put32(int offset, uint32_t value)
{
	for (int i = 0; i < 4; ++i) s_block[offset + i] = (uint8_t)(value >> (8 * i));
}

static int dict_native(uintptr_t handler, uint32_t dict)
{
	uint64_t a[1] = {dict}, out[4] = {0, 0, 0, 0};
	fx_native(handler, a, 1, out);
	return (int)(out[0] & 1u);
}

/* FUN_00171949 for a dictionary hash: existence check, request, loading state. 1 = accepted. */
static int hp_request(FxEntity ped, uint32_t dict, uint32_t clip, int loop)
{
	if (!dict_native(BM_N_DICT_EXISTS, dict)) return 0;
	dict_native(BM_N_DICT_REQUEST, dict);
	s_hp.state = 1;
	s_hp.ped = ped;
	s_hp.dict = dict;
	s_hp.clip = clip;
	s_hp.ticks = 0;
	s_hp.loop = loop;
	return 1;
}

static void hp_release(void)
{
	if (s_hp.state == 2 && fx_valid(s_hp.ped)) {
		uint64_t a[5] = {s_hp.ped.slot[0], s_hp.ped.slot[1], s_hp.dict, s_hp.clip, fx_float(0.25f)};
		fx_native(BM_N_STOP_ANIM, a, 5, 0);
	}
	if (s_hp.state) dict_native(BM_N_DICT_REMOVE, s_hp.dict);
	s_hp.state = 0;
}

static void hp_tick(void)
{
	if (!s_hp.state) return;
	FxEntity ped;
	if (!fx_valid(s_hp.ped) || !fx_player(&ped) || !same(ped, s_hp.ped)) { hp_release(); return; }
	if (s_hp.state == 1) {
		if (!dict_native(BM_N_DICT_LOADED, s_hp.dict)) {
			if (s_hp.ticks++ >= BM_LOAD_TICKS) hp_release();
			return;
		}
		uint32_t clip = s_hp.clip;
		if (!anim_clip_resolve(s_hp.dict, &clip) || !clip) { hp_release(); return; }
		s_hp.clip = clip;
		for (int i = 0; i < ANIM_BLOCK_SIZE; ++i) s_block[i] = 0;
		put32(ANIM_BLOCK_DICT, s_hp.dict);
		put32(ANIM_BLOCK_CLIP, clip);
		put32(ANIM_BLOCK_ONE_A, 0x3f800000u);
		put32(ANIM_BLOCK_ONE_B, 0x3f800000u);
		put32(ANIM_BLOCK_BLEND_A, 0x3e800000u);
		put32(ANIM_BLOCK_BLEND_B, 0x3e800000u);
		put32(ANIM_BLOCK_MINUS1, 0xffffffffu);
		put32(ANIM_BLOCK_LOOP, s_hp.loop ? 1u : 0u);
		put32(ANIM_BLOCK_BLEND_C, 0x3e800000u);
		uint64_t a[3] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)s_block};
		fx_native(BM_N_TASK_PLAY, a, 3, 0);
		s_hp.ticks = 0;
		s_hp.state = 2;
		return;
	}
	if (s_hp.loop || ++s_hp.ticks < 60 || s_hp.ticks % 30) return;
	uint64_t a[5] = {ped.slot[0], ped.slot[1], s_hp.dict, s_hp.clip, 1}, out[4] = {0, 0, 0, 0};
	fx_native(BM_N_IS_PLAYING, a, 5, out);
	if (!(out[0] & 1u)) hp_release();
}

/* facial request, .text 0x1e2db..0x1e34e: dictionary loaded and task room, then the face native */
static void face_release(void)
{
	if (s_face.dict) dict_native(BM_N_DICT_REMOVE, s_face.dict);
	s_face.dict = 0;
	s_face.loading = 0;
}

static int face_request(FxEntity ped, uint32_t dict, uint32_t clip)
{
	if (!dict_native(BM_N_DICT_EXISTS, dict)) return 0;
	if (s_face.dict && s_face.dict != dict) face_release();
	dict_native(BM_N_DICT_REQUEST, dict);
	s_face.dict = dict;
	s_face.clip = clip;
	s_face.ped = ped;
	s_face.loading = 1;
	s_face.ticks = 0;
	return 1;
}

static void face_tick(void)
{
	if (!s_face.loading) return;
	FxEntity ped;
	if (!fx_player(&ped) || !same(ped, s_face.ped) || s_face.ticks++ >= BM_LOAD_TICKS) { face_release(); return; }
	if (!dict_native(BM_N_DICT_LOADED, s_face.dict) || !ol_bodyguard_task_room()) return;
	uint64_t a[4] = {ped.slot[0], ped.slot[1], s_face.clip, s_face.dict}; /* clip first, then dictionary */
	fx_native(BM_N_FACE, a, 4, 0);
	s_face.loading = 0;
}

void bodyguard_more_anim_stop(void)
{
	hp_release();
	face_release();
}

/* Typed text -> request. Targets: only Play on = Me; Sync = Off for the body animation. */
static int typed_request(int prompt, char* text)
{
	const char *dict, *clip;
	FxEntity ped;
	if (!bm_split_dict_clip(text, &dict, &clip)) { fx_sound_fail(); return 0; } /* "kb: no match", tone 6 */
	if (g_bodyguard.play_on != 0 || (prompt == BM_PROMPT_ANIM && g_bodyguard.sync_partner != 0) ||
	    !fx_player(&ped)) { fx_sound_fail(); return -1; }
	if (prompt == BM_PROMPT_FACE) {
		if (!face_request(ped, bm_joaat_final(bm_joaat_raw(0, dict)), bm_joaat_final(bm_joaat_raw(0, clip)))) {
			fx_sound_fail();
			return 0;
		}
		return 1;
	}
	if (!anim_effects_play(ped, dict, clip, g_bodyguard.loop)) { fx_sound_fail(); return 0; }
	return 1;
}

/* ------------------------------------------------------------------------------------------------ typed names */
static void equip_add(FxEntity e, uint32_t weapon)
{
	for (int i = 0; i < BM_GUARD_MAX; ++i)
		if (!s_equip[i].weapon || same(s_equip[i].e, e)) { s_equip[i].e = e; s_equip[i].weapon = weapon; s_equip[i].ticks = 0; return; }
}

static uintptr_t script_ctx(void) /* FUN_0016b345 context scan, same walk as bodyguard_attack2.c */
{
	uint64_t arr = fx_read64(BM_A_CTX_ARRAY);
	uint32_t n = arr ? (fx_read32(BM_A_CTX_COUNT) & 0xffffu) : 0;
	if (n > 0xfff) return 0;
	for (uint32_t i = 0; i < n; ++i) {
		uintptr_t e = (uintptr_t)arr + 0x10u + (uintptr_t)i * 0x18u;
		if (fx_read32(e - 0x10u) != BM_CTX_ID || (fx_read32(e) & 0xffffu) != 1u) continue;
		uint64_t holder = fx_read64(e - 8u);
		uint64_t ctx = holder ? fx_read64((uintptr_t)holder) : 0;
		if (!ctx) continue;
		return fx_read64((uintptr_t)ctx) == BM_CTX_MAGIC ? (uintptr_t)ctx : 0;
	}
	return 0;
}

/* FUN_0016b345(handle, weapon): the last list entry with that hash picks the grant value */
static int grant_weapon(FxEntity ped, uint32_t weapon)
{
	int index = -1;
	for (int i = 0; weapon && i < WEAPON_LIST_COUNT; ++i)
		if (kWeaponList[i].hash == weapon) index = i;
	uintptr_t ctx = index >= 0 ? script_ctx() : 0;
	if (!ctx) return 0;
	uint32_t save[5];
	for (int i = 0; i < 5; ++i) save[i] = fx_read32(ctx + 0x18u + 4u * (unsigned)i);
	fx_write32(ctx + 0x18u, weapon);
	fx_write32(ctx + 0x1cu, kAmmo[index]);
	fx_write32(ctx + 0x20u, 0);
	fx_write32(ctx + 0x24u, 500);
	fx_write32(ctx + 0x28u, 0);
	uint64_t a[4] = {ped.slot[0], ped.slot[1], BM_CTX_ID, BM_CTX_ARG};
	fx_native(BM_N_GIVE_CTX, a, 4, 0);
	for (int i = 0; i < 5; ++i) fx_write32(ctx + 0x18u + 4u * (unsigned)i, save[i]);
	return 1;
}

static int guard_weapon_text(char* text)
{
	int index = bm_weapon_find(text);
	if (index < 0 || !s_guards) { fx_sound_fail(); return 0; } /* "kb: no match", tone 6 */
	FxEntity guards[BM_GUARD_MAX];
	int n = s_guards(guards, BM_GUARD_MAX), given = 0;
	uint32_t weapon = kWeaponList[index].hash;
	for (int i = 0; weapon && i < n && i < BM_GUARD_MAX; ++i) { /* 0x2dfa8..0x2e017 */
		uintptr_t o = obj_of(guards[i]);
		if (!o) continue;
		uint64_t a[1] = {fx_read32(o + 0x9c)};
		uint64_t inv = fx_call(BM_F_PED_INVENTORY, a, 1);
		if (!ptr_ok(inv) || !ptr_ok(fx_read64((uintptr_t)inv + 0x18))) continue;
		if (!grant_weapon(guards[i], weapon)) continue;
		equip_add(guards[i], weapon); /* slot +0x10 = 1, +0x20 = weapon: the 0x2fe12 equipment job */
		++given;
	}
	if (given) fx_sound_ok(); else fx_sound_fail();
	return given > 0;
}

static void equip_tick(void)
{
	for (int i = 0; i < BM_GUARD_MAX; ++i) {
		EquipEntry* q = &s_equip[i];
		if (!q->weapon) continue;
		if (q->ticks >= BM_JOB_STALL) { q->weapon = 0; fx_sound_fail(); continue; }
		if (q->ticks++ % BM_EQUIP_PHASE) continue;
		uint64_t a[8] = {q->e.slot[0], q->e.slot[1], q->weapon, 0, 0, 0, 0, 0}, out[4] = {0, 0, 0, 0};
		fx_native(BM_N_WEAPON_READY, a, 5, out);
		if (!(out[0] & 1u)) continue;
		a[3] = a[6] = 1;
		fx_native(BM_N_WEAPON_GIVE, a, 8, 0);
		q->weapon = 0;
	}
}

static int osk_begin(int prompt)
{
	static const char* const kTitle[] = {0, 0, 0, "Animation: dict clip", "Facial animation: dict clip", 0,
	                                     "Weapon name for guards"}; /* table .rodata 0xbd9c0 */
	if (s_prompt || ol_osk_state_value() == 0 || !ol_osk_open(kTitle[prompt], 0)) { fx_sound_fail(); return 0; }
	s_prompt = prompt;
	return 1;
}

static void osk_tick(void)
{
	if (!s_prompt) return;
	char text[160];
	int result = ol_osk_poll(text, sizeof text);
	if (!result) return;
	int prompt = s_prompt;
	s_prompt = 0;
	if (result != 1) return; /* closed without text: nothing, no sound */
	char* t = trim(text);
	if (prompt == BM_PROMPT_GUARD_WEAPON) guard_weapon_text(t);
	else typed_request(prompt, t);
}

int bodyguard_more_keyboard_busy(void) { return s_prompt != 0; }

/* ------------------------------------------------------------------------------------------------ tennis */
static int tennis(void)
{
	FxEntity ped;
	if (!fx_player(&ped)) return 0;
	uint64_t a[5] = {ped.slot[0], ped.slot[1], BM_RACKET, 0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(BM_N_HAS_WEAPON, a, 5, out); /* FUN_00160ce9 */
	int step = bm_tennis_step((int)(out[0] & 1u), (uint32_t)g_frame, &s_tennis_stamp, 0, g_bodyguard.play_on);
	if (step == BM_TENNIS_ASK) { msg(kMsgRacketAsk); return 1; }
	if (step == BM_TENNIS_GIVE_PLAY) { /* FUN_00160d3b(100, FUN_0016e3e6(..)) is not ported: the racket stays missing */
		fx_sound_fail();
		return -1;
	}
	if (step == BM_TENNIS_PLAY_ON_MSG) { msg(kMsgPlayOnMe); return 1; }
	if (g_bodyguard.sync_partner != 0) { fx_sound_fail(); return -1; } /* partner flow of FUN_00171949 not ported */
	if (!hp_request(ped, BM_TENNIS_DICT, 0, g_bodyguard.loop)) { fx_sound_fail(); return 0; }
	return 1;
}

/* ------------------------------------------------------------------------------------------------ dispatch */
int bodyguard_more_supported(int32_t page, uint8_t action, int32_t arg)
{
	if (action == BODYGUARD_ACTION_CONVOY) return page == BODYGUARD_CONVOY_PAGE && arg >= 1 && arg <= 3;
	if (action == BODYGUARD_ACTION_ANIM)
		return (page == BODYGUARD_ANIMATIONS_PAGE && (arg == BODYGUARD_ANIM_TYPE || arg == BODYGUARD_ANIM_TYPE_FACE)) ||
		       (page == BODYGUARD_MENU_PAGE && arg == BODYGUARD_ANIM_TYPE_WEAPON);
	if (action != BODYGUARD_ACTION_EXTRA) return 0;
	if (page == BODYGUARD_OTHER_PEDS_PAGE)
		return arg == BODYGUARD_PED_PET || arg == BODYGUARD_PED_CHAUFFEUR || arg == BODYGUARD_PED_DISMISS_CHAUFFEUR;
	return page == BODYGUARD_PLAYER_ACTIONS_PAGE && (arg == BODYGUARD_PED_BECOME_ANIMAL || arg == BODYGUARD_PED_TENNIS);
}

int bodyguard_more_post(int32_t page, uint8_t action, int32_t arg)
{
	if (!bodyguard_more_supported(page, action, arg)) return 0;
	__atomic_store_n(&s_posted, ((uint64_t)page << 40) | ((uint64_t)action << 32) | (uint32_t)arg, __ATOMIC_RELEASE);
	return 1;
}

const char* bodyguard_more_blocker(int32_t page, uint8_t action, int32_t arg)
{
	if (!bodyguard_more_supported(page, action, arg)) return 0;
	if (arg == BODYGUARD_PED_CHAUFFEUR)
		return "vehicle creation: FUN_0019bc68 -> FUN_0015d11c (game fn 0x57a8970, request 0x233b80), FUN_0015e9d9 ground probe "
		       "and FUN_0015b90e heading are not ported (same blocker as Vehicle attackers); waypoint reader FUN_0015cca6 "
		       "(0xb392958) and ground z FUN_0019b396 (0x6d739e0) are not ported either; the drive task FUN_0019bec5 is "
		       "transcribed in bm_chauffeur_task";
	if (arg == BODYGUARD_PED_TENNIS)
		return "racket grant: FUN_00160d3b -> FUN_00160d4f -> FUN_00160e3a calls game 0x1edc2b0 with 9 arguments and three "
		       "scratch buffers (0x2397c0, 0x239860, 0x239900), count from FUN_0016e3e6 (0x1ed7be0, 0x42b0080, 0x834a90); "
		       "fx_call carries at most 6 register arguments. Swing with the racket already held is built";
	if (arg == BODYGUARD_ANIM_TYPE || arg == BODYGUARD_ANIM_TYPE_FACE)
		return "targets: FUN_00172f7e kinds 1..6 (ped-pool scan with the relationship classes of 0xfce40 / +0x15c8, Spooner "
		       "roster FUN_0015d4d5) are not ported, only Play on = Me; Sync with partner != Off starts the partner flow "
		       "(FUN_00171949 param_6, DAT_00251b74..b98) which is not ported either";
	if (arg == BODYGUARD_ANIM_TYPE_WEAPON && !s_guards)
		return "no accessor for the guard roster (v0.6 0x128a20, 8 slots of 0x60): bodyguard_effects.c keeps it static; "
		       "bind one with bodyguard_more_bind_guards(). Name lanes 1..3 use kWeaponList, lane 4 the pre-hash table";
	return 0;
}

int bodyguard_more_action(int32_t page, uint8_t action, int32_t arg)
{
	if (!bodyguard_more_supported(page, action, arg)) return 0;
	s_message = 0;
	if (action == BODYGUARD_ACTION_CONVOY) return arg == 1 ? convoy_nearest() : arg == 2 ? convoy_mine() : convoy_remove();
	if (action == BODYGUARD_ACTION_ANIM) {
		if (arg == BODYGUARD_ANIM_TYPE_WEAPON && !s_guards) { fx_sound_fail(); return -1; }
		return osk_begin(arg == BODYGUARD_ANIM_TYPE ? BM_PROMPT_ANIM : arg == BODYGUARD_ANIM_TYPE_FACE ? BM_PROMPT_FACE
		                                                                                                 : BM_PROMPT_GUARD_WEAPON);
	}
	switch (arg) {
	case BODYGUARD_PED_PET: return job_start(BM_KIND_PET, kPetModel[(g_bodyguard.pet < 0 || g_bodyguard.pet > 2) ? 0 : g_bodyguard.pet]);
	case BODYGUARD_PED_CHAUFFEUR: fx_sound_fail(); return -1;
	case BODYGUARD_PED_DISMISS_CHAUFFEUR:
		sweep(1u << BM_KIND_CHAUFFEUR);
		if (s_job.active && s_job.kind == BM_KIND_CHAUFFEUR) s_job.active = s_job.waiting = 0; /* FUN_0019afe3 */
		/* FUN_0019b27c(0): releases the chauffeur car in DAT_00284140[0]; no producer exists in this port, so nothing to release */
		return 1;
	case BODYGUARD_PED_BECOME_ANIMAL: return become_animal();
	default: return tennis();
	}
}

void bodyguard_more_tick(void)
{
	uint64_t word = __atomic_exchange_n(&s_posted, 0, __ATOMIC_ACQ_REL);
	if (word) bodyguard_more_action((int32_t)(word >> 40), (uint8_t)(word >> 32), (int32_t)word);
	/* Zelfde regel als in chaos_more.c: niets in behandeling betekent geen enkele aanraking met
	 * het spel. De deeltjes hieronder zijn elk al gegate, maar deze vroege terugkeer houdt de
	 * module in de laadfase volledig van het spel af. */
	int busy = s_job.active || s_job.waiting || s_prompt || s_face.loading || s_hp.state;
	for (int i = 0; i < BM_ROSTER_MAX && !busy; ++i) busy = s_roster[i].kind != 0;
	for (int i = 0; i < BM_CONVOY_SLOTS && !busy; ++i) busy = fx_valid(s_cv[i].h);
	for (int i = 0; i < BM_GUARD_MAX && !busy; ++i) busy = s_equip[i].weapon != 0;
	if (!busy) return;
	osk_tick();
	job_tick();
	face_tick();
	hp_tick();
	equip_tick();
	convoy_upkeep();
	for (int i = 0; i < BM_ROSTER_MAX; ++i) /* one liveness probe per tick */
		if (s_roster[i].kind && !alive(s_roster[i].e)) { s_roster[i].kind = 0; break; }
}

/* ------------------------------------------------------------------------------------------------ read-outs */
const char* bodyguard_more_message(void) { return s_message; }
void bodyguard_more_bind_guards(BmGuardList list) { s_guards = list; }
int bodyguard_more_busy(void) { return s_job.active || s_prompt; }

int bodyguard_more_convoy_slot(int index, FxEntity* handle, int* owned, int* release, uint32_t* stamp)
{
	if (index < 0 || index >= BM_CONVOY_SLOTS) return 0;
	if (handle) *handle = s_cv[index].h;
	if (owned) *owned = s_cv[index].owned;
	if (release) *release = s_cv[index].release;
	if (stamp) *stamp = s_cv[index].stamp;
	return fx_valid(s_cv[index].h);
}

int bodyguard_more_convoy_count(void)
{
	int n = 0;
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i) n += fx_valid(s_cv[i].h);
	return n;
}

void bodyguard_more_reset(void)
{
	for (int i = 0; i < BM_CONVOY_SLOTS; ++i) s_cv[i] = (CvSlot){{{0, 0}}, 0, 0, 0};
	for (int i = 0; i < BM_ROSTER_MAX; ++i) s_roster[i].kind = 0;
	for (int i = 0; i < BM_GUARD_MAX; ++i) s_equip[i].weapon = 0;
	s_job.active = s_job.waiting = 0;
	s_hp.state = 0;
	s_face.dict = 0;
	s_face.loading = 0;
	s_prompt = 0;
	s_tennis_stamp = 0;
	s_animal_body = 0;
	s_posted = 0;
	s_message = 0;
	s_guards = 0;
}
