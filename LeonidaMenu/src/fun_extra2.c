/* Seven formerly blocked v0.6 rows, game side. See fun_extra2.h. Every block names the v0.6 function / .text range it
 * transcribes (menu-ELF addresses; decompiler addresses are ELF + 0x100000 for .data/.bss and plain for .text).
 * Game access only through fx.h (fx_native / fx_call / fx_read / fx_write). fx2_hole_tick binds the three Black hole rows.
 *
 * Fly UFO and Pinball have separate tick owners (fun_ufo.c, fun_pinball.c). */
#include "fun_extra2.h"
#include "fun_menu.h"
#include "weapon_menu.h"
#include "loose_rows.h"

const uint8_t fx2_blood_bones[3] = {0x27, 0xf5, 0xf6}; /* rodata 0xfbcf4 */

/* ---- raw memory helpers (every read goes through fx_read32/64 so the host stub can serve them) ---- */
static uint32_t rd32(uint64_t a) { return fx_read32((uintptr_t)a); }
static uint64_t rd64(uint64_t a) { return fx_read64((uintptr_t)a); }
static uint8_t rd8(uint64_t a) { return (uint8_t)(rd32(a & ~3ull) >> ((a & 3u) * 8u)); }
static float u2f(uint32_t u) { float f; __builtin_memcpy(&f, &u, 4); return f; }
static uint32_t f2u(float f) { uint32_t u; __builtin_memcpy(&u, &f, 4); return u; }
static float rdf(uint64_t a) { return u2f(rd32(a)); }
static int ptr_ok(uint64_t p) { return (p & 7u) == 0 && p >= 0x10000u && p < 0x800000000000ull; } /* 0x6c64c.. */
/* FUN_0015b09c: pointer global, 0 when it is not a plausible pointer */
static uint64_t gptr(uint64_t addr) { uint64_t v = rd64(addr); return ptr_ok(v) ? v : 0; }
static uint64_t call1(uintptr_t fn, uint64_t a) { return fx_call(fn, &a, 1); }
/* FUN_0015eb58 + z: position of an entity object */
static void obj_pos(uint64_t o, float p[3])
{
	p[0] = 32.0f * (float)(int16_t)(rd8(o + 0x7c) | rd8(o + 0x7d) << 8) + rdf(o + 0x70); /* rodata 0xd3a74 = 32 */
	p[1] = 32.0f * (float)(int16_t)(rd8(o + 0x7e) | rd8(o + 0x7f) << 8) + rdf(o + 0x74);
	p[2] = rdf(o + 0x78);
}
/* FUN_0015b322: entry i of the pool whose pointer lives at `pool` (0 when the slot is not in use) */
static uint64_t pool_entry(uint64_t pool, uint32_t i)
{
	uint64_t p = gptr(pool);
	if (!p || rd32(p + 0xc) <= i) return 0;
	uint64_t flags = rd64(p + 0x20);
	if (!flags || (~rd32(flags + 4ull * i) & 0x1ffffu)) return 0;
	return rd64(p) + (uint64_t)rd32(p + 8) * i;
}

/* ===================== No gravity (0x130dca.c:1366-1416, FUN_0016c748 / FUN_0016c5ee / FUN_0016c6f5) ===================== */
int fx2_grav_in_range(float r, uint64_t obj, const float c[3])
{
	float p[3]; /* 0x16c6f5: z uses +0x78 directly */
	obj_pos(obj, p);
	float dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
	return dz * dz + dx * dx + dy * dy <= r * r;
}

int fx2_grav_add(Fx2Grav* g, uint64_t obj)
{
	if (g->count >= FX2_GRAV_MAX) return 0;                       /* cmp 0x60 */
	int32_t id = (int32_t)rd32(obj + 0x9c);
	uint8_t type = rd8(obj + 0x30);
	for (int i = 0; i < g->count; ++i)
		if (g->e[i].obj == obj && g->e[i].id == id) return 0;     /* already known */
	float saved = 0.0f;
	if (type == 3) {
		uint64_t ph = call1(FX2_F_PED_PHYS, (uint32_t)id);       /* 0x4113b0 */
		if (!ptr_ok(ph)) return 0;
		if (rd8(ph + 0x215) & 0x10) return 0;
		if (rd8(ph + 0x22b) & 0x10) return 0;
		fx_write32((uintptr_t)(ph + 0x228), rd32(ph + 0x228) | FX2_GRAV_PED_BIT);
	} else {
		uint64_t ph = rd64(obj + 0x38);
		if (!ptr_ok(ph)) return 0;
		if (rd8(ph + 0x18) & FX2_GRAV_OBJ_BIT) return 0;
		fx_write32((uintptr_t)(ph + 0x18), rd32(ph + 0x18) | FX2_GRAV_OBJ_BIT);
		uint64_t v = type == 2 ? call1(FX2_F_VEH_PHYS, (uint32_t)id) : 0; /* 0x574910 */
		if (ptr_ok(v)) {
			saved = rdf(v + 0x438);
			fx_write32((uintptr_t)(v + 0x438), 0);
		}
	}
	g->e[g->count++] = (Fx2GravEntry){obj, id, type, saved, 0};
	return 1;
}

