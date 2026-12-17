/* Bodyguard vehicle building blocks, see bodyguard_veh.h. .text offsets are menu-ELF addresses. */
#include "bodyguard_veh.h"
#include "bodyguard_more.h"

static int ptr_ok(uint64_t p) { return (p & 7u) == 0 && p >= 0x10000u && p < 0x800000000000ull; }
static uintptr_t gptr(uintptr_t a) { uint64_t v = fx_read64(a); return ptr_ok(v) ? (uintptr_t)v : 0; } /* FUN_0015b09c */
static int is_zero(FxEntity e) { return !(e.slot[0] | e.slot[1]); }
static uintptr_t obj_of(FxEntity e) { return is_zero(e) ? 0 : fx_entity_from_handle(e.slot); }         /* FUN_0015bae8 */
static float f_of(uint32_t u) { float f; __builtin_memcpy(&f, &u, 4); return f; }

/* FUN_0015b90e: angle of (a, b) measured from the b axis, polynomial form (.text 0x5b90e..0x5b9ce).
 * Constants: rodata 0xd3620, 0xd3a90, 0xd3a68, 0xd3930, 0xd3934, 0xd3938 (poly), 0xd383c (pi/2), 0xd39ec (pi). */
float bv_atan2(float a, float b)
{
	float aa = a < 0 ? -a : a, ab = b < 0 ? -b : b;
	float hi = aa > ab ? aa : ab, lo = aa < ab ? aa : ab; /* vmaxss / vminss */
	if (hi == 0.0f) return 0.0f;
	float t = lo / hi, s = t * t;
	float p = f_of(0xbc400a47u);
	p = __builtin_fmaf(s, p, f_of(0x3d57ab02u));
	p = __builtin_fmaf(s, p, f_of(0xbdee745bu));
	p = __builtin_fmaf(s, p, f_of(0x3e463042u));
	p = __builtin_fmaf(s, p, f_of(0xbeaa4da0u));
	p = __builtin_fmaf(s, p, f_of(0x3f7ffe82u));
	float r = t * p;
	if (ab < aa) r = f_of(0x3fc90fdbu) - r; /* pi/2 - r */
	if (b < 0) r = f_of(0x40490fdbu) - r;   /* pi - r */
	if (a < 0) r = -r;
	return r;
}

/* ---- FUN_0015cca6 ---- */
int bv_waypoint(float out[2])
{
	uintptr_t ctx = gptr(BV_A_WAYPOINT_CTX);
	if (!ctx || (fx_read32(ctx + 0x14a) & 0xffu) != 0) return 0;
	out[0] = f_of(fx_read32(ctx + 0xd0));
	out[1] = f_of(fx_read32(ctx + 0xd4));
	return 1;
}

/* ---- FUN_0015e9d9 ---- */
int bv_ground(float x, float y, float probe_z, float *out_z)
{
	volatile float z = 0.0f;
	uint64_t a[4] = {fx_xy(x, y), fx_float(probe_z), 1, (uint64_t)(uintptr_t)&z}, out[4] = {0, 0, 0, 0};
	fx_native(BV_N_GROUND, a, 4, out); /* 0x5ea1e: 4 slots, status = out[0] */
	if (out_z) *out_z = z;
	return (int32_t)out[0];
}

/* ---- FUN_0019b396: p[0..1] = waypoint xy; p[2] = ground z, else the fallback's z (param_2 + 8) ---- */
int bv_waypoint_z(float p[3], const float fallback[3], int *toast)
{
	float xy[2];
	if (toast) *toast = 0;
	if (!bv_waypoint(xy)) { if (toast) *toast = 1; return 0; }
	p[0] = xy[0];
	p[1] = xy[1];
	float z = 0.0f;
	if (bv_ground(xy[0], xy[1], BV_PROBE_Z, &z) != 2) z = fallback[2]; /* 0x9b3d3: param_2 + 8 */
	p[2] = z;
	return 1;
}

