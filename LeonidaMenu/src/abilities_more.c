/* Abilities rows left open by loose_rows.c. See abilities_more.h. Transcribed from leonida06-menu.elf; the .text
 * offsets in the comments are menu-ELF addresses (Ghidra = +0x100000). Nothing here is wired into a tick or table. */
#include "abilities_more.h"
#include "weapon_funguns.h"

static int ptr_ok(uint64_t p) { return (p & 7u) == 0 && p >= 0x10000u && p < 0x800000000000ull; }
static uintptr_t gptr(uintptr_t a) { uint64_t v = fx_read64(a); return ptr_ok(v) ? (uintptr_t)v : 0; }
static int is_zero(FxEntity e) { return !(e.slot[0] | e.slot[1]); }
static uintptr_t obj_of(FxEntity e) { return is_zero(e) ? 0 : fx_entity_from_handle(e.slot); } /* FUN_0015bae8 */

/* ======================================================================== Ghost rider */
const uint8_t am_tint_table[5][3] = { /* rodata 0x10224c: 1..5 */
	{255, 25, 25}, {25, 255, 50}, {25, 80, 255}, {180, 25, 255}, {255, 190, 25}};

/* FUN_0019bb39 (.text 0x9bb39): three phases of a 180-step triangle, 60 apart, scaled to 0..255 */
static void rainbow(uint32_t t, uint32_t out[3])
{
	uint32_t a = 0xb4u - t;
	for (int i = 0; i < 3; ++i) {
		uint32_t q = t / 180u, r = t % 180u;
		uint32_t v = q * 180u + a;
		if (r < 90u) v = r;
		out[i] = (uint16_t)(v * 255u) / 90u; /* divw: only the low 16 bits of eax * 0xff */
		t += 60u;
		a -= 60u;
	}
}

int am_tint_rgb(int word, uint32_t tick, int double_rate, uint32_t rgb[3])
{
	if (word <= 0) return 0;
	if (word == AM_TINT_WORD_RAINBOW) { rainbow(tick >> (double_rate != 0), rgb); return 1; } /* 0x9b9f2..0x9ba1f */
	if (word > 5) { rgb[0] = rgb[1] = rgb[2] = 0; return 1; } /* the ELF table has no row beyond 5, nothing to read */
	for (int i = 0; i < 3; ++i) rgb[i] = am_tint_table[word - 1][i];
	return 1;
}

int am_tint_args(int32_t handle, int word, uint32_t tick, int double_rate, uint64_t a[5])
{
	uint32_t c[3];
	for (int i = 0; i < 5; ++i) a[i] = 0;
	if (handle <= 0 || !am_tint_rgb(word, tick, double_rate, c)) return 0; /* 0x9b9ca..0x9b9d9 */
	a[0] = (uint32_t)handle;
	for (int i = 0; i < 3; ++i) a[1 + i] = fx_float((float)c[i] / 255.0f); /* vdivss / vdivps by rodata 0xd3960 = 255 */
	return 5;
}

int am_tint_apply(int32_t handle, int word, uint32_t tick, int double_rate)
{
	uint64_t a[5];
	if (!am_tint_args(handle, word, tick, double_rate, a)) return 0;
	fx_native(AM_N_TINT, a, 5, 0); /* 0x9bad3 */
	return 1;
}

int am_tint_rainbow_tick(const int32_t handles[AM_TINT_RAINBOW_HANDLES], int word, uint32_t tick, int double_rate)
{
	if (word != AM_TINT_WORD_RAINBOW) return 0;
	if (tick % (double_rate ? 6u : 3u) != 0) return 0; /* ((0x24ea28 != 0) * 3 + 3) */
	int n = 0;
	for (unsigned i = 0; i < AM_TINT_RAINBOW_HANDLES; ++i) n += am_tint_apply(handles[i], word, tick, double_rate);
	return n;
}

static int pool_has_layout(uintptr_t obj)
{
	uint64_t a[1] = {fx_read32(obj + 0x9c)};
	return fx_call(AM_F_VEH_LAYOUT, a, 1) != 0;
}