void fx2_grav_remove(Fx2Grav* g, int idx)
{
	if (idx < 0 || idx >= g->count) return;
	Fx2GravEntry e = g->e[idx];
	if ((int32_t)rd32(e.obj + 0x9c) == e.id && rd8(e.obj + 0x30) == e.type) { /* identity check, 0x6c60f..0x6c626 */
		if (e.type == 3) {
			uint64_t ph = call1(FX2_F_PED_PHYS, (uint32_t)e.id);
			if (ptr_ok(ph)) fx_write32((uintptr_t)(ph + 0x228), rd32(ph + 0x228) & ~FX2_GRAV_PED_BIT);
		} else {
			uint64_t ph = rd64(e.obj + 0x38);
			if (ptr_ok(ph)) fx_write32((uintptr_t)(ph + 0x18), rd32(ph + 0x18) & ~FX2_GRAV_OBJ_BIT);
			uint64_t v = e.type == 2 ? call1(FX2_F_VEH_PHYS, (uint32_t)e.id) : 0;
			if (ptr_ok(v) && e.saved > 0.0f) fx_write32((uintptr_t)(v + 0x438), f2u(e.saved));
		}
	}
	g->count--;
	g->e[idx] = g->e[g->count]; /* 0x6c6c5: last entry moves down */
}

/* FUN_00162003: 0 = eligible vehicle */
static int veh_pool_check(uint64_t o)
{
	if (!ptr_ok(rd64(o + 0x38))) return 1;
	uint32_t id = rd32(o + 0x9c);
	if (!call1(FX2_F_PED_OK_B, id)) return 2;
	return call1(FX2_F_VEH_OK, id) ? 0 : 3;
}
/* FUN_00169d27: object pool filter */
static int obj_pool_check(uint64_t o)
{
	if (!rd64(o + 0x38)) return 0;
	uint32_t id = rd32(o + 0x9c);
	if (!call1(FX2_F_PED_OK_B, id)) return 0;
	uint64_t r = call1(0x417710u, id);
	return r == 0 ? 1 : rd8(r + 0x14c) == 0;
}

void fx2_grav_tick(Fx2Grav* g, int on, uint32_t frame, float radius, const float centre[3], const uint64_t (*skip)[3])
{
	if (!on) { while (g->count) fx2_grav_remove(g, g->count - 1); return; } /* 0x130dca.c:1366-1371 */
	if (frame % FX2_GRAV_PERIOD == 0) {                           /* eviction, 1375-1384 */
		for (int i = g->count; i > 0;) {
			--i;
			uint64_t o = g->e[i].obj;
			if ((int32_t)rd32(o + 0x9c) != g->e[i].id || !fx2_grav_in_range(radius + FX2_GRAV_EVICT_PAD, o, centre))
				fx2_grav_remove(g, i);
		}
	}
	uint64_t local = gptr(FX2_G_LOCAL_PED);
	/* peds, 1403-1416: 600 pool entries, not the player, not on the blocklist */
	for (uint32_t i = 0; i < 600 && g->count < FX2_GRAV_MAX; ++i) {
		uint64_t o = pool_entry(FX2_G_PED_POOL, i);
		if (!o || o == local || rd8(o + 0x30) != 3 || !fx2_grav_in_range(radius, o, centre)) continue;
		int blocked = 0;
		for (int k = 0; skip && k < 32 && !blocked; ++k)
			if ((skip[k][0] | skip[k][1]) && fx_entity_from_handle(skip[k]) == (uintptr_t)o) blocked = 1;
		if (!blocked) fx2_grav_add(g, o);
	}
	/* vehicles, 1419-1440: the pool at 0xdc27180, not the player's own, FUN_00162003 == 0 */
	uint64_t vp = gptr(0xdc27180u);
	uint32_t vn = vp ? rd32(vp + 0xc) : 0;
	for (uint32_t i = 0; i < vn && g->count < FX2_GRAV_MAX; ++i) {
		uint64_t o = pool_entry(0xdc27180u, i);
		if (o && rd8(o + 0x30) == 2 && !(g->own_vehicle && o == g->own_vehicle) && fx2_grav_in_range(radius, o, centre) &&
		    veh_pool_check(o) == 0)
			fx2_grav_add(g, o);
	}
	/* objects, 1441-1474: pool 0xeb99520, rotating cursor, at most count/4 + 1 entries per frame */
	uint64_t op = gptr(0xeb99520u);
	uint32_t on_ = op ? rd32(op + 0xc) : 0;
	for (uint32_t k = 0; on_ && k <= on_ >> 2 && g->count < FX2_GRAV_MAX; ++k) {
		uint32_t i = g->obj_cursor++ % on_;
		uint64_t o = pool_entry(0xeb99520u, i);
		if (o && rd8(o + 0x30) == 4 && obj_pool_check(o) && fx2_grav_in_range(radius, o, centre)) fx2_grav_add(g, o);
	}
}

