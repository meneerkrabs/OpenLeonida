/* Weapon > Fun guns, game side. See weapon_funguns.h.
 *
 * EVIDENCE: leonida06-menu.elf main fun-gun body .text 0x39432..0x3b54d, dispatcher
 * wrappers 0x5b9cf/0x5c160 (edi = v0.6 address, rsi = args, edx = slots, rcx = out),
 * 0x689ee (2 slots, returns out[0] low dword), 0x5d01a ({a,0}, 2 slots, returns bit 0),
 * 0x5bae8 (handle non-zero test), 0x6c56f (force wrapper). Runtime handler = v0.6 + 0x400000.
 *
 * ROWS (docs/v06-worklist.csv, kWeaponFunGuns, addrs column):
 *  0 0x1974e        hit branch: GET_VEHICLE_PED_IS_IN(0x6aeeb50, 3 slots, 0x197a5) + 13-tick gate
 *  1 0x39432        trace acquire vs hold/release, entity handle 0x1585d0/0x1585e0
 *  2 0x39b85        field lifetime/enumeration: 48-slot list 0x158620, 0x30 entries, rescan
 *  3 0x39c89;0x39cb6 hold force scaling 6 / 3*s+3 / 33
 *  4 0x39fc6;0x3a939 choice-to-model table 0xfc3f0, streaming states 0x158960
 *  5 0x3a94b;0x3ab81;0x96341 ground hit vs projected endpoint, shared aim state 0x158a28
 *  6 0x39b40        release impulse slider*10, z*t+2
 *  7 0x3952c;0x39a16 acquire cap 120 / hold clamp
 *  8 0x394fc;0x4952b button edge/hold + input suppression
 *  9 0x3a439;0x3b4bb melee event gate + force native args
 * 10 0x3a4a6;0x3b54d melee scaling
 * 11 0x3a442;0x3b4a2 damage event/position/explosion args
 * 12 0x3a41d;0x3b456 kill target, owner must be the local player
 */
#include "weapon_funguns.h"

/* ---- handlers (runtime = v0.6 + 0x400000) ---- */
#define H_ACTIVATE_PHYSICS 0x708f5f0u /* v0.6 0x6c598; wrapper 0x6c56f, 2 slots */
#define H_SET_VELOCITY 0x6f61490u /* v0.6 0x6c5de; wrapper 0x6c56f, 4 slots */
#define H_VEHICLE_OF_PED 0x6eeeb50u /* v0.6 0x197a5; tsv GET_VEHICLE_PED_IS_IN, 3 slots */
#define H_AIM_STATE_A 0x70374d0u /* v0.6 0x3962b; via 0x689ee, 2 slots; shared aim-state read */
#define H_AIM_STATE_B 0x70392e0u /* v0.6 0x3a62a; via 0x689ee, 2 slots; local ped input state */
#define H_MODEL_LOADED 0x70d0cd0u /* v0.6 0x3a016; via 0x5d01a, {model,0} 2 slots */
#define H_MODEL_RELEASE 0x70d6590u /* v0.6 0x3a0c4; via 0x5d01a, {model,0} 2 slots */
#define H_MODEL_VALID 0x70d1c90u /* v0.6 0x3a112; tsv Hash model, via 0x5d01a */
#define H_MODEL_IS_PED 0x70d2250u /* v0.6 0x3a127; tsv IS_MODEL_A_PED, via 0x5d01a */
#define H_REQUEST_MODEL 0x70d1e10u /* v0.6 0x3a14d; tsv REQUEST_MODEL, 2 slots, via 0x5b9cf */
#define H_SPAWN_DONE 0x6fadd30u /* v0.6 0x3a54f; 2 slots {ent0, ent1&0xffffffff}, bit 0 */
#define H_DAMAGED_BY 0x6f6fcf0u /* v0.6 0x3b24b; 6 slots {ent, owner, 0,0}; tsv name unknown, role inferred */
#define H_TARGET_MARK 0x6f6dc80u /* v0.6 0x3b1cb; 2 slots {ent} */
#define H_LAST_ATTACKER 0x7046ca0u /* v0.6 0x3b33e; 2 slots {ped}, out = 2 qwords; tsv name unknown, role inferred */
#define H_KILL_CALL 0x6f5e690u /* v0.6 0x3b498; 7 slots {ent, 0, owner(2), 0,0} */