int am_vehicle_valid(uintptr_t o) /* FUN_00165cc8 */
{
	if (!o || (fx_read32(o + 0x30) & 0xffu) != 2) return 0;
	if (!ptr_ok(fx_read64(o + 0x38))) return 0;
	return pool_has_layout(o);
}

int am_ghost_vehicle(FxEntity ped, FxEntity *veh)
{
	uint64_t a[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
	FxEntity none = {{0, 0}};
	if (veh) *veh = none;
	if (!obj_of(ped)) return 0;                     /* FUN_0019adad == 0 -> local_38 = 0 */
	fx_native(AM_N_VEHICLE_OF, a, 3, out);          /* FUN_0015b9cf(0x6aeeb50, .., 3) */
	FxEntity v = {{out[0], out[1]}};
	uintptr_t o = obj_of(v);
	if (!o || !am_vehicle_valid(o)) return 0;
	if (veh) *veh = v;
	return 1;
}

void am_ghost_tick(LrGhost *st, FxEntity ped, int ghost, int body_choice, int wheel_choice, int scale_word,
                   int tint_word, uint32_t tick, int double_rate)
{
	FxEntity veh;
	int32_t before[8];
	for (int i = 0; i < 4; ++i) { before[i] = st->ped.h[i]; before[4 + i] = st->wheels.h[i]; }
	am_ghost_vehicle(ped, &veh);
	lr_ghost_tick(st, ped, veh, ghost, body_choice, wheel_choice, scale_word, (uint32_t)tint_word, tick);
	/* FUN_0019b7db 0x9b8e7..0x9b8f3: a looped start is followed by the tint of the new handle */
	for (int i = 0; i < 4; ++i) {
		if (st->ped.h[i] != before[i]) am_tint_apply(st->ped.h[i], tint_word, tick, double_rate);
		if (st->wheels.h[i] != before[4 + i]) am_tint_apply(st->wheels.h[i], tint_word, tick, double_rate);
	}
}

/* ======================================================================== Superman pose */
int am_ctx_room(void) /* FUN_00161d96 */
{
	uintptr_t p = gptr(AM_F_CTX_ROOM_POOL);
	return p && fx_read32(p + 0x10) + 400u < fx_read32(p + 0xc);
}

uint64_t am_registry_lookup(uint32_t id) /* FUN_00172a60 */
{
	uint32_t cnt = fx_read32(AM_REG_ALIAS_COUNT);
	uintptr_t tbl = (uintptr_t)fx_read64(AM_REG_ALIAS_TABLE);
	if (cnt && (cnt & (cnt - 1)) == 0 && ptr_ok(tbl)) { /* popcount == 1 */
		uint32_t i = id;
		for (uint32_t n = cnt; n != 0; --n) {
			i &= cnt - 1u;
			uint32_t key = fx_read32(tbl + (uintptr_t)i * 8);
			if (key == 0) break;
			if (key == id) { id = fx_read32(tbl + (uintptr_t)i * 8 + 4); break; }
			++i;
		}
	}
	uint32_t n2 = fx_read32(AM_REG_MAP_COUNT);
	uintptr_t keys = (uintptr_t)fx_read64(AM_REG_MAP_KEYS), vals = (uintptr_t)fx_read64(AM_REG_MAP_VALS);
	if (!n2 || !ptr_ok(keys)) return 0;
	if (!ptr_ok(vals)) return 0;
	uintptr_t slot = keys + (uintptr_t)(id % n2) * 4;
	uintptr_t e = 0;
	for (unsigned hops = 0;; ++hops) {
		int32_t v = (int32_t)fx_read32(slot);
		if (v == -1 || hops > 0xfff) return 0;
		e = vals + (uintptr_t)(uint32_t)(v * 0xc);
		if (fx_read32(e) == id) break;
		slot = e + 8;
	}
	uint32_t val = fx_read32(e + 4), idx = val & 0x3fffffu;
	uintptr_t bits = (uintptr_t)fx_read64(AM_REG_OBJ_BITS), ptrs = (uintptr_t)fx_read64(AM_REG_OBJ_PTRS);
	if (!bits || idx >= fx_read32(AM_REG_OBJ_COUNT) || !ptr_ok(ptrs)) return 0;
	if (!((fx_read32(bits + (idx >> 3)) & 0xffu) >> (val & 7u) & 1u)) return 0;
	uint64_t p = fx_read64(ptrs + (uintptr_t)fx_read32(AM_REG_OBJ_STRIDE) * idx);
	if (p & 7u) return 0;
	return ptr_ok(p) ? p : 0;
}

int am_registry_collect(uint64_t obj, uint32_t *out, unsigned max) /* FUN_00172bee */
{
	uintptr_t list = (uintptr_t)fx_read64((uintptr_t)obj + 0x48);
	uint32_t n = fx_read32((uintptr_t)obj + 0x50);
	int count = 0;
	if (n > 0x10000u || !ptr_ok(list)) return 0;
	for (uint32_t i = 0; i < n; ++i) {
		uint64_t p = fx_read64(list + (uintptr_t)i * 8);
		for (; ptr_ok(p) && count < 0x1000; ++count) {
			if ((unsigned)count < max) out[count] = fx_read32((uintptr_t)p);
			p = fx_read64((uintptr_t)p + 0x10);
		}
	}
	return count;
}

int am_registry_has(uint64_t obj, uint32_t value) /* FUN_00175470 */
{
	uint32_t buf[0x200];
	int n = am_registry_collect(obj, buf, 0x200);
	if (n > 0x200) n = 0x200;
	for (int i = 0; i < n; ++i) if (buf[i] == value) return 1;
	return 0;
}

void am_superman_play(FxEntity ped, uint32_t dict, uint32_t clip) /* FUN_0016af9d */
{
	static uint8_t block[0x98];
	for (unsigned i = 0; i < sizeof block; ++i) block[i] = 0;
	uint32_t one = 0x3f800000u, quarter = 0x3e800000u, minus1 = 0xffffffffu;
	uint64_t loop = 1;
	*(uint32_t *)(block + 0x08) = dict;      /* 0x151860 */
	*(uint32_t *)(block + 0x0c) = clip;      /* 0x151864 */
	*(uint32_t *)(block + 0x14) = one;       /* 0x15186c: rodata 0xd3650 = 1.0 */
	*(uint32_t *)(block + 0x18) = one;
	*(uint32_t *)(block + 0x20) = quarter;   /* 0x151878: rodata 0xd3744 = 0.25 */
	*(uint32_t *)(block + 0x24) = quarter;
	*(uint32_t *)(block + 0x28) = minus1;    /* orl $-1, 0x151880 */
	*(uint64_t *)(block + 0x38) = loop;      /* 0x151890 = param_4 (1) */
	*(uint32_t *)(block + 0x50) = quarter;   /* 0x1518a8 */
	uint64_t a[3] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)block};
	fx_native(AM_N_TASK_PLAY, a, 3, 0);      /* 0x6b027 */
}