/* ===================== Black hole (0x13831f.c:879-1010, FUN_0016e844 / FUN_0016c56f / FUN_0016b112) ===================== */
/* Nearby gravity: reuse the v0.6 physics bits with resolved handles, not
 * the unbounded raw pool walker. No world props. Keep each original
 * scalar until the matching entity leaves the selection. */
typedef struct {
    FxEntity handle;
    uintptr_t obj, flags, scalar;
    uint32_t id, type, mask, saved;
} GravitySlot;

static int gravity_slot(GravitySlot *s, FxEntity h)
{
    uint64_t obj = fx_entity_from_handle(h.slot);
    if (!ptr_ok(obj)) return 0;
    uint32_t id = rd32(obj + 0x9c), type = rd8(obj + 0x30);
    if (type != 2 && type != 3) return 0;
    uint64_t ph = type == 3 ? call1(FX2_F_PED_PHYS, id) : rd64(obj + 0x38);
    if (!ptr_ok(ph)) return 0;
    uint64_t v = type == 2 ? call1(FX2_F_VEH_PHYS, id) : 0;
    if (type == 2 && !ptr_ok(v)) return 0;
    *s = (GravitySlot){h, obj, ph + (type == 3 ? 0x228 : 0x18), v ? v + 0x438 : 0,
                       id, type, type == 3 ? FX2_GRAV_PED_BIT : FX2_GRAV_OBJ_BIT, 0};
    return 1;
}

static int matches(const GravitySlot *a, const GravitySlot *b)
{
    return a->obj == b->obj && a->type == b->type && a->id == b->id &&
           a->flags == b->flags && a->scalar == b->scalar;
}

void fx2_nearby_gravity(void)
{
    enum { LIMIT = 32 };
    static GravitySlot active[LIMIT];
    static int count;
    if (!g_funNoGravity && !count) return;
    FxEntity ped, list[LIMIT];
    FxVec3 pos;
    int n = 0, radius = g_funNearbyRadius;
    uintptr_t me = 0, car = 0;
    if (g_funNoGravity && radius >= 5 && radius <= 300 && fx_player(&ped) && fx_coords(ped, &pos)) {
        me = fx_entity_from_handle(ped.slot);
        uint64_t q[3] = {ped.slot[0], ped.slot[1], 3}, out[4] = {0};
        fx_native(FX2_N_IN_VEHICLE, q, 3, out);
        if (out[0] | out[1]) car = fx_entity_from_handle(out);
        if (ptr_ok(me) && (!(out[0] | out[1]) || ptr_ok(car))) {
            n = fx_nearby_peds(radius, list, LIMIT / 2);
            n += fx_nearby_vehicles(radius, list + n, LIMIT / 2);
        }
    }
    for (int i = count - 1; i >= 0; --i) {
        GravitySlot *s = &active[i], now;
        if (gravity_slot(&now, s->handle) && matches(s, &now)) {
            int j = 0;
            while (j < n && (list[j].slot[0] != s->handle.slot[0] || list[j].slot[1] != s->handle.slot[1])) ++j;
            if (j < n && s->obj != me && s->obj != car &&
                fx2_grav_in_range(radius, s->obj, (float[]){pos.x,pos.y,pos.z})) continue;
            uint32_t bits = rd32(s->flags);
            /* Restore each field only while its forced value remains. */
            if (bits & s->mask) fx_write32(s->flags, bits & ~s->mask);
            if (s->scalar && !rd32(s->scalar)) fx_write32(s->scalar, s->saved);
        }
        active[i] = active[--count];
    }
    for (int j = 0; j < n && count < LIMIT; ++j) {
        GravitySlot s;
        if (!gravity_slot(&s, list[j]) || s.obj == me || s.obj == car ||
            !fx2_grav_in_range(radius, s.obj, (float[]){pos.x,pos.y,pos.z})) continue;
        int i = 0;
        while (i < count && active[i].obj != s.obj) ++i;
        if (i != count || (s.type == 2 && veh_pool_check(s.obj)) ||
            (s.type == 3 && (rd8(s.flags - 0x13) & 0x10))) continue;
        uint32_t bits = rd32(s.flags);
        if (bits & s.mask) continue;
        if (s.scalar) {
            s.saved = rd32(s.scalar);
            if (!__builtin_isfinite(u2f(s.saved)) || !(u2f(s.saved) > 0)) continue;
            fx_write32(s.scalar, 0);
        }
        fx_write32(s.flags, bits | s.mask);
        active[count++] = s;
    }
}

float fx2_bh_step(int32_t strength)
{
	if (strength > 0 && strength < 0xb) return (float)strength * FX2_BH_STEP_MUL + FX2_BH_STEP_MUL;
	return strength > 0 ? FX2_BH_STEP_MAX : FX2_BH_STEP_DEFAULT;
}