/* ---- FUN_0019bc68 ---- */
int bv_local_forward(float fwd[2])
{
	uintptr_t ped = gptr(BV_A_LOCAL_PED);
	if (!ped) return 0;
	fwd[0] = f_of(fx_read32(ped + 0x50));
	fwd[1] = f_of(fx_read32(ped + 0x54));
	return 1;
}

void bv_queue_reset(BvQueue *q) { __builtin_memset(q, 0, sizeof *q); }

void bv_queue_place(BvQueue *q, float dist, float z_off, const float fwd[2], const float pos[3], int found, float gz)
{
	q->pos[0] = __builtin_fmaf(fwd[0], dist, pos[0]);  /* vfmadd231ss */
	q->pos[1] = __builtin_fmaf(fwd[1], dist, pos[1]);
	float z = pos[2] + BV_Z_BASE;
	if (found) z = gz + BV_Z_GROUND;
	q->pos[2] = z + z_off;
	q->heading = bv_atan2(-fwd[0], fwd[1]);            /* 0x9bd65..0x9bd73 */
}

int bv_slot_release(BvQueue *q, int slot, FxEntity player)
{
	int released = 0;
	if (slot < 0 || slot >= BV_VEH_SLOTS) return 0;
	FxEntity h = {{q->slot_h[slot][0], q->slot_h[slot][1]}};
	uintptr_t o = obj_of(h);
	uint64_t a[3] = {player.slot[0], player.slot[1], 0}, out[4] = {0, 0, 0, 0};
	fx_native(BV_N_VEHICLE_OF, a, 3, out); /* FUN_0016395b: the player's vehicle */
	int blocked = 0;
	if (o && (fx_read32(o + 0x30) & 0xffu) == 2) {
		FxEntity pv = {{out[0], out[1]}};
		if (o == obj_of(pv)) blocked = 1; /* the player sits in it: keep it */
		else { uint64_t d[1] = {o}; fx_call(BV_F_DELETE_VEHICLE, d, 1); }
	}
	if (!blocked) { q->slot_h[slot][0] = q->slot_h[slot][1] = 0; released = 1; }
	if (released) q->release_mask &= ~(1u << slot); else q->release_mask |= 1u << slot;
	return released;
}

int bv_queue_request(BvQueue *q, float dist, float z_off, uint64_t model, int slot, FxEntity player, const float pos[3],
                     const float fwd[2])
{
	uintptr_t ped = gptr(BV_A_LOCAL_PED);
	if (!ped || q->state != 0 || slot < 0 || slot >= BV_VEH_SLOTS) return 0; /* 0x9bcb4 */
	if (!bv_slot_release(q, slot, player)) return 0;                            /* 0x9bcc0 */
	float gz = 0.0f;
	int found = bv_ground(__builtin_fmaf(fwd[0], dist, pos[0]), __builtin_fmaf(fwd[1], dist, pos[1]),
	                      pos[2] + BV_Z_PROBE, &gz) == 2;
	bv_queue_place(q, dist, z_off, fwd, pos, found, gz);
	q->state = 1;
	q->delete_after = 0;
	q->timer = 0;
	q->slot = slot;
	q->model = model;
	q->slot_mask = (q->slot_mask & ~(1u << slot)) | ((model == BV_HELI_HASH ? 1u : 0u) << slot); /* 0x1842a0 */
	uint64_t m[2] = {model, 0};
	fx_native(BV_N_MODEL_REQUEST, m, 2, 0); /* thunk_FUN_00169ff0(0x6cd1e10, model, 0, 0, 0, 2) */
	return 1;
}