static uint64_t flag_native(uintptr_t h, uint32_t arg) /* FUN_0015d01a: {arg, 0} 2 slots, bit 0 */
{
	uint64_t a[2] = {arg, 0}, out[4] = {0, 0, 0, 0};
	fx_native(h, a, 2, out);
	return out[0] & 1u;
}

int am_superman_pose(AmSuper *st, FxEntity ped, int on)
{
	if (!on) {
		if (st->state == 2 && obj_of(ped)) {                         /* 0x9a272..0x9a283 */
			uint64_t a[3] = {ped.slot[0], ped.slot[1], 0}, out[4] = {0, 0, 0, 0};
			fx_native(AM_N_VEHICLE_OF, a, 3, out);                  /* via 0x9a0df, 3 slots */
			if (out[0] == 0) {
				uint64_t b[4] = {ped.slot[0], ped.slot[1], 0, 0};
				fx_native(AM_N_CLEAR_TASKS, b, 4, 0);               /* 0x9a2b1, 4 slots */
			}
		}
		if (st->state != 0) (void)flag_native(AM_N_ANIM_RELEASE, AM_SUPERMAN_DICT); /* 0x9a2c5 */
		st->state = 0;
		return 0;
	}
	if (st->state == 0) {                                            /* 0x9a2e7 */
		st->state = 1;
		st->clip = 0;
		if (flag_native(AM_N_ANIM_REQUEST, AM_SUPERMAN_DICT)) (void)flag_native(AM_N_ANIM_REQUEST2, AM_SUPERMAN_DICT);
		return st->state;
	}
	if ((uint32_t)st->frames % AM_SUPERMAN_PERIOD != 2 || !flag_native(AM_N_ANIM_LOADED, AM_SUPERMAN_DICT)) return st->state;
	if (st->clip == 0) {                                             /* 0x9a327 */
		uint64_t obj = am_registry_lookup(AM_SUPERMAN_DICT);
		uint32_t first = 0;
		if (!obj || am_registry_collect(obj, &first, 1) < 1) return st->state;
		st->clip = am_registry_has(obj, AM_SUPERMAN_CLIP_PREF) ? (int32_t)AM_SUPERMAN_CLIP_PREF : (int32_t)first;
	}
	uint64_t a[5] = {ped.slot[0], ped.slot[1], AM_SUPERMAN_DICT, (uint32_t)st->clip, 1}, out[4] = {0, 0, 0, 0};
	fx_native(AM_N_ANIM_PLAYING, a, 5, out);                         /* 0x9a234 */
	if (!(out[0] & 1u) && am_ctx_room()) {                           /* 0x9a239..0x9a248 */
		am_superman_play(ped, AM_SUPERMAN_DICT, (uint32_t)st->clip); /* 0x9a261 */
		st->state = 2;
	}
	return st->state;
}

