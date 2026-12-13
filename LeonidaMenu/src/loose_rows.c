/* The twelve loose v0.6 rows, game side. See loose_rows.h for the row list and loose_rows.py-style pins in
 * tests/test_loose_rows.py. Transcribed from leonida06-menu.elf; the dispatcher is menu 0x5b9cf / 0x5c160
 * (edi = game address - 0x400000, rsi = args, edx = slots, rcx = out), runtime handler = edi + 0x400000.
 * Nothing in here is wired into a tick or a table. Rows that lack a building block stay inert (lr_row_info). */
#include "loose_rows.h"
#include "weapon_inventory2.h"

static const LrRowInfo kRows[LR_ROW_COUNT] = {
	{LR_SUPERMAN, LR_PARTIAL, "Abilities", "Superman (R1 up, L1 down, L3 fast)",
	 "v0.6 flies Superman through the Jetpack block (0x3feb3 gate, placement 0x6f69ae0 at 0x414b4, pose words "
	 "0x1823a4..ac via 0x9a193); self_air_jetpack_tick is gated on g_selfJetpack only, the pose id word 0x1823ac "
	 "has no producer here, and 0x6f753e0/0x6f76c60 are the No-clip wrappers (0x5e809/0x69ff0), not Superman's"},
	{LR_FASTSWIM, LR_BUILT, "Abilities", "Fast swim",
	 "delta in self_swim.c: it sends place slots 5..7 = 1, the ELF sends {1,0,0,0} (vmovss, not a broadcast)"},
	{LR_GHOSTRIDER, LR_PARTIAL, "Abilities", "Ghost rider",
	 "colour tint 0x9b9ca, the vehicle validity check 0x165cc8 (plain fn 0x422430) and the tick wiring are not built"},
	{LR_HULK, LR_BUILT, "Abilities", "Hulk: god, jump, punch",
	 "Super punch / Explosive punch consumers (0x3a439/0x3b4bb, kWeaponFunGuns) are not ported, so the punch half is inert"},
	{LR_STANCE, LR_INERT, "Body, look, sound", "Stance",
	 "0x411500 / 0x2b2b600 are fragments in shapes.json (callable ABI unproven); built behind -DLR_CROUCH_CALLABLE, "
	 "no byte write primitive (32-bit read-modify-write at +0x488 stands in for the byte at +0x48a)"},
	{LR_PINBALL, LR_PARTIAL, "kFunInsanity", "Pinball mode",
	 "hit source (0x13831f, FUN_0016af25 position, 0x1689ee queries) and the ped-object check 0x69adc are not ported"},
	{LR_BLOOD, LR_PARTIAL, "kFunInsanity", "Blood & gore",
	 "the four fields are built; the owned-decal roster (0x155dd0, 0x6cac7/0x6cb0b) and decal producer 0x34b00..0x34c00 are not"},
	{LR_UFO, LR_INERT, "kFunAlien", "Fly UFO",
	 "spawn and flight state machine 0x5900..0x6abc (heli/prop creation, 14-slot 0x6f63bb0, words 0x1465d4..0x146638) is not ported"},
	{LR_HUD, LR_PARTIAL, "kWeaponMenu", "Crosshair style",
	 "widget lookup 0x9f081 (-> 0x68501 + plain fn 0x1ed7be0 over table 0xef550) is not ported; the caller must supply it"},
	{LR_JASON, LR_INERT, "Jason", "Load this slot on Jason",
	 "slot-load state machine of word 0x139630 (0x1a21, 0x2aa31, 0x2ac3e, 0x99f76, 0x129b92.c, 0x1ab7a9.c case 0x33) "
	 "and target-ped selection are not ported; only the request mapping is built"},
	{LR_LUCIA, LR_INERT, "Lucia", "Load this slot on Lucia",
	 "same state machine as Jason (request 12/2 on word 0x139630); only the request mapping is built"},
	{LR_CONSOLE, LR_PARTIAL, "ViceOnline Menu", "Use console name",
	 "viceonline_menu.c case 4 and the VO nickname consumer (existing files) must call lr_console_command4 / "
	 "lr_console_probe and use lr_console_name_effective"},
};

const LrRowInfo *lr_row_info(LrRow row)
{
	return (unsigned)row < LR_ROW_COUNT ? &kRows[row] : 0;
}