void bv_veh_request_block(const BvQueue *q, uint8_t b[0xb0])
{
	__builtin_memset(b, 0, 0xb0);
	uint32_t minus1 = 0xffffffffu, three = 0x40400000u, x, y, z, h;
	__builtin_memcpy(&x, &q->pos[0], 4); __builtin_memcpy(&y, &q->pos[1], 4);
	__builtin_memcpy(&z, &q->pos[2], 4); __builtin_memcpy(&h, &q->heading, 4);
	__builtin_memcpy(b + 0x00, &q->model, 8);
	__builtin_memcpy(b + 0x1c, &minus1, 4);
	__builtin_memcpy(b + 0x20, &x, 4); __builtin_memcpy(b + 0x24, &y, 4);
	__builtin_memcpy(b + 0x28, &z, 4); __builtin_memcpy(b + 0x30, &h, 4);
	b[0x3a] = 1; b[0x45] = 1;
	__builtin_memcpy(b + 0x54, &three, 4);
}

/* .text 0x4426e..0x44b9b (FUN_0013e60e lines 3763..3825). */
BvTick bv_queue_tick(BvQueue *q, int slow_timers)
{
	BvTick r = {0, {{0, 0}}, 0};
	if (q->state == 0) return r;
	uintptr_t pool = gptr(BV_VEH_POOL);
	uintptr_t slots = pool ? (uintptr_t)fx_read64(pool + 0x20) : 0;
	uint32_t count = pool ? fx_read32(pool + 0xc) : 0;
	if (!pool || count > BV_VEH_SNAP_MAX || !slots || (q->state == 1 && q->delete_after)) { r.giveup = 1; goto fail; }
	if ((uint32_t)++q->timer > (slow_timers ? BV_REQ_GIVEUP_TICKS_SLOW : BV_REQ_GIVEUP_TICKS)) { r.giveup = 1; goto fail; }
	if (q->state == 1) {
		for (uint32_t i = 0; i < count; ++i) q->snap[i] = fx_read32(slots + 4u * i); /* memcpy(&0x282e28, slots, count*4) */
		uint8_t req[0xb0], res[0x60];
		uint32_t status = 0;
		bv_veh_request_block(q, req);
		__builtin_memset(res, 0, sizeof res);
		uint64_t a[3] = {(uint64_t)(uintptr_t)req, (uint64_t)(uintptr_t)res, (uint64_t)(uintptr_t)&status};
		int rv = (int)fx_call(BV_F_VEH_REQUEST, a, 3); /* 0x44b65 */
		if (status == 1) return r;                      /* still working */
		if (rv == -1 || status != 5) { r.giveup = 1; goto fail; }
		q->state = 2;
		q->timer = 0;
		return r;
	}
	/* state 2: the first new vehicle of our model within 30 m of the spot */
	uintptr_t base = (uintptr_t)fx_read64(pool);
	uint32_t stride = fx_read32(pool + 8);
	for (uint32_t i = 0; i < count; ++i) {
		uint32_t u = fx_read32(slots + 4u * i);
		if ((~u & 0x1ffffu) || u == q->snap[i]) continue;
		uintptr_t o = base + (uintptr_t)stride * i;
		uintptr_t arch = (uintptr_t)fx_read64(o + 0x20);
		if (!arch || fx_read64(arch + 0x60) != q->model) continue;
		int16_t sx = (int16_t)fx_read32(o + 0x7c), sy = (int16_t)(fx_read32(o + 0x7c) >> 16);
		float dy = (BV_POS_SCALE * (float)sy + f_of(fx_read32(o + 0x74))) - q->pos[1];
		float dx = (BV_POS_SCALE * (float)sx + f_of(fx_read32(o + 0x70))) - q->pos[0];
		if (!(dx * dx + dy * dy <= BV_MATCH_R2)) continue;
		if (q->delete_after == 0) {
			FxEntity h = {{0, 0}};
			uint64_t a[3] = {o, (uintptr_t)&h, 0};
			fx_call(0xc962f0u, a, 3); /* FUN_0015ce1b */
			r.created = !is_zero(h);
			r.handle = h;
			if (r.created && q->slot >= 0 && q->slot < BV_VEH_SLOTS) {
				q->slot_h[q->slot][0] = h.slot[0];
				q->slot_h[q->slot][1] = h.slot[1];
			}
		} else {
			uint64_t d[1] = {o};
			fx_call(BV_F_DELETE_VEHICLE, d, 1); /* 0x3a: the vehicle was only wanted for the side effect */
		}
		goto done;
	}
	return r;
fail:
done:;
	/* FUN_0019efe0: release the model and go idle */
	{ uint64_t m[2] = {q->model, 0}; fx_native(BV_N_MODEL_RELEASE, m, 2, 0); }
	q->state = 0;
	return r;
}