/* ======================================================================== Hulk punch consumers */
const uint64_t am_punch_excluded_models[9] = { /* ELF 0xf1e30 entries 318..326 (first qword of 16 bytes) */
	0x36d5b35f2db4decfull, 0xb93e52d4dd9036ffull, 0x2b33b0680b745963ull, 0x9d6ce81487aafe39ull, 0x64784d26585b4c19ull,
	0x9c1ef98e53d915cfull, 0x0d9ca116d9c1b64aull, 0xfc6d3606fce5c4b4ull, 0xdded95fd84dec483ull};

/* weapon table 0xef550, 0x6f entries of 28 bytes; byte +0x19 bit 0 = melee */
const uint32_t am_melee_weapon_ids[34] = {
	0xa856495au, 0x29e48687u, 0x304358edu, 0xe9578d10u, 0x8d6185fcu, 0x98e79c22u, 0xf59f9d17u, 0xd5b28de0u, 0x92b24a47u,
	0x4969611cu, 0xd39bacd9u, 0xec26da4au, 0xbb98e9a9u, 0x1f1a340cu, 0x6b992eeeu, 0xed6e6008u, 0x72e7b75cu, 0x2edafb4bu,
	0xdc972f17u, 0x25dcbaccu, 0xfb1f3128u, 0x027df103u, 0x44b3e022u, 0xa17b7528u, 0x3def9f33u, 0xc64cc482u, 0x8a545ec9u,
	0x6531e559u, 0x0208ac5fu, 0x2b14d923u, 0x74fbf8d2u, 0x1d1eabbbu, 0x7b806aceu, 0x6d3c24f6u};

static int32_t ent_int(uintptr_t h, FxEntity e) /* FUN_001689ee: {entity} 2 slots, out[0] low dword */
{
	uint64_t a[2] = {e.slot[0], e.slot[1]}, out[4] = {0, 0, 0, 0};
	fx_native(h, a, 2, out);
	return (int32_t)out[0];
}

int am_weapon_is_melee(FxEntity ped)
{
	volatile int32_t id = 0;
	uint64_t a[5] = {ped.slot[0], ped.slot[1], (uint64_t)(uintptr_t)&id, 0, 0};
	fx_native(AM_N_WEAPON_ID, a, 5, 0);                       /* FUN_0015c18a */
	uint32_t w = (uint32_t)id;
	if (w == 0 || w == 0x5595784fu || w == 0xa2719263u) return 1; /* -0x5d8e6d9d */
	for (unsigned i = 0; i < 34; ++i) if (am_melee_weapon_ids[i] == w) return 1;
	return 0;
}