/* sites are the .text address of the dispatcher call (or of the helper that wraps it) */
const LrCall lr_calls[] = {
	{LR_SUPERMAN, 5, 0x9a234, 0x6f63630u}, /* IS_ENTITY_PLAYING_ANIM {ped, 0x7acdb4fa, [0x1823ac], 1} */
	{LR_SUPERMAN, 3, 0x9a297, 0x6eeeb50u}, /* GET_VEHICLE_PED_IS_IN via 0x9a0df {ped, 0, 0} */
	{LR_SUPERMAN, 4, 0x9a2b1, 0x711db30u}, /* {ped, 0, 0} via 0x9a0df, when no vehicle */
	{LR_SUPERMAN, 8, 0x414b4, 0x6f69ae0u}, /* flight placement {ped, xy, z, 1, 0, 0, 0} */
	{LR_SUPERMAN, 3, 0x4154f, 0x6f5fa60u}, /* SET_ENTITY_HEADING {ped, heading} */
	{LR_FASTSWIM, 2, 0x404d3, 0x70393b0u}, /* IS_PED_SWIMMING via 0x9a0df */
	{LR_FASTSWIM, 3, 0x4051f, 0x6f64340u},
	{LR_FASTSWIM, 3, 0x405c7, 0x6f5d2e0u},
	{LR_FASTSWIM, 8, 0x406b9, 0x6f69ae0u},
	{LR_GHOSTRIDER, 3, 0x9b88d, 0x6f69dd0u},
	{LR_GHOSTRIDER, 14, 0x9b8e7, 0x6f50510u},
	{LR_GHOSTRIDER, 2, 0x9b97f, 0x6f4e940u},
	{LR_GHOSTRIDER, 2, 0x9dfc5, 0x6f5df30u},
	{LR_GHOSTRIDER, 4, 0x9e044, 0x6f5ea90u},
	{LR_PINBALL, 9, 0x6ea60, 0x6f54b00u},
	{LR_PINBALL, 4, 0x6eab9, 0x6f5ea90u},
	{LR_PINBALL, 3, 0x6eade, 0x6f65820u},
	{LR_PINBALL, 3, 0x6eb0b, 0x703b800u},
	{LR_BLOOD, 2, 0x34bb7, 0x7043c40u},
	{LR_BLOOD, 4, 0x34bca, 0x7055e90u},
	{LR_UFO, 2, 0x597a, 0x70d1e10u},
	{LR_UFO, 3, 0x5a20, 0x6eeeb50u},
	{LR_UFO, 14, 0x5f13, 0x6f63bb0u},
	{LR_HUD, 5, 0x5c1ca, 0x717d7e0u},
};
const unsigned lr_call_count = sizeof lr_calls / sizeof lr_calls[0];

static int ptr_ok(uint64_t p) { return (p & 7u) == 0 && p >= 0x10000u && p < 0x800000000000ull; }
static uint32_t f2u(float f) { uint32_t u; __builtin_memcpy(&u, &f, 4); return u; }
static float u2f(uint32_t u) { float f; __builtin_memcpy(&f, &u, 4); return f; }
static int ctx_ready(void) { return fx_call(LR_F_CONTEXT_GATE, 0, 0) != 0; }

/* ---------------- Superman / No-clip wrappers ---------------- */
void lr_superman_place_args(FxEntity ped, float x, float y, float z, float heading, uint64_t a[8])
{
	/* 0x5e809: movss x,y -> +0x10/+0x14, z -> +0x18 (+0x1c = 0), heading -> +0x20; slots 5..7 stay 0 */
	a[0] = ped.slot[0]; a[1] = ped.slot[1]; a[2] = fx_xy(x, y); a[3] = fx_float(z);
	a[4] = fx_float(heading); a[5] = a[6] = a[7] = 0;
}
void lr_collision_args(FxEntity e, int toggle, uint64_t a[4])
{
	/* 0x69ff0 wrapper, call 0x6accc passes ecx = (toggle == 0), r8 = 0, r9d = 4 slots */
	a[0] = e.slot[0]; a[1] = e.slot[1]; a[2] = toggle == 0; a[3] = 0;
}
int lr_flight_gate(int superman, int jetpack, int on_foot)
{
	/* 0x3feb3..0x3fecc */
	return (superman != 0 || jetpack != 0) && on_foot != 0;
}
void lr_superman_anim_check_args(FxEntity ped, uint32_t anim, uint64_t a[5])
{
	/* 0x9a20d..0x9a225: {ped, 0x7acdb4fa, [0x1823ac], 1} */
	a[0] = ped.slot[0]; a[1] = ped.slot[1]; a[2] = LR_K_SUPERMAN_DICT; a[3] = anim; a[4] = 1;
}