/* ---- v0.6 constants (menu rodata, read from the ELF) ---- */
#define K_ONE 1.0f /* 0xd3650 */
#define K_TEN 10.0f /* 0xd3654: also the release multiplier and the slider cap */
#define K_TWO 2.0f /* 0xd37bc */
#define K_SIX 6.0f /* 0xd3700 */
#define K_HOLD_MAX 33.0f /* 0xd37a4 */
#define K_THREE 3.0f /* 0xd39c0 */
#define K_FOUR 4.0f /* 0xd3824 */
#define K_FIVE 5.0f /* 0xd391c */
#define K_EIGHT 8.0f /* 0xd369c */
#define K_ONE_HALF 1.5f /* 0xd36e4 */
#define K_ACQUIRE_CAP 120.0f /* word 0x1193fc (initial value 120) */
#define K_DIST_STEP 0.25f /* 0xd3744[0] dpad step */
static const float kDistMin[2] = {3.0f, 7.0f}; /* 0xd4cf8: index = (type == 2) */
#define BTN_DIST_UP 0x800u /* mask 0xd4e30[0] */
#define BTN_DIST_DOWN 0x400u /* mask 0xd4e30[1] */

static const uint64_t kModels[10] = { /* rodata 0xfc3f0, index = choice (0 unused) */
	0x0000000000000000ull, 0x0323ea959daf6d5cull, 0x90672f82474e460full,
	0xe69175f200b551c1ull, 0x1bbce74e70dfe583ull, 0x502a0dac6f986643ull,
	0xd824844d21a18524ull, 0xf54fe917bd4c3602ull, 0xd955e0d015e02b62ull,
	0xf66d786383a564c6ull,
};

static const char* const kBlockers[13] = {
	"hit branch stores the hit point in words 0x141204..0x14120c; the dependent state words are menu-internal",
	"acquisition tick needs aim origin helper 0x67d8f and entity lookup 0x5b09c/0x6af25 (not transcribed)",
	"field enumeration needs entity-pool walker 0x5b322/0x6c24c and pool record layout (+0x7c/+0x70, +0x9c)",
	"",
	"spawn creation uses direct non-dispatcher game calls 0x2ec0430 / 0x1d07e80 / 0x2eee7d0 (not mapped)",
	"projected-endpoint ray uses helpers 0x5ebd4 (ray pair) and 0x5c6b0; shared aim word 0x158a28 owner unknown",
	"",
	"clamp is transcribed; the hold-distance word 0x1585e8 is menu-internal state",
	"game-input suppression writes the pad mask word (r12) in 0x49500..0x495fa; pad-block layout not mapped",
	"melee event gate words 0x158920/0x158924 are set by an unported event hook",
	"",
	"damage position/explosion args come from helper 0x6e906/0x6e954 (not transcribed); repeated-event guard words 0x1591c0..0x1591cc",
	"owner check uses LAST_ATTACKER 0x7046ca0 vs words 0x1591b0; trigger (0x158928) is menu-internal",
};

static int ent2(uintptr_t h, uint64_t a, uint64_t b, int slots)
{
	uint64_t args[2] = {a, b}, out[4] = {0, 0, 0, 0};
	fx_native(h, args, slots, out);
	return (int)(out[0] & 1u);
}

void funguns_force_apply(FxEntity ent, int activate, float x, float y, float z)
{
	uint64_t out[4] = {0, 0, 0, 0};
	if (activate) {
		uint64_t a[2] = {ent.slot[0], ent.slot[1]};
		fx_native(H_ACTIVATE_PHYSICS, a, 2, out);
	}
	uint64_t v[4] = {ent.slot[0], ent.slot[1], fx_xy(x, y), fx_float(z)};
	fx_native(H_SET_VELOCITY, v, 4, out);
}

float funguns_hold_scale(int s)
{
	if (s <= 0) return K_SIX;
	if (s > 10) return K_HOLD_MAX;
	return (float)s * K_THREE + K_THREE;
}