/* ---- FUN_0015d082: registry model hash -> id ---- */
uint32_t bv_model_id(uint64_t hash)
{
	uint64_t buckets = fx_read32(BV_A_REG_COUNT);
	if (!buckets) return 0;
	uintptr_t e = 0xe961810u + (uintptr_t)((hash % buckets) * BV_REG_STRIDE) - 0x10u; /* 0xe961820 - 0x10 .. base of the entry */
	uintptr_t keys = (uintptr_t)fx_read64(e + 0x10), vals = (uintptr_t)fx_read64(e + 0x20);
	if (!keys || !vals) return 0;
	uint32_t n = fx_read32(e + 0xc), extra_n = fx_read32(e + 0x2c);
	uintptr_t extra = (uintptr_t)fx_read64(e + 0x30);
	uint32_t i = 0;
	for (;; ++i) {
		if (i == n) return 0;
		if (fx_read64(keys + 8u * i) == hash) break;
	}
	uint32_t v = fx_read32(vals + 4u * i);
	if (!extra) { v &= 0x3fffffu; return v == 0x3fffffu ? 0 : v; }
	for (uint32_t k = 0; k < extra_n; ++k)
		if (((fx_read32(extra + 4u * k) ^ v) & 0x3fffffu) == 0) { v &= 0x3fffffu; return v == 0x3fffffu ? 0 : v; }
	return 0;
}

/* ---- FUN_0015d11c ---- */
static uint8_t s_req[BV_REQ_SIZE] __attribute__((aligned(32)));

void bv_ped_request_block(uint8_t r[BV_REQ_SIZE], uint32_t model_id, const float pos[3], uintptr_t local_ped,
                          const uint32_t tail[3])
{
	__builtin_memset(r, 0, BV_REQ_SIZE);
	for (unsigned i = 0; i < 0x30; ++i) r[0x10 + i] = (uint8_t)(fx_read32(local_ped + 0x40 + (i & ~3u)) >> (8 * (i & 3u)));
	uint32_t x, y, z;
	__builtin_memcpy(&x, &pos[0], 4); __builtin_memcpy(&y, &pos[1], 4); __builtin_memcpy(&z, &pos[2], 4);
	__builtin_memcpy(r + 0x40, &x, 4); __builtin_memcpy(r + 0x44, &y, 4); __builtin_memcpy(r + 0x48, &z, 4);
	uint32_t w;
	w = 0xffffffffu;
	__builtin_memcpy(r + 0x78, &w, 4);                         /* qword 0xdffffffff: low dword 0xffffffff, */
	w = 0x0000000du; __builtin_memcpy(r + 0x7c, &w, 4);        /* high dword 0xd */
	__builtin_memcpy(r + 0x54, &tail[0], 4); __builtin_memcpy(r + 0x58, &tail[1], 4);
	__builtin_memcpy(r + 0x5c, &tail[2], 4);
	__builtin_memcpy(r + 0x0c, &model_id, 4);
	w = 0x10;        __builtin_memcpy(r + 0xa4, &w, 4);
	w = 0x1ffff;     __builtin_memcpy(r + 0x10c, &w, 4);
	w = 0x0001ffffu; __builtin_memcpy(r + 0x128, &w, 4);
	w = 0xffffffffu; __builtin_memcpy(r + 0x12c, &w, 4);
	static const uint8_t k4450[16] = {0xff, 0xff, 0x01, 0x00, 0, 0, 0, 0, 0xff, 0xff, 0x01, 0x00, 0xff, 0xff, 0xff, 0xff};
	__builtin_memcpy(r + 0x15c, k4450, 16);
	r[0x00] = 1; r[0x01] = 0;                          /* u16 1 */
	w = 7; __builtin_memcpy(r + 0x04, &w, 4);
	r[0x08] = 6; r[0x09] = 0;                          /* u16 6 */
	r[0x60] = 0; r[0x64] = 1; r[0x69] = 1;
}