int am_player_dir(float out[2]) /* FUN_0015c6b0 */
{
	uintptr_t ped = gptr(AM_A_LOCAL_PED);
	if (!ped) return 0;
	uint64_t v = fx_read64(ped + 0x50);
	uint32_t lo = (uint32_t)v, hi = (uint32_t)(v >> 32);
	float x, y;
	__builtin_memcpy(&x, &lo, 4);
	__builtin_memcpy(&y, &hi, 4);
	float len = __builtin_sqrtf(x * x + y * y);
	if (len < AM_PUNCH_MIN_SPEED) return 0;
	out[0] = x / len;
	out[1] = y / len;
	return 1;
}

int am_punch_excluded(uintptr_t o) /* FUN_00169c26 */
{
	uintptr_t arch = (uintptr_t)fx_read64(o + 0x20);
	if (!arch) return 0;
	uint64_t model = fx_read64(arch + 0x60);
	if (!model) return 0;
	for (unsigned i = 0; i < 9; ++i) if (am_punch_excluded_models[i] == model) return 1;
	return 0;
}

static int pool_room(uintptr_t addr)
{
	uintptr_t p = gptr(addr);
	return p && fx_read32(p + 0x10) + 0x200u < fx_read32(p + 0xc);
}

FxEntity am_handle_of(uintptr_t obj) /* FUN_0015c0bb with the budget of 1 */
{
	FxEntity h = {{0, 0}};
	if (!obj || !fx_read64(obj + 0x20)) return h;
	uint64_t a[3] = {obj, (uintptr_t)&h, 0};
	fx_call(AM_F_HANDLE_OF, a, 3);
	if (!is_zero(h)) return h;
	if (!pool_room(0xeb58108u) || !pool_room(0xea3a6c0u)) return h; /* FUN_0015c1d8 */
	if ((fx_read32(obj + 0x30) & 0xffu) == 3) {
		uint64_t t[1] = {fx_read32(obj + 0x9c)};
		if (!fx_call(0x4226d0u, t, 1)) return h;
	}
	a[2] = 1;
	fx_call(AM_F_HANDLE_OF, a, 3);
	return h;
}

static float f_of(uint32_t u) { float f; __builtin_memcpy(&f, &u, 4); return f; }

uintptr_t am_punch_scan(const float me[3], const float fwd[2], uintptr_t skip_obj)
{
	uintptr_t pool = gptr(AM_A_VEH_POOL);
	if (!pool) return 0;
	uintptr_t base = (uintptr_t)fx_read64(pool), slots = (uintptr_t)fx_read64(pool + 0x20);
	uint32_t stride = fx_read32(pool + 8), count = fx_read32(pool + 0xc);
	if (!slots) return 0;
	uint32_t n = count < AM_PUNCH_POOL_CAP ? count : AM_PUNCH_POOL_CAP; /* 700 */
	float best_d2 = AM_PUNCH_RADIUS2;
	uintptr_t best = 0;
	for (uint32_t i = 0; i < n; ++i) {
		if (~fx_read32(slots + 4u * i) & 0x1ffffu) continue;
		uintptr_t o = base + (uintptr_t)stride * i;
		if ((fx_read32(o + 0x30) & 0xffu) != 2 || o == skip_obj) continue;
		int16_t sx = (int16_t)fx_read32(o + 0x7c), sy = (int16_t)(fx_read32(o + 0x7c) >> 16);
		float dx = (AM_PUNCH_POS_SCALE * (float)sx + f_of(fx_read32(o + 0x70))) - me[0];
		float dy = (AM_PUNCH_POS_SCALE * (float)sy + f_of(fx_read32(o + 0x74))) - me[1];
		float d2 = dx * dx + dy * dy;
		if (!(d2 < best_d2)) continue;
		float dz = f_of(fx_read32(o + 0x78)) - me[2];
		if (!(dz * dz < AM_PUNCH_DZ2)) continue;
		if (!(AM_PUNCH_CONE * __builtin_sqrtf(d2) < fwd[0] * dx + fwd[1] * dy)) continue;
		if (am_punch_excluded(o)) continue; /* FUN_00169c26: keep the previous best */
		best = o;
		best_d2 = d2;
	}
	return best;
}