/* Safe subset: refresh the two nearby providers each frame. Keep the 16-pull
 * cursor; never use raw object-pool pointers as handles or carry them over. */
void fx2_hole_tick(void)
{
	static Fx2Hole hole;
	static FxEntity owner;
	FxEntity player;
	FxVec3 centre;
	/* Both v0.6 pages feed 0x1585f8. Our distinct owners must never
	 * double the force; prefer Fun and re-anchor when control changes. */
	static int previous;
	int source = g_funBlackHole ? 1 : g_weapon.blackHole ? 2 : 0;
	if (source != previous) fx2_bh_off(&hole);
	previous = source;
	if (!source || !fx_player(&player) || !fx_coords(player, &centre)) {
		fx2_bh_off(&hole);
		return;
	}
	if (owner.slot[0] != player.slot[0] || owner.slot[1] != player.slot[1]) fx2_bh_off(&hole);
	owner = player;
	uint64_t q[3] = {player.slot[0], player.slot[1], 3}, car[4] = {0};
	fx_native(FX2_N_IN_VEHICLE, q, 3, car);
	uint64_t excl[3] = {fx_entity_from_handle(player.slot), 0, gptr(FX2_G_LOCAL_PED)};
	if (car[0] | car[1]) excl[1] = fx_entity_from_handle(car);
	if (!ptr_ok(excl[0]) || ((car[0] | car[1]) && !ptr_ok(excl[1]))) {
		fx2_bh_off(&hole);
		return;
	}
	float pos[3] = {centre.x, centre.y, centre.z};
	float dir[3] = {rdf(FX2_G_CAM_DIR), rdf(FX2_G_CAM_DIR + 4), rdf(FX2_G_CAM_DIR + 8)};
	for (int i = 0; i < 3; ++i)
		if (!__builtin_isfinite(pos[i]) || !__builtin_isfinite(dir[i])) return;
	fx2_bh_init(&hole, pos, dir);
	if (source == 1 && g_funBlackHoleAim) fx2_bh_aim(&hole, player.slot, FX2_BH_AIM_SOFT);
	for (int i = 0; i < 3; ++i)
		if (!__builtin_isfinite(hole.target[i])) { fx2_bh_off(&hole); return; }

	FxEntity nearby[FX2_BH_SLOTS];
	int half = FX2_BH_SLOTS / 2;
	int n = fx_nearby_peds(150.f, nearby, half);
	n += fx_nearby_vehicles(150.f, nearby + n, half);
	__builtin_memset(hole.cache, 0, sizeof hole.cache);
	int used = 0;
	for (int i = 0; i < n; ++i) {
		uint64_t *pair = nearby[i].slot;
		int j = 0;
		while (j < used && (hole.cache[j][0] != pair[0] || hole.cache[j][1] != pair[1])) ++j;
		if (j != used || !fx_valid(nearby[i])) continue;
		hole.cache[used][0] = pair[0];
		hole.cache[used++][1] = pair[1];
	}
	fx2_bh_frame(&hole, fx2_bh_step(source == 1 ? g_funBlackHoleStrength : g_weapon.blackHoleStrength), pos, excl);
}

void fx2_bh_off(Fx2Hole* h)
{
	if (h->active) __builtin_memset(h, 0, sizeof *h); /* 0x13831f.c:880-884: 800 bytes */
}

void fx2_bh_init(Fx2Hole* h, const float player[3], const float cam_dir[3])
{
	if (h->active) return;
	__builtin_memset(h, 0, sizeof *h);
	float d = __builtin_sqrtf(cam_dir[0] * cam_dir[0] + cam_dir[1] * cam_dir[1]) + FX2_BH_EPS;
	h->target[0] = cam_dir[0] / d * FX2_BH_INIT_AHEAD + player[0];
	h->target[1] = cam_dir[1] / d * FX2_BH_INIT_AHEAD + player[1];
	h->target[2] = player[2] + FX2_BH_INIT_UP;
	h->active = 1;
}

void fx2_bh_aim_target(float target[3], const float cam_pos[3], const float cam_dir[3], float t, int hit,
		       const float hit_pos[3])
{
	float dist = FX2_BH_AIM_FAR;
	if (hit) {
		float dx = hit_pos[0] - cam_pos[0], dy = hit_pos[1] - cam_pos[1], dz = hit_pos[2] - cam_pos[2];
		dist = __builtin_sqrtf(dz * dz + dx * dx + dy * dy);
	}
	if (dist < FX2_BH_AIM_MIN) dist = FX2_BH_AIM_MIN;               /* vmaxss with 12 */
	for (int i = 0; i < 3; ++i) {
		float extra = i == 2 ? FX2_BH_AIM_Z : 0.0f;
		target[i] = t * ((extra + dist * cam_dir[i] + cam_pos[i]) - target[i]) + target[i];
	}
}