float funguns_melee_factor(int s)
{
	if (s <= 0) return K_ONE;
	if (s > 10) return K_TEN;
	return (float)s;
}

void funguns_release_impulse(FunGunsVec d, int slider, FunGunsVec* o)
{
	float t = (float)slider * K_TEN;
	o->x = d.x * t;
	o->y = d.y * t;
	o->z = t * d.z + K_TWO;
}

int funguns_release_activate(int type) { return type != 3; }

void funguns_melee_impulse_a(FunGunsVec d, int slider, FunGunsVec* o, int* act)
{
	float f = funguns_melee_factor(slider);
	float xy = f * K_FIVE + K_EIGHT;
	o->x = xy * d.x;
	o->y = xy * d.y;
	o->z = f * K_ONE_HALF + K_FOUR;
	*act = 1;
}

void funguns_melee_impulse_b(FunGunsVec d, int slider, FunGunsVec* o, int* act)
{
	float f = funguns_melee_factor(slider);
	float xy = f * K_FOUR + K_SIX;
	o->x = xy * d.x;
	o->y = xy * d.y;
	o->z = f + K_TWO;
	*act = 0;
}

float funguns_acquire_cap(void) { return K_ACQUIRE_CAP; }

float funguns_hold_distance(float dist, uint32_t b, int type)
{
	float lo = kDistMin[type == 2];
	float step = ((b & BTN_DIST_UP) == BTN_DIST_UP ? K_DIST_STEP : 0.0f) -
		     ((b & BTN_DIST_DOWN) == BTN_DIST_DOWN ? K_DIST_STEP : 0.0f);
	float d = dist + step;
	float m = d < K_ACQUIRE_CAP ? d : K_ACQUIRE_CAP; /* vminss */
	return d < lo ? lo : m;                           /* vblendvps on d < lo */
}

int funguns_model_for_choice(int c, uint64_t* model)
{
	if (c <= 0 || c > 9) return 0;
	*model = kModels[c];
	return 1;
}

int funguns_model_loaded(uint64_t m) { return ent2(H_MODEL_LOADED, m, 0, 2); }
void funguns_model_release(uint64_t m) { (void)ent2(H_MODEL_RELEASE, m, 0, 2); }

int funguns_model_stream(int c)
{
	uint64_t m;
	if (!funguns_model_for_choice(c, &m)) return 0;
	if (!ent2(H_MODEL_VALID, m, 0, 2)) return 0;   /* 0x3a112 */
	if (!ent2(H_MODEL_IS_PED, m, 0, 2)) return 0;  /* 0x3a127 */
	uint64_t a[2] = {m, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_REQUEST_MODEL, a, 2, out);         /* 0x3a14d */
	return 1;
}

int funguns_spawn_done(FxEntity e) { return ent2(H_SPAWN_DONE, e.slot[0], e.slot[1] & 0xffffffffu, 2); }

void funguns_kill_call(FxEntity t, FxEntity o)
{
	uint64_t a[7] = {t.slot[0], t.slot[1], 0, o.slot[0], o.slot[1], 0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_KILL_CALL, a, 7, out);
}

int funguns_damaged_by(FxEntity t, FxEntity o)
{
	uint64_t a[6] = {t.slot[0], t.slot[1], o.slot[0], o.slot[1], 0, 0}, out[4] = {0, 0, 0, 0};
	fx_native(H_DAMAGED_BY, a, 6, out);
	return (int)(out[0] & 1u);
}

FxEntity funguns_last_attacker(FxEntity p)
{
	uint64_t a[2] = {p.slot[0], p.slot[1]}, out[4] = {0, 0, 0, 0};
	FxEntity r;
	fx_native(H_LAST_ATTACKER, a, 2, out);
	r.slot[0] = out[0];
	r.slot[1] = out[1];
	return r;
}

void funguns_target_mark(FxEntity t)
{
	uint64_t a[2] = {t.slot[0], t.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(H_TARGET_MARK, a, 2, out);
}

const char* funguns_blocker(int row) { return row >= 0 && row < 13 ? kBlockers[row] : ""; }
int funguns_row_count(void) { return 13; }