void am_punch_reset(AmPunch *st) { __builtin_memset(st, 0, sizeof *st); }

static void stat_inc(const AmPunchIn *in, int i) { if (in->stats) ++in->stats[i]; }

static void begin_swap(const AmPunchIn *in, FxEntity target)
{
	uint64_t a[3] = {target.slot[0], target.slot[1], 1}, out[4] = {0, 0, 0, 0};
	float pos[3];
	fx_native(AM_N_COORDS, a, 3, out); /* FUN_0016af25 */
	FxVec3 v = fx_vec3(out);
	pos[0] = v.x; pos[1] = v.y; pos[2] = v.z;
	if (!in->swap) return;
	lr_swap_begin(in->swap, in->player.slot, pos, in->forcefield, in->pinball, in->tick, gptr(AM_A_LOCAL_PED) != 0, in->veh_flag);
}

static void car_block(AmPunch *st, const AmPunchIn *in)
{
	/* .text 0x3a44f..0x3a4cf and 0x3b1da..0x3b313 (FUN_0013831f lines 1130..1305) */
	int btn = (in->buttons & 0x8000u) && !(in->buttons & 2u) && in->pad_block == 0;
	int prev = st->car_edge;
	st->car_edge = btn;
	if (st->car_phase != 0) { /* impulse phase */
		if (obj_of((FxEntity){{st->car_h[0], st->car_h[1]}})) {
			FunGunsVec d = {st->car_dir[0], st->car_dir[1], 0.0f}, o;
			int act;
			funguns_melee_impulse_a(d, in->slider, &o, &act);
			funguns_force_apply((FxEntity){{st->car_h[0], st->car_h[1]}}, act, o.x, o.y, o.z);
		}
		if (--st->car_phase == 0) st->car_h[0] = st->car_h[1] = 0;
		return;
	}
	if (btn && !prev) { /* edge: scan for a target */
		float fwd[2] = {0.0f, 1.0f};
		if (am_player_dir(fwd) && am_weapon_is_melee(in->player)) {
			uint64_t out[4] = {0, 0, 0, 0};
			fx_native(AM_N_LAST_VEHICLE, 0, 0, out); /* 0x6d9f040, 0 slots: the last vehicle, skipped by the scan */
			uintptr_t skip = obj_of((FxEntity){{out[0], out[1]}});
			uintptr_t o = am_punch_scan(in->me, fwd, skip);
			if (o) {
				FxEntity h = am_handle_of(o);          /* FUN_0015c0bb zeroes 0x2591e0 first, also on failure */
				st->car_h[0] = h.slot[0]; st->car_h[1] = h.slot[1];
				if (!is_zero(h)) {
					st->car_hp0 = ent_int(AM_N_HEALTH, h);
					st->car_stamp = in->tick;
					stat_inc(in, 0);
					uint64_t m[2] = {h.slot[0], h.slot[1]};
					fx_native(AM_N_MARK, m, 2, 0);
				}
				return; /* goto LAB_0013b31f */
			}
		}
	}
	if (!(st->car_h[0] | st->car_h[1])) return;
	FxEntity car = {{st->car_h[0], st->car_h[1]}};
	if (obj_of(car) && in->tick - st->car_stamp < AM_PUNCH_WINDOW_CAR) {
		uint64_t a[6] = {car.slot[0], car.slot[1], in->player.slot[0], in->player.slot[1], 0, 0}, out[4] = {0, 0, 0, 0};
		fx_native(AM_N_HIT_BY, a, 6, out);
		int idx = 1;
		if (!(out[0] & 1u) && ent_int(AM_N_HEALTH, car) >= st->car_hp0) {
			if (in->wait_hit == 0 || in->tick - st->car_stamp < 0xcu) return; /* keep waiting */
			idx = 2;
		}
		stat_inc(in, idx);
		if (in->explosive) begin_swap(in, car);
		if (in->super_punch) {
			float d[2] = {0.0f, 1.0f}; /* local_88 keeps {0, 1.0} when FUN_0015c6b0 fails */
			am_player_dir(d);
			st->car_dir[0] = d[0]; st->car_dir[1] = d[1];
			st->car_phase = AM_PUNCH_PHASES_CAR;
			return;
		}
	}
	st->car_h[0] = st->car_h[1] = 0; /* LAB_0013b313 */
}