int fx2_bh_aim(Fx2Hole* h, const uint64_t player[2], float t)
{
	uint64_t out[4] = {0, 0, 0, 0};
	fx_native(FX2_N_CAMERA, 0, 0, out);                              /* FUN_00167d8f */
	FxVec3 cp = fx_vec3(out);
	float pos[3] = {cp.x, cp.y, cp.z};
	float dir[3] = {rdf(FX2_G_CAM_DIR), rdf(FX2_G_CAM_DIR + 4), rdf(FX2_G_CAM_DIR + 8)};
	float hp[3] = {0, 0, 0};
	int hit = fx_ray(dir[0] * 0.5f + pos[0], dir[1] * 0.5f + pos[1], dir[2] * 0.5f + pos[2],
			 dir[0] * FX2_BH_AIM_FAR + pos[0], dir[1] * FX2_BH_AIM_FAR + pos[1], dir[2] * FX2_BH_AIM_FAR + pos[2],
			 player, FX2_BH_AIM_RAY, hp);
	fx2_bh_aim_target(h->target, pos, dir, t, hit, hp);
	return hit;
}

float fx2_bh_d2(uint64_t obj, const float target[3], float pos[3])
{
	obj_pos(obj, pos);
	float dz = pos[2] - target[2], dx = pos[0] - target[0], dy = pos[1] - target[1];
	return dz * dz + dx * dx + dy * dy;
}

static int veh_ok(uint64_t o) /* FUN_00165cc8 */
{
	return o && rd8(o + 0x30) == 2 && ptr_ok(rd64(o + 0x38)) && call1(FX2_F_VEH_OK, rd32(o + 0x9c)) != 0;
}
static int ped_ok(uint64_t o) /* FUN_0015c049 */
{
	if (!o || rd8(o + 0x30) != 3) return 0;
	uint32_t id = rd32(o + 0x9c);
	return call1(FX2_F_PED_OK_A, id) && ptr_ok(rd64(o + 0x38)) && call1(FX2_F_PED_OK_B, id);
}

int fx2_bh_eligible(uint64_t obj, const float target[3], const uint64_t excl[3])
{
	if (!ptr_ok(obj)) return 0;
	for (int i = 0; i < 3; ++i) if (obj == excl[i]) return 0;
	uint8_t t = rd8(obj + 0x30);
	if (t < 2 || t > 4) return 0;                                    /* (byte)(t - 5) < 0xfd */
	float pos[3];
	if (!(fx2_bh_d2(obj, target, pos) <= FX2_BH_MAXD2)) return 0;
	if (t == 2 && !veh_ok(obj)) return 0;
	if (t == 3 && !ped_ok(obj)) return 0;
	return 1;
}

Fx2Vec3 fx2_bh_force(const Fx2Hole* h, float step, const uint64_t handle[2], const float pos[3], int wake)
{
	float dy = h->target[1] - pos[1], dx = h->target[0] - pos[0], dz = h->target[2] - pos[2];
	float d = __builtin_sqrtf(dz * dz + dx * dx + dy * dy) + FX2_BH_EPS;
	float k = d < FX2_BH_MIN_DIST ? FX2_BH_NEAR_STEP : step / d;
	Fx2Vec3 v = {dx * k, dy * k, k * dz + (d < FX2_BH_MIN_DIST ? 0.0f : 1.0f)};
	uint64_t out[4];
	if (wake) { uint64_t w[2] = {handle[0], handle[1]}; fx_native(FX2_N_WAKE, w, 2, out); } /* 0x6c598 */
	uint64_t a[4] = {handle[0], handle[1], fx_xy(v.x, v.y), fx_float(v.z)};                  /* 0x6c5de */
	fx_native(FX2_N_VELOCITY, a, 4, out);
	return v;
}

static void bh_ring(const float pos[3], const float target[3]) /* FUN_0016b112 */
{
	float dx = pos[0] - target[0], dy = pos[1] - target[1];
	float d = __builtin_sqrtf(dx * dx + dy * dy) + FX2_BH_EPS;
	float x = dx / d * 0.8f + pos[0], y = dy / d * 0.8f + pos[1];  /* rodata 0xd3708 */
	/* 0x6b17c: slots 2..5 come from vmovups of rodata 0xd39d4 (= integer 10) and zeros; slot 6 = 1 (0x6b181) */
	uint64_t a[8] = {fx_xy(x, y), fx_float(pos[2] - 1.0f), 10, 0, 0, 0, 1, 0};
	uint64_t out[4];
	fx_native(FX2_N_BH_EFFECT, a, 8, out);
}