uintptr_t bv_ped_create(uint32_t model_id, const float pos[3], uintptr_t local_ped, const uint32_t tail[3])
{
	bv_ped_request_block(s_req, model_id, pos, local_ped, tail);
	uint64_t a[1] = {(uint64_t)(uintptr_t)s_req};
	uintptr_t ped = (uintptr_t)fx_call(BV_F_PED_CREATE, a, 1);          /* 0x5d219 */
	if (ped) { uint64_t b[3] = {ped, 0, 0}; fx_call(BV_F_PED_INIT, b, 3); } /* 0x5d22f */
	uint64_t res = 0;
	__builtin_memcpy(&res, s_req + 0x130, 8);
	if (res) { uint64_t c[2] = {res, (uint64_t)(uintptr_t)(s_req + 0x130)}; fx_call(BV_F_RELEASE_A, c, 2); } /* 0x5d249 */
	uint64_t v = 0;
	__builtin_memcpy(&v, s_req + 0x110, 8);
	if (v >= 0x100001u && (v >> 0x27) == 0) { /* 0x5d252..0x5d26d: (*(*v + 0x10))(v) */
		uint64_t vt = fx_read64((uintptr_t)v);
		uint64_t d[1] = {v};
		fx_call((uintptr_t)fx_read64((uintptr_t)vt + 0x10), d, 1);
	}
	return ped;
}

/* ---- appearance prepare + start (FUN_0019bb8a .text 0x9bc05..0x9bc4a, same pair + 0x40 outgoing tail as funguns2) ---- */
#define BV_F_PED_PREPARE 0x02ec0430u /* plain function, .text 0x9bc0f: (model, 0) -> rax + edx */
#define BV_F_PED_START 0x01d07e80u   /* plain function, .text 0x9bc4a: (&result12, 0, 0x284290) + zero stack tail */
int bv_ped_prepare(uint64_t model, uint64_t result[2])
{
	uint64_t a[2] = {model, 0};
	FxPair p = fx_call_pair(BV_F_PED_PREPARE, a, 2);
	result[0] = p.rax;
	result[1] = p.rdx & 0xffffffffu;
	return (uint32_t)p.rax != 0; /* 0x9bc1e: testl eax */
}

void bv_ped_start(uint64_t result[2], void *scratch)
{
	uint64_t a[3] = {(uint64_t)(uintptr_t)result, 0, (uint64_t)(uintptr_t)scratch};
	(void)fx_call_tail60(BV_F_PED_START, a, 3);
}

static void ped_job_release(BvPedJob *job)
{
	if (!job->model) return;
	uint64_t r[1] = {(uintptr_t)job->prepared};
	fx_call(BV_F_PED_RELEASE, r, 1);
	uint64_t m[2] = {job->model, 0};
	fx_native(BV_N_MODEL_RELEASE, m, 2, 0);
	job->model = 0;
}

int bv_ped_job_begin(BvPedJob *job, uint64_t model)
{
	if (job->model || job->unresolved || !model) return 0;
	*job = (BvPedJob){0};
	uint64_t m[2] = {model, 0};
	fx_native(BV_N_MODEL_REQUEST, m, 2, 0);
	if (!bv_ped_prepare(model, job->prepared)) {
		fx_native(BV_N_MODEL_RELEASE, m, 2, 0);
		return 0;
	}
	job->model = model; /* ownership survives changes to the mutable prepared block */
	bv_ped_start(job->prepared, job->scratch);
	return 1;
}