/* ---------------- Fast swim ---------------- */
void lr_place_args(FxEntity ped, float x, float y, float z, uint64_t a[8])
{
	/* 0x40668..0x4069e: vmovss 0xd38b4 into a ymm store: slot 4 = 1, slots 5..7 = 0 */
	a[0] = ped.slot[0]; a[1] = ped.slot[1]; a[2] = fx_xy(x, y); a[3] = fx_float(z);
	a[4] = LR_K_PLACE_FLAGS; a[5] = a[6] = a[7] = 0;
}
int lr_fastswim_plan(int32_t level, const float v[3], const float pos[3], LrSwimPlan *p)
{
	if (level < 1 || level > 3) return 0;
	float mag = __builtin_sqrtf(__builtin_fmaf(v[2], v[2], __builtin_fmaf(v[0], v[0], v[1] * v[1]))); /* 0x40536..0x40558 */
	if (LR_K_SWIM_MIN_SPEED > mag) return 0;
	float s = LR_K_SWIM_STEP * (float)level;
	float t = (LR_K_SWIM_CAP < mag * s) ? LR_K_SWIM_CAP / mag : s; /* vcmpltss + vblendvps at 0x405a1..0x405ae */
	p->end[0] = __builtin_fmaf(t * v[0], LR_K_SWIM_REACH, pos[0]);
	p->end[1] = __builtin_fmaf(t * v[1], LR_K_SWIM_REACH, pos[1]);
	p->end[2] = __builtin_fmaf(t, v[2], pos[2]);
	p->target[0] = __builtin_fmaf(t, v[0], pos[0]);
	p->target[1] = __builtin_fmaf(t, v[1], pos[1]);
	p->target[2] = p->end[2];
	return 1;
}
void lr_fastswim_tick(int32_t level)
{
	FxEntity ped;
	if (level < 1 || level > 3 || !fx_player(&ped)) return;
	uint64_t a2[2] = {ped.slot[0], ped.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(LR_H_IS_SWIMMING, a2, 2, out);
	if (!(out[0] & 1u)) return;
	uint64_t a3[3] = {ped.slot[0], ped.slot[1], 0};
	fx_native(LR_H_SPEED_VECTOR, a3, 3, out);
	FxVec3 v = fx_vec3(out);
	float vv[3] = {v.x, v.y, v.z};
	a3[2] = 1;
	fx_native(LR_H_GET_COORDS, a3, 3, out);
	FxVec3 p = fx_vec3(out);
	float pp[3] = {p.x, p.y, p.z};
	LrSwimPlan plan;
	if (!lr_fastswim_plan(level, vv, pp, &plan)) return;
	if (fx_ray(pp[0], pp[1], pp[2], plan.end[0], plan.end[1], plan.end[2], ped.slot, LR_K_SWIM_RAY_FLAGS, 0)) return;
	uint64_t a[8];
	lr_place_args(ped, plan.target[0], plan.target[1], plan.target[2], a);
	fx_native(LR_H_PLACE, a, 8, out);
}

/* ---------------- looped particle groups (Ghost rider) ---------------- */
void lr_fx_stop(int32_t *handle)
{
	int64_t h = *handle;
	if (h > 0) { uint64_t a[2] = {(uint64_t)h, 0}, out[4]; fx_native(LR_H_FX_STOP, a, 2, out); } /* 0x9b96c..0x9b97f */
	*handle = 0;
}
static int fx_alive(int32_t h)
{
	uint64_t a[2] = {(uint64_t)(int64_t)h, 0}, out[4] = {0, 0, 0, 0}; /* 0x5d01a: {arg, 0}, low bit of the result */
	fx_native(LR_H_FX_ALIVE, a, 2, out);
	return (int)(out[0] & 1u);
}
int lr_fx_group_acquire(LrFxGroup *g, uint64_t key, uint32_t tick)
{
	/* tick = menu tick + group index (0x9de7f). Returns 1 when a (re)spawn is due. */
	if (key != 0 && key == g->key) {
		if (tick % LR_K_GROUP_PERIOD != 0) return 0;
		int alive = 0;
		for (unsigned i = 0; i < LR_K_GROUP_HANDLES; ++i) if (g->h[i] > 0) alive |= fx_alive(g->h[i]);
		if (alive) return 0;
	}
	for (unsigned i = 0; i < LR_K_GROUP_HANDLES; ++i) if (g->h[i] > 0 && !ctx_ready()) return 0;
	for (unsigned i = 0; i < LR_K_GROUP_HANDLES; ++i) lr_fx_stop(&g->h[i]);
	g->key = key;
	return key != 0;
}
void lr_fx_start_args(uint32_t effect, FxEntity e, int64_t bone, float scale, uint64_t a[14])
{
	/* 0x9b7ef..0x9b8b9: slot0 effect hash, 1..2 entity, 3 bone index (-1 = none), 4..7 and 9..13 zero, 8 scale */
	for (int i = 0; i < 14; ++i) a[i] = 0;
	a[0] = effect; a[1] = e.slot[0]; a[2] = e.slot[1]; a[3] = (uint64_t)bone; a[8] = fx_float(scale);
}
static int fx_assets(uint32_t bank)
{
	uint64_t a[2] = {bank, 0}, out[4] = {0, 0, 0, 0}; /* 0x9b991 */
	fx_native(LR_H_ASSET_READY, a, 2, out);
	int ready = (int)(out[0] & 1u);
	fx_native(ready ? LR_H_ASSET_SELECT : LR_H_ASSET_REQUEST, a, 2, 0);
	return ready;
}
int32_t lr_fx_start(int looped, uint32_t effect, FxEntity e, uint32_t bone_hash, float scale)
{
	/* 0x9b7db. The colour tint call 0x9b9ca is not built (it returns early when word 0x184274 is 0). */
	if (!ctx_ready()) return 0;
	int64_t bone = -1;
	uint64_t out[4] = {0, 0, 0, 0};
	if (bone_hash) {
		uint64_t b[3] = {e.slot[0], e.slot[1], bone_hash};
		fx_native(LR_H_BONE_INDEX, b, 3, out);
		bone = (int32_t)out[0];
	}
	if (!fx_assets(LR_K_FX_BANK)) return 0;
	uint64_t a[14];
	lr_fx_start_args(effect, e, bone, scale, a);
	out[0] = 0;
	fx_native(looped ? LR_H_FX_START : LR_H_FX_START_NOVEH, a, 14, out);
	return looped ? (int32_t)out[0] : 0;
}

/* ---------------- fireproof swap (Ghost rider body, 0x9df37) ---------------- */
void lr_fireproof(LrProof *st, const uint64_t h[2], int on)
{
	uint64_t q[2], out[4] = {0, 0, 0, 0}, s[4];
	if (on != 0 && st->active == 0) {
		q[0] = h[0]; q[1] = h[1];
		fx_native(LR_H_PROOF_GET, q, 2, out);
		st->bit = (int32_t)(out[0] & 2u);
		st->h[0] = h[0]; st->h[1] = h[1]; st->active = 1;
		s[0] = h[0]; s[1] = h[1]; s[2] = (out[0] | 2u) & 0xffu; s[3] = 0;
		fx_native(LR_H_PROOF_SET, s, 4, out);
	} else if (on == 0 && st->active != 0) {
		st->active = 0;
		if (!fx_entity_from_handle(st->h)) return;
		q[0] = st->h[0]; q[1] = st->h[1];
		fx_native(LR_H_PROOF_GET, q, 2, out);
		s[0] = st->h[0]; s[1] = st->h[1];
		s[2] = (uint64_t)(int64_t)st->bit | (uint64_t)((uint32_t)out[0] & 0xfdu); s[3] = 0;
		fx_native(LR_H_PROOF_SET, s, 4, out);
	}
}

void lr_ghost_tick(LrGhost *st, FxEntity ped, FxEntity veh, int ghost, int body_choice, int wheel_choice,
                   int scale_word, uint32_t colour_word, uint32_t tick)
{
	static const uint32_t kPedBones[3] = {0x34c53e77u, 0xb35aba83u, 0xa49bbd43u}; /* rodata 0xfbd20 */
	static const uint32_t kWheelBones[4] = {0xc5632281u, 0x07f7a965u, 0x6512e1d6u, 0x638be088u}; /* rodata 0xd44c0 */
	uint64_t state = ((uint64_t)colour_word << 56) ^ ((uint64_t)(uint32_t)scale_word << 48); /* 0x992d7..0x992ee */
	float scale = (float)scale_word * LR_K_FX_SCALE_MUL;
	uintptr_t pobj = fx_valid(ped) ? fx_entity_from_handle(ped.slot) : 0;
	uintptr_t vobj = fx_valid(veh) ? fx_entity_from_handle(veh.slot) : 0;
	/* 0x996a6..0x996fd: the fireproof swap follows the ped; it is dropped when the owner changed */
	if (st->proof.active && fx_entity_from_handle(st->proof.h) != pobj) lr_fireproof(&st->proof, st->proof.h, 0);
	if (pobj) lr_fireproof(&st->proof, ped.slot, (body_choice == 1 || body_choice == 7) ? 1 : ghost != 0);
	/* group 1 (0x99378..0x993d1): the ped's three bones, key = state ^ ped object while Ghost rider is on */
	uint64_t key1 = (pobj && ghost) ? (state ^ pobj) : 0;
	if (lr_fx_group_acquire(&st->ped, key1, tick + 1))
		for (unsigned i = 0; i < 3; ++i) st->ped.h[i] = lr_fx_start(1, LR_K_FX_FIRE, ped, kPedBones[i], scale);
	/* group 2 (0x993dc..0x995b0): the vehicle's four wheel bones; effect index 1 while Ghost rider is on */
	int idx = ghost ? 1 : wheel_choice;
	uint64_t key2 = (idx != 0 && vobj) ? (((uint64_t)(uint32_t)idx << 40) ^ vobj ^ state) : 0;
	if (lr_fx_group_acquire(&st->wheels, key2, tick + 2) && idx > 0 && idx < 16)
		for (unsigned i = 0; i < 4; ++i)
			st->wheels.h[i] = lr_fx_start(1, lr_fx_loop[idx], veh, kWheelBones[i], scale);
}
const uint32_t lr_fx_loop[16] = { /* rodata 0x101fdc */
	0, 0x64c8155au, 0xa6d6f37du, 0x0d2b8d34u, 0x7fef5e0du, 0x50d6a685u, 0x00b7c342u, 0x5e2416bau,
	0x343de174u, 0x227cfee9u, 0xfe210761u, 0x209703cau, 0xc4ae8addu, 0x02873fc5u, 0xcd96c2dfu, 0x4aafed8fu};

/* ---------------- Hulk ---------------- */
void lr_hulk_tick(LrHulk *st, int hulk, int32_t *const flag[LR_HULK_FLAGS])
{
	uint32_t want = hulk ? 0x1fu : 0u; /* 0x99702..0x99713 */
	uint32_t changed = st->shadow ^ want;
	for (unsigned i = 0; i < LR_HULK_FLAGS; ++i) {
		uint32_t bit = 1u << i;
		if ((st->owned & bit) && *flag[i] == 0) st->owned &= ~bit; /* the user switched it off himself */
		if (!(changed & bit)) continue;
		if (want & bit) {
			if (*flag[i] == 0) { *flag[i] = 1; st->owned |= bit; }
		} else if (st->owned & bit) {
			*flag[i] = 0; st->owned &= ~bit;
		}
	}
	st->shadow = want;
}

/* ---------------- Stance (Crouch) ---------------- */
int lr_crouch_set(const uint64_t handle[2], int on)
{
#ifndef LR_CROUCH_CALLABLE
	(void)handle; (void)on;
	return LR_BLOCKED;
#else
	uintptr_t ped = fx_entity_from_handle(handle); /* 0x9c20a */
	uint64_t arg = ped ? fx_read32(ped + LR_K_PED_MODEL_FIELD) : 0;
	uint64_t ctrl = ped ? fx_call(LR_F_CROUCH_RESOLVE, &arg, 1) : 0; /* 0x9c21a */
	if (!ptr_ok(ctrl)) return 0;
	if (on != 0 && fx_read32(ctrl + LR_K_CROUCH_CTRL_MODE) != 0) return 0; /* 0x9c249..0x9c251 */
	/* 0x8ce49 */
	uint32_t id = fx_read32(ctrl + LR_K_CROUCH_CTRL_ID);
	uint64_t p = fx_read64(ctrl + LR_K_CROUCH_CTRL_PTR);
	if (id == 0 || !ptr_ok(p)) return 0;
	int change = (uint32_t)(on != 0) != fx_read32(ctrl + LR_K_CROUCH_CTRL_MODE);
	if (change) {
		uint64_t obj = fx_read64(ctrl + LR_K_CROUCH_CTRL_OBJ);
		if (ptr_ok(obj)) {
			uintptr_t w = (uintptr_t)obj + (LR_K_CROUCH_OBJ_FLAG & ~3u);
			fx_write32(w, (fx_read32(w) & ~(0xffu << 8 * (LR_K_CROUCH_OBJ_FLAG & 3u))) | (1u << 8 * (LR_K_CROUCH_OBJ_FLAG & 3u)));
			id = fx_read32(ctrl + LR_K_CROUCH_CTRL_ID);
		}
	}
	volatile uint8_t mode = (uint8_t)(on != 0);
	uint64_t a[3] = {id, p, (uint64_t)(uintptr_t)&mode};
	fx_call(LR_F_CROUCH_SET, a, 3); /* 0x8cecd */
	if (change) fx_write32(ctrl + LR_K_CROUCH_CTRL_TIMER, 0);
	return 1;
#endif
}

/* ---------------- Pinball ---------------- */
void lr_explosion_args(const uint64_t owner[2], const float pos[3], uint64_t a[9])
{
	/* 0x6ea15..0x6ea51: owner, xy, z, then rodata 0xd3bc0 {0, 1.0f, 1, 0} and 0.4f */
	a[0] = owner[0]; a[1] = owner[1]; a[2] = fx_xy(pos[0], pos[1]); a[3] = fx_float(pos[2]);
	a[4] = LR_K_EXPLOSION_TYPE; a[5] = LR_K_EXPLOSION_DAMAGE; a[6] = LR_K_EXPLOSION_AUDIBLE;
	a[7] = LR_K_EXPLOSION_INVISIBLE; a[8] = LR_K_EXPLOSION_SHAKE;
}
void lr_swap_apply(const LrSwap *s, int on)
{
	uint64_t out[4] = {0, 0, 0, 0}, a[4];
	a[0] = s->h[0]; a[1] = s->h[1]; a[2] = on ? LR_K_PROOF_ON_VALUE : (uint64_t)(uint32_t)s->proof; a[3] = 0;
	fx_native(LR_H_PROOF_SET, a, 4, out); /* 0x6eab9 */
	a[2] = on ? 0u : (uint64_t)(int64_t)(int32_t)s->can_dmg;
	fx_native(LR_H_CAN_BE_DAMAGED, a, 3, out); /* 0x6eade */
	if (s->pin_flag) {
		a[2] = (on == 0 && s->veh_flag == 0); /* 0x6eaee: (on | flag) == 0 */
		fx_native(LR_H_PIN_FLAG, a, 3, out); /* 0x6eb0b */
	}
}
void lr_swap_begin(LrSwap *s, const uint64_t handle[2], const float pos[3], int forcefield, int pinball,
                   uint32_t tick, int have_ped, int veh_flag)
{
	/* 0x16e954 */
	uint64_t q[2] = {handle[0], handle[1]}, out[4] = {0, 0, 0, 0};
	if (have_ped && !s->active) {
		s->h[0] = handle[0]; s->h[1] = handle[1];
		s->active = 1;
		s->pin_flag = forcefield == 0 ? pinball == 0 : 0;
		fx_native(LR_H_PROOF_GET, q, 2, out);
		s->proof = (int32_t)out[0];
		fx_native(LR_H_PROOF_GET2, q, 2, out);
		s->can_dmg = (int32_t)(out[0] & 1u);
		s->veh_flag = veh_flag;
	}
	s->until = tick + 0x2d;
	lr_swap_apply(s, 1);
	uint64_t a[9];
	lr_explosion_args(handle, pos, a);
	fx_native(LR_H_EXPLOSION, a, 9, out);
}
void lr_swap_tick(LrSwap *s, const uint64_t player[2], uint32_t tick)
{
	/* 0x39f08..0x39f6c */
	if (!s->active) return;
	if ((int32_t)(tick - s->until) < 0 && player[0] == s->h[0] && player[1] == s->h[1]) {
		if (tick % 10u == 0) lr_swap_apply(s, 1);
		return;
	}
	if (fx_entity_from_handle(s->h)) lr_swap_apply(s, 0);
	s->active = 0;
}

/* ---------------- Blood & gore ---------------- */
void lr_blood_tick(LrBlood *st, int32_t choice)
{
	uint32_t c = (choice >= 0 && choice <= 2) ? (uint32_t)choice : 0; /* 0x34927..0x3493b */
	if (c != (uint32_t)st->applied) {
		if (st->applied != 0) { /* 0x34951..0x34986: put the four saved fields back */
			fx_write32(LR_BLOOD_ADDR_F1, st->f1);
			fx_write32(LR_BLOOD_ADDR_F2, st->f2);
			fx_write16(LR_BLOOD_ADDR_B1, (uint16_t)(st->b1 | (uint16_t)st->b2 << 8));
		}
		st->applied = (int32_t)c;
	}
	if (c == 0) return;
	float target = c == 1 ? LR_K_BLOOD_NONE : LR_K_BLOOD_EXTRA;
	uint32_t f1 = fx_read32(LR_BLOOD_ADDR_F1), f2 = fx_read32(LR_BLOOD_ADDR_F2), bb = fx_read32(LR_BLOOD_ADDR_B1);
	uint8_t b1 = (uint8_t)bb, b2 = (uint8_t)(bb >> 8), want = c == 1;
	if (u2f(f1) == target && u2f(f2) == target && b1 == want && b2 == b1) return; /* 0x349e0..0x34a25 */
	st->f1 = f1; st->f2 = f2; st->b1 = b1; st->b2 = b2; /* 0x34a27..0x34a5a: remember what the game had */
	fx_write32(LR_BLOOD_ADDR_F1, f2u(target));
	fx_write32(LR_BLOOD_ADDR_F2, f2u(target));
	fx_write16(LR_BLOOD_ADDR_B1, (uint16_t)(want | want << 8));
}

/* ---------------- Fly UFO ---------------- */
void lr_ufo_detach_args(const uint64_t h[2], uint64_t a[4])
{
	/* 0x6486e via 0x64a6c: {handle, 1, 1}, 4 slots (rcx = r8 = 1) */
	a[0] = h[0]; a[1] = h[1]; a[2] = 1; a[3] = 1;
}
void lr_ufo_forget(uint64_t tab[LR_K_UFO_TABLE][2], const uint64_t h[2])
{
	/* 0x64b04: zero the entry whose 16-byte handle matches; stops at the first empty entry */
	for (unsigned i = 0; i < LR_K_UFO_TABLE && (h[0] | h[1]); ++i)
		if (tab[i][0] == h[0] && tab[i][1] == h[1]) tab[i][0] = tab[i][1] = 0;
}

/* ---------------- Crosshair style / HUD ---------------- */
const uint32_t lr_hud_hash[11] = { /* rodata 0x1024e0: Game, None, Dot, Simple, Pistol, Auto, Shotgun, Sniper, Rocket, Grenade, Centre dot */
	0x00000000u, 0x1d632ba1u, 0x113fffbeu, 0xaa2b639bu, 0x797ef586u, 0xb56e9e7au,
	0xb4868845u, 0x94638209u, 0xbc47d58au, 0x1937ef50u, 0x9a6411e7u};
void lr_hud_id_args(FxEntity ped, int32_t *out, uint64_t a[5])
{
	a[0] = ped.slot[0]; a[1] = ped.slot[1]; a[2] = (uint64_t)(uintptr_t)out; a[3] = a[4] = 0; /* 0x5c18a */
}
int lr_hud_step(struct WiHud *h, int32_t choice, uint32_t tick, int have_ped, uint32_t weapon_id, LrHudLookup lookup)
{
	uint32_t idx = (choice > 0 && choice <= 10) ? (uint32_t)choice : 0; /* 0x20bdb..0x20bf8 */
	uint32_t value = lr_hud_hash[idx];
	if (tick % LR_K_HUD_PERIOD != 0 && value == h->value) return 0; /* 0x20c14..0x20c21 */
	uint32_t id = (have_ped && idx) ? weapon_id : 0; /* 0x20c2a..0x20c4a */
	int did = 0;
	if (h->widget) {
		if (id == h->id && value == h->value) return 0; /* 0x20c58..0x20c64 */
		wi_hud_restore(h, lookup(h->id)); /* 0x20c6a..0x20cac */
		did = 1;
	}
	if (idx) {
		uint32_t *w = lookup(id); /* 0x20cbb */
		if (w) did = wi_hud_claim(h, w, id, value); /* 0x20cc5..0x20d08 */
	}
	return did;
}

/* ---------------- Jason / Lucia ---------------- */
uint32_t lr_pm_slot_request(int arg, uint32_t model_hash)
{
	uint32_t want;
	if (arg == (int)LR_K_PM_ARG_JASON) want = LR_K_PM_HASH_JASON;
	else if (arg == (int)LR_K_PM_ARG_LUCIA) want = LR_K_PM_HASH_LUCIA;
	else return 0;
	return (model_hash != 0 && model_hash == want) ? LR_K_PM_REQ_LOADED : LR_K_PM_REQ_OTHER; /* 0xac907, 0xab93a */
}

/* ---------------- ViceOnline: use console name ---------------- */
void lr_console_command4(LrConsole *c, uint32_t tick)
{
	c->typed[0] = 0; c->console[0] = 0; /* 0x13de92 */
	c->last_probe = tick - LR_K_CONSOLE_PERIOD;
	c->last_aux = 0;
}
int lr_console_gate_due(const LrConsole *c, uint32_t tick)
{
	return c->console[0] == 0 && c->typed[0] == 0 && tick - c->last_probe >= LR_K_CONSOLE_PERIOD; /* 0x8ac1d..0x8ac34 */
}
int lr_console_sanitize(char *dst, const char *src, int cap)
{
	/* 0x84203: skip leading spaces, keep printable ASCII (not " & < > \ ~) and valid UTF-8, trim trailing spaces */
	const unsigned char *s = (const unsigned char *)src;
	int n = 0;
	while (*s == ' ') ++s;
	while (*s && n < cap - 1) {
		unsigned c = *s, len = 1;
		if (c >= 0x80) len = (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 0;
		int ok = len != 0;
		for (unsigned i = 1; ok && i < len; ++i) ok = (s[i] & 0xc0) == 0x80;
		if (len == 1) ok = c >= 0x20 && c < 0x7f && c != '"' && c != '&' && c != '<' && c != '>' && c != '\\' && c != '~';
		if (ok && n + (int)len < cap) { for (unsigned i = 0; i < len; ++i) dst[n + (int)i] = (char)s[i]; n += (int)len; }
		s += len > 1 && ok ? len : 1;
	}
	while (n > 0 && dst[n - 1] == ' ') --n;
	dst[n] = 0;
	return n;
}
int lr_console_name_accept(const char *sanitized)
{
	return sanitized[0] != 0 && sanitized[0] != '*'; /* 0x8acf0..0x8acfd */
}
int lr_console_probe(LrConsole *c, uint32_t tick, uintptr_t ped_obj)
{
	if (!ped_obj || !lr_console_gate_due(c, tick)) return 0;
	c->last_probe = tick; /* 0x8ac3a */
	uint32_t flags = fx_read32(LR_CONSOLE_FLAGS);
	uint8_t login = (uint8_t)fx_read32(LR_CONSOLE_LOGIN);
	uint8_t slot = (uint8_t)fx_read32(LR_CONSOLE_SLOTS + (uintptr_t)(flags & 3u) * 0x128u);
	uint64_t arg = fx_read32(ped_obj + LR_K_PED_MODEL_FIELD);
	uint64_t obj = fx_call(LR_F_USER_OBJECT, &arg, 1); /* 0x8ac7a */
	if ((uint8_t)flags & 0xfcu) return 0;
	if (login != 1 || !(slot & 2u) || !ptr_ok(obj)) return 0;
	char raw[0x2a], clean[LR_K_CONSOLE_NAME_MAX];
	unsigned i = 0;
	for (; i < 0x29; ++i) { raw[i] = (char)(fx_read32(obj + LR_K_USER_NAME + i) & 0xffu); if (!raw[i]) break; }
	if (i == 0x29) return 0; /* 0x8accd: no terminator inside 0x29 bytes */
	lr_console_sanitize(clean, raw, LR_K_CONSOLE_NAME_MAX);
	if (!lr_console_name_accept(clean)) return 0;
	for (i = 0; i < LR_K_CONSOLE_NAME_MAX; ++i) { c->console[i] = clean[i]; if (!clean[i]) break; }
	return 1;
}
const char *lr_console_name_effective(const LrConsole *c)
{
	if (c->typed[0]) return c->typed;
	if (c->console[0]) return c->console;
	return "Player";
}