int fx2_bh_frame(Fx2Hole* h, float step, const float origin[2], const uint64_t excl[3])
{
	int pulls = 0, first = 1, budget = FX2_BH_BUDGET;
	uint64_t objs[FX2_BH_SLOTS];
	for (int i = 0; i < FX2_BH_SLOTS; ++i) {                          /* 0x13831f.c:962-974 */
		uint64_t o = (h->cache[i][0] | h->cache[i][1]) ? fx_entity_from_handle(h->cache[i]) : 0;
		if (!fx2_bh_eligible(o, h->target, excl)) { h->cache[i][0] = h->cache[i][1] = 0; o = 0; }
		objs[i] = o;
	}
	for (int n = 0; n < FX2_BH_SLOTS && budget; ++n) {                /* 0x13831f.c:975-1010 */
		uint32_t idx = h->cursor++ % FX2_BH_SLOTS;
		uint64_t o = objs[idx];
		if (!o) continue;
		float pos[3];
		fx2_bh_d2(o, h->target, pos);
		--budget;
		if (rd8(o + 0x30) == 3) {
			uint64_t q[3] = {h->cache[idx][0], h->cache[idx][1], 3}, out[4] = {0, 0, 0, 0};
			fx_native(FX2_N_IN_VEHICLE, q, 3, out);
			if (out[0] | out[1]) { h->cache[idx][0] = h->cache[idx][1] = 0; continue; } /* FUN_0016e7f8 */
			uint64_t hq[2] = {h->cache[idx][0], h->cache[idx][1]};
			fx_native(FX2_N_PED_FLAG, hq, 2, out);
			if (out[0] & 1) { fx2_bh_force(h, step, hq, pos, 0); ++pulls; continue; }
			if (first) {
				float dx = pos[0] - origin[0], dy = pos[1] - origin[1];
				if (dx * dx + dy * dy <= FX2_BH_RING_D2) continue; /* first stays 1 */
				bh_ring(pos, h->target);
			}
			first = 0;
		} else {
			fx2_bh_force(h, step, h->cache[idx], pos, 1);
			++pulls;
		}
	}
	return pulls;
}

/* ===================== Pinball: hit contract of 0x13831f -> FUN_0016e954 ===================== */
int fx2_ped_object_flag(uint64_t ped_obj)
{
	uint64_t cls = call1(FX2_F_PED_CLASS, rd32(ped_obj + 0x9c));
	if (!cls) return 0;
	uint64_t rec = rd64(cls + 0x30);
	if (!rec) return 0;
	uint8_t tab = rd8(FX2_G_PED_CLASS_TAB);
	for (int i = 0; i < 6; ++i) {
		uint8_t b = rd8(rec + 0x18 + (uint64_t)tab * 6 + i);
		if (b == 0x1e) continue;
		uint64_t slot = rd64(rec + 0xa0 + (uint64_t)b * 8);
		return slot ? (rd32(slot + 0x5ac) >> 1) & 1 : 0;
	}
	return 0;
}

int fx2_pinball_hit(struct LrSwap* s, const uint64_t player[2], const uint64_t hit[2], int forcefield, int pinball,
		    uint32_t tick)
{
	uint64_t q[3] = {hit[0], hit[1], 1}, out[4] = {0, 0, 0, 0};
	fx_native(FX2_N_COORDS, q, 3, out);                              /* FUN_0016af25 */
	if (!fx_entity_from_handle(hit)) return 0;
	FxVec3 p = fx_vec3(out);
	float pos[3] = {p.x, p.y, p.z};
	uint64_t lp = gptr(FX2_G_LOCAL_PED);
	lr_swap_begin(s, player, pos, forcefield, pinball, tick, lp != 0, lp ? fx2_ped_object_flag(lp) : 0);
	return 1;
}

/* ===================== Blood & gore: roster 0x155dd0, FUN_0016cac7 / FUN_0016cb0b / FUN_0015c0bb ===================== */
int fx2_decal_valid(const Fx2Blood* b, int i)
{
	const Fx2BloodEntry* e = &b->roster[i];
	uint64_t o = (e->handle[0] | e->handle[1]) ? fx_entity_from_handle(e->handle) : 0;
	return o && o == e->obj && (int32_t)rd32(o + 0x9c) == e->id;
}

void fx2_decal_set(const Fx2Blood* b, int i, int clear)
{
	const Fx2BloodEntry* e = &b->roster[i];
	for (int k = 0; k < 3; ++k) {
		uint64_t a[4] = {e->handle[0], e->handle[1], fx2_blood_bones[k], clear ? 1u : (uint64_t)((e->bones >> k) & 1u)};
		uint64_t out[4];
		fx_native(FX2_N_BLOOD_SET, a, 4, out);
	}
}

void fx2_blood_release_all(Fx2Blood* b)
{
	for (int i = 0; i < FX2_BLOOD_SLOTS; ++i) {
		if (!b->roster[i].obj) continue;
		if (fx2_decal_valid(b, i)) fx2_decal_set(b, i, 0);
		b->roster[i].obj = 0;
	}
}