int bv_ped_job_tick(BvPedJob *job, const float pos[3], uint32_t limit, FxEntity *out)
{
	if (!job->model) return 0;
	FxEntity h = {{0, 0}};
	if (!pos || !out) goto done;
	uint64_t a[2] = {job->prepared[0], (uint32_t)job->prepared[1]}, poll[4] = {0};
	fx_native(BV_N_PED_POLL, a, 2, poll);
	uint64_t b[2] = {job->model, 0}, ready[4] = {0};
	if (poll[0] & 1u) fx_native(BV_N_MODEL_LOADED, b, 2, ready);
	if (!(ready[0] & 1u)) {
		if (++job->ticks < limit) return 0;
		goto done;
	}
	uintptr_t me = gptr(BV_A_LOCAL_PED);
	uint32_t id = bv_model_id(job->model);
	if (!me || !id) goto done;
	uint32_t tail[3] = {(uint32_t)a[0], (uint32_t)(a[0] >> 32), (uint32_t)a[1]};
	uintptr_t ped = bv_ped_create(id, pos, me, tail);
	if (!ped || ped == me) goto done;
	uint64_t g[3] = {ped, (uintptr_t)&h, 0};
	fx_call(0xc962f0u, g, 3); /* FUN_0015ce1b */
	if (is_zero(h)) job->unresolved = 1; /* no verified raw-object retirement */
done:
	ped_job_release(job);
	if (is_zero(h)) return -1;
	*out = h;
	return 1;
}

/* ---- chauffeur ---- */
void bv_chauffeur_reset(BvChauffeur *c) { __builtin_memset(c, 0, sizeof *c); }

void bv_chauffeur_cancel(BvChauffeur *c, BvQueue *q)
{
	if (c->state == BV_CH_CAR && q->state) {
		uint64_t m[2] = {q->model, 0};
		fx_native(BV_N_MODEL_RELEASE, m, 2, 0);
		q->state = 0;
	}
	if (c->state == BV_CH_PED_WAIT) ped_job_release(&c->job);
	c->state = BV_CH_IDLE;
}

int bv_chauffeur_seat(FxEntity ped, FxEntity player, FxEntity car, int speed_choice)
{
	int n = 0;
	uint64_t a[5] = {ped.slot[0], ped.slot[1], car.slot[0], car.slot[1], (uint64_t)(int64_t)BV_CHAUFFEUR_SEAT};
	fx_native(BV_N_WARP, a, 5, 0); ++n;                                       /* FUN_0019effe, .text 0x9f029 */
	/* FUN_0015c99e(.., player, car, seat 0): FUN_0015eb86 = {player, 0x33, 1}, then FUN_0015ea6b = the warp native with the
	 * car handle. The 30-tick retry of FUN_001260c1 (words 0x2287a0..0x2287dc) and the fallback teleport FUN_0015c7c2 are
	 * not ported, so a refused warp is not retried. */
	uint64_t f[4] = {player.slot[0], player.slot[1], BV_PLAYER_FLAG_ID, 1};
	fx_native(BV_N_PLAYER_FLAG, f, 4, 0); ++n;
	uint64_t p[5] = {player.slot[0], player.slot[1], car.slot[0], car.slot[1], (uint64_t)(int64_t)BV_CHAUFFEUR_PASSENGER_SEAT};
	fx_native(BV_N_WARP, p, 5, 0); ++n;
	float w[3] = {0, 0, 0}, fallback[3] = {0, 0, 0};
	int toast, have = bv_waypoint_z(w, fallback, &toast);                     /* FUN_0019bec5: 0x5cca6 then 0x9b396 */
	uint64_t t[9];
	uintptr_t handler = 0;
	int slots = bm_chauffeur_task(ped, car, speed_choice, have, w[0], w[1], w[2], t, &handler);
	fx_native(handler, t, slots, 0);                                          /* 0x9bf99 (9 slots) / 0x9bfdb (7 slots) */
	return n + 1;
}