static void ped_block(AmPunch *st, const AmPunchIn *in)
{
	/* .text 0x3b31f..0x3b5e2 (FUN_0013831f lines 1307..1392) */
	uint64_t a[2] = {in->player.slot[0], in->player.slot[1]}, cur[4] = {0, 0, 0, 0};
	fx_native(AM_N_LAST_HIT, a, 2, cur); /* 0x3b33e */
	FxEntity t = {{cur[0], cur[1]}};
	if (!is_zero(t)) {
		if (t.slot[0] != st->ped_h[0] || t.slot[1] != st->ped_h[1]) {
			st->ped_h[0] = t.slot[0]; st->ped_h[1] = t.slot[1];
			st->ped_hp0 = ent_int(AM_N_HEALTH, t);
			st->ped_phase = 0;
		}
		st->ped_stamp = in->tick;
	}
	FxEntity s = {{st->ped_h[0], st->ped_h[1]}};
	if (!obj_of(s) || in->tick - st->ped_stamp >= AM_PUNCH_WINDOW_PED) return;
	uint64_t c[3] = {s.slot[0], s.slot[1], 1}, co[4] = {0, 0, 0, 0};
	fx_native(AM_N_COORDS, c, 3, co);
	FxVec3 pos = fx_vec3(co);
	int hp = ent_int(AM_N_HEALTH, s);
	int phase_run = st->ped_phase != 0;
	if (st->ped_phase == 0 && hp < st->ped_hp0 && am_weapon_is_melee(in->player)) { /* a fresh hit */
		if (hp > 0 && (in->kill || (in->super_punch && !(ent_int(AM_N_PED_FLAG, s) & 1)))) {
			uint64_t k[7] = {s.slot[0], s.slot[1], 0, in->player.slot[0], in->player.slot[1], 0, 0};
			fx_native(AM_N_KILL, k, 7, 0); /* 0x3b498 */
		}
		if (in->explosive) {
			float p[3] = {pos.x, pos.y, pos.z};
			if (in->swap) lr_swap_begin(in->swap, in->player.slot, p, in->forcefield, in->pinball, in->tick, gptr(AM_A_LOCAL_PED) != 0, in->veh_flag);
		}
		if (in->super_punch) {
			float dx = pos.x - in->me[0], dy = pos.y - in->me[1];
			float len = __builtin_sqrtf(dx * dx + dy * dy) + 0.01f; /* rodata 0xd3858 */
			st->ped_dir[0] = dx / len; st->ped_dir[1] = dy / len;
			st->ped_phase = AM_PUNCH_PHASES_PED;
			st->ped_start = in->tick;
			st->ped_hp0 = hp;
		} else {
			st->ped_phase = 0;
			st->ped_hp0 = hp;
			return;
		}
	} else {
		st->ped_hp0 = hp;
		if (!phase_run) return;
	}
	if (in->tick == st->ped_start) return; /* the impulse starts on the next tick */
	FunGunsVec d = {st->ped_dir[0], st->ped_dir[1], 0.0f}, o;
	int act;
	funguns_melee_impulse_b(d, in->slider, &o, &act);
	funguns_force_apply(s, act, o.x, o.y, o.z); /* 0x3b5c5 */
	if (--st->ped_phase == 0) st->ped_h[0] = st->ped_h[1] = 0;
}

void am_punch_tick(AmPunch *st, const AmPunchIn *in)
{
	int any = in->super_punch || in->explosive;
	if (in->in_vehicle || (!any && !in->kill)) { /* LAB_00139f97 */
		st->ped_h[0] = st->ped_h[1] = 0;
		return;
	}
	if (any) car_block(st, in);
	ped_block(st, in);
}