int fx2_blood_expire(Fx2Blood* b, const float player[2])
{
	int budget = FX2_BLOOD_BUDGET;
	for (int n = 0; n < FX2_BLOOD_SLOTS && budget; ++n) {
		uint32_t s = b->cursor++ & 31u;
		Fx2BloodEntry* e = &b->roster[s];
		if (!e->obj) continue;
		if (fx2_decal_valid(b, (int)s)) {
			float p[3];
			obj_pos(e->obj, p);
			float dx = p[0] - player[0], dy = p[1] - player[1];
			if (dx * dx + dy * dy <= FX2_BLOOD_EXPIRE_D2) {
				--budget;
				uint64_t a[4] = {e->handle[0], e->handle[1], FX2_BLOOD_DECAL_SLOT, 0}, out[4];
				fx_native(FX2_N_DECAL_A, a, 2, out);               /* 0x34bb7 */
				fx_native(FX2_N_DECAL_B, a, 4, out);               /* 0x34bca */
				continue;
			}
			fx2_decal_set(b, (int)s, 0);
		}
		e->obj = 0;
	}
	int owned = 0;
	for (int i = 0; i < FX2_BLOOD_SLOTS; ++i) owned += b->roster[i].obj != 0;
	return owned;
}

static int pool_room(uint64_t g) { uint64_t p = gptr(g); return p && rd32(p + 0x10) + 0x200u < rd32(p + 0xc); } /* FUN_0015c1d8 */

int fx2_obj_handle(uint64_t obj, uint64_t out[2], int* budget)
{
	out[0] = out[1] = 0;
	if (!obj || !rd64(obj + 0x20)) return 0;
	uint64_t a[3] = {obj, (uint64_t)(uintptr_t)out, 0};
	fx_call(FX2_F_OBJ_HANDLE, a, 3);                                  /* 0x5c0e2 */
	if (out[0] | out[1]) return 1;
	if (*budget <= 0 || !pool_room(FX2_G_POOL_ROOM_A) || !pool_room(FX2_G_POOL_ROOM_B)) return 0;
	if (rd8(obj + 0x30) == 3 && !call1(FX2_F_PED_OK_A, rd32(obj + 0x9c))) return 0;
	--*budget;
	a[2] = 1;
	fx_call(FX2_F_OBJ_HANDLE, a, 3);                                  /* 0x5c13f */
	return (out[0] | out[1]) != 0;
}

int fx2_blood_produce(Fx2Blood* b, int mode, const float c[3])
{
	if (mode != 1 && mode != 2) return 0;
	float limit = mode == 1 ? FX2_BLOOD_RANGE_M1 : FX2_BLOOD_RANGE_M2;
	uint64_t local = gptr(FX2_G_LOCAL_PED), cls = gptr(FX2_G_BLOOD_CLASS);
	int slot = -1, budget = 1;
	if (mode == 1) {
		for (int i = 0; i < FX2_BLOOD_SLOTS && slot < 0; ++i) if (!b->roster[i].obj) slot = i;
		if (slot < 0) return 0;                                       /* roster full */
	}
	for (int i = 0; i < FX2_BLOOD_SCAN; ++i) {
		uint64_t o = i ? pool_entry(FX2_G_PED_POOL, (uint32_t)i - 1) : local;
		if (!o || rd8(o + 0x30) != 3 || (i && o == local)) continue;
		float p[3];
		obj_pos(o, p);
		float dx = p[0] - c[0], dz = p[2] - c[2], dy = p[1] - c[1];
		if (dz * dz + dx * dx + dy * dy > limit) continue;
		uint32_t id = rd32(o + 0x9c);
		if (!ped_ok(o)) continue;
		if (mode == 2 && !(cls && (uint8_t)(rd8(cls + (id & 0x1ffffu)) - 5) < 2)) continue;
		int fresh = 1;
		for (int k = 0; mode == 1 && k < FX2_BLOOD_SLOTS && fresh; ++k)
			if (b->roster[k].obj == o) fresh = (uint32_t)b->roster[k].id != id;
		for (int k = 0; mode == 2 && k < FX2_BLOOD_RING && fresh; ++k) fresh = (uint32_t)b->ring[k] != id;
		if (fresh) {
			uint64_t h[2];
			if (fx2_obj_handle(o, h, &budget)) {
				uint64_t out[4];
				if (mode == 2) {
					uint64_t a[2] = {h[0], h[1]};
					fx_native(FX2_N_BLOOD_WIPE, a, 2, out);            /* 0x35057 */
					uint32_t r = b->ring_pos++ & 0x3fu;
					b->ring[r] = (int32_t)id;
					return 1;
				}
				Fx2BloodEntry* e = &b->roster[slot];
				e->obj = o; e->id = (int32_t)id; e->handle[0] = h[0]; e->handle[1] = h[1]; e->bones = 0;
				for (int k = 0; k < 3; ++k) {
					uint64_t a[3] = {h[0], h[1], fx2_blood_bones[k]};
					fx_native(FX2_N_BLOOD_BONE, a, 3, out);            /* 0x350c8 */
					e->bones |= (uint8_t)((out[0] & 1u) << k);
				}
				fx2_decal_set(b, slot, 1);
				return 1;
			}
			if (budget == 0) return 0;
		}
	}
	return 0;
}