int bv_chauffeur_start(BvChauffeur *c, BvQueue *q, FxEntity player, const float pos[3], const float fwd[2],
                       FxEntity existing_ped, FxEntity existing_car, int speed_choice, int slow_timers, int *toast)
{
	float xy[2];
	(void)slow_timers;
	if (toast) *toast = 0;
	if (c->job.model || c->job.unresolved || (c->state != BV_CH_IDLE && c->state != BV_CH_DRIVE)) return 0;
	if (!bv_waypoint(xy)) { if (toast) *toast = 1; return 0; }            /* FUN_0019b396 toast */
	c->speed_choice = speed_choice;
	c->job.ticks = 0;
	uintptr_t car = obj_of(existing_car), ped = obj_of(existing_ped);
	if (car && ped && (fx_read32(car + 0x30) & 0xffu) == 2) { /* 0x3ee..: reuse */
		c->ped = existing_ped;
		bv_chauffeur_seat(existing_ped, player, existing_car, speed_choice);
		c->state = BV_CH_IDLE;
		return 2;
	}
	if (!bv_queue_request(q, BV_CHAUFFEUR_DIST, 0.0f, BV_CHAUFFEUR_CAR, 0, player, pos, fwd)) return 0;
	c->state = BV_CH_CAR;
	return 1;
}

int bv_chauffeur_tick(BvChauffeur *c, BvQueue *q, FxEntity player, int slow_timers, FxEntity *ped_out)
{
	uint32_t limit = slow_timers ? BV_CHAUFFEUR_GIVEUP_SLOW : BV_CHAUFFEUR_GIVEUP;
	FxEntity car = {{q->slot_h[0][0], q->slot_h[0][1]}};
	switch (c->state) {
	case BV_CH_IDLE: return 0;
	case BV_CH_CAR: {
		BvTick t = bv_queue_tick(q, slow_timers);
		if (q->state == 0 && !t.created) { c->state = BV_CH_IDLE; return -1; }
		if (!t.created) return 0;
		c->state = BV_CH_PED_REQUEST;
		return 0;
	}
	case BV_CH_PED_REQUEST:
		if (!bv_ped_job_begin(&c->job, BV_CHAUFFEUR_PED)) goto fail;
		c->state = BV_CH_PED_WAIT;
		return 0;
	case BV_CH_PED_WAIT: {
		/* A wait without an owned request can never produce a handle. */
		if (!c->job.model) {
			if (++c->job.ticks > limit) goto fail;
			return 0;
		}
		uintptr_t cobj = obj_of(car);
		if (!cobj) goto fail;
		int16_t sx = (int16_t)fx_read32(cobj + 0x7c), sy = (int16_t)(fx_read32(cobj + 0x7c) >> 16);
		float pos[3] = {BV_POS_SCALE * (float)sx + f_of(fx_read32(cobj + 0x70)),
		                BV_POS_SCALE * (float)sy + f_of(fx_read32(cobj + 0x74)),
		                f_of(fx_read32(cobj + 0x78)) + BV_CHAUFFEUR_PED_DZ};
		int rc = bv_ped_job_tick(&c->job, pos, limit + 1, &c->ped);
		if (!rc) return 0;
		if (rc < 0) goto fail;
		bv_chauffeur_seat(c->ped, player, car, c->speed_choice);
		c->state = BV_CH_DRIVE;
		if (ped_out) *ped_out = c->ped;
		return 1;
	}
	default: return 0;
	}
fail:
	ped_job_release(&c->job);
	c->state = BV_CH_IDLE;
	return -1;
}