/* ===================== Fly UFO ===================== */
const char* fx2_ufo_blocker(void)
{
	return "spawn/flight state machine 0x5900..0x6abc not transcribed: states 1..4 of word 0x1465f8 call 0x5c598 (heli "
	       "search), 0x5d01a (asset/model request, hash 0x0fe0916fd0a26a71), 0x5cdff, 0x5c645, 0x5b90e, 0x631de, "
	       "0x62e10, 0x632e4, 0x625f7, 0x62565, 0x62fda, 0x62365 and the plain call 0x71dd370 at 0x60e6, none read; "
	       "only the teardown FUN_00164827 is built";
}

static uint64_t resolve(const uint64_t h[2]) { return (h[0] | h[1]) ? fx_entity_from_handle(h) : 0; }

/* FUN_00164b40(&prop, 4): delete the prop when it is a type 4 object and not the player ped */
static void ufo_delete_prop(uint64_t h[2])
{
	uint64_t o = resolve(h);
	if (o && rd8(o + 0x30) == 4 && o != gptr(FX2_G_LOCAL_PED)) call1(FX2_F_DELETE_OBJECT, o); /* FUN_0015e85c */
	h[0] = h[1] = 0;
}

/* FUN_00164925(veh, handle, 1): release a vehicle the UFO took over */
static void ufo_release_vehicle(uint64_t veh)
{
	uint64_t a[3] = {0xeab6f10u, 0, 0};
	fx_call(0x401050u, a, 1);                                         /* 0x6495e */
	uint64_t vt = rd64(veh);
	uint64_t v[4] = {veh, 2, 1, 0};
	fx_call((uintptr_t)rd64(vt + 0x1e8), v, 4);                       /* 0x64973: virtual call, slot 0x1e8 */
	uint64_t rec = call1(0x8493b0u, rd32(veh + 0x9c));                /* 0x6497f */
	if (rec && rd32(rec + 0x54)) { uint64_t c[4] = {veh, 0, 0, 0}; fx_call(0xc24f40u, c, 4); }
	fx_call(0x401000u, a, 1);                                         /* 0x649a1: tail */
}

/* FUN_0016395b(slot, player): 1 = slot cleared (vehicle deleted or nothing there), 0 = player sits in it */
static int ufo_drop_vehicle(uint64_t slot[2], const uint64_t player[2])
{
	uint64_t o = resolve(slot);
	uint64_t q[3] = {player[0], player[1], 3}, out[4] = {0, 0, 0, 0};
	fx_native(FX2_N_IN_VEHICLE, q, 3, out);
	if (o && rd8(o + 0x30) == 2) {
		if (o == resolve(out)) return 0;
		call1(FX2_F_DELETE_VEHICLE, o);                              /* 0x639c3 */
	}
	slot[0] = slot[1] = 0;
	return 1;
}

void fx2_ufo_teardown(Fx2Ufo* u, const uint64_t player[2])
{
	uint64_t prop = resolve(u->prop), veh = resolve(u->vehicle);
	u->latch = 0;
	if (prop) {                                                       /* 0x6486e via 0x64a6c */
		uint64_t a[4], out[4];
		lr_ufo_detach_args(u->prop, a);
		fx_native(FX2_N_UFO_DETACH, a, 4, out);
	}
	lr_ufo_forget(u->table, u->prop);                                 /* FUN_00164b04 */
	ufo_delete_prop(u->prop);                                         /* FUN_00164b40(.., 4) */
	if (veh && rd8(veh + 0x30) == 2) ufo_release_vehicle(veh);       /* 0x64839..0x6484c */
	if (!ufo_drop_vehicle(u->vehicle, player)) {                      /* the player sits in it: remember it */
		ufo_drop_vehicle(u->saved_vehicle, player);
		u->saved_vehicle[0] = u->vehicle[0]; u->saved_vehicle[1] = u->vehicle[1];
	}
	u->prop[0] = u->prop[1] = u->pair2[0] = u->pair2[1] = 0; /* 0x246618..0x246630 */
	u->vehicle[0] = u->vehicle[1] = 0;
	u->word_600 = 0;
	u->state = 0; u->state_frame = 0; u->active = 0;
}

const char* fx2_row_blocker(int row)
{
	switch (row) {
	case FX2_NO_GRAVITY:
		return "random force loop 0x130dca.c:1478-1535 not built (FUN_00164185 random, FUN_00168a26); table, mark/restore, eviction and the ped/vehicle/object pool scans are";
	case FX2_BH:
	case FX2_BH_STR:
		return "";
	case FX2_BH_AIM:
		return "";
	case FX2_PINBALL:
		return "hit-source state machine 0x13831f.c:1240-1350 (target 0x2591e0 / 0x2591b0, FUN_0016e906) not built; the swap contract with the hit position and ped flag is";
	case FX2_BLOOD:
		return "";
	case FX2_UFO:
		return fx2_ufo_blocker();
	default:
		return 0;
	}
}
