/* Host driver for src/bodyguard_veh.c. Prints `tag|...` lines asserted by tests/test_bodyguard_veh.py. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "bodyguard_veh.h"
#include "bodyguard_more.h"
#include "bodyguard_menu.h"
#include "bodyguard_effects.h"
#include "bodyguard_attack2.h"
#include "anim_effects.h"
#include "osk.h"
#include "globals.h"

/* seams of bodyguard_more.c, which supplies bm_chauffeur_task (the drive task builder is the real one) */
BodyguardState g_bodyguard; ModelState g_mdl; int32_t g_frame; int32_t g_bodyguardModel;
int ol_bodyguard_group_ready(void) { return 1; }
int ol_bodyguard_task_room(void) { return 1; }
int ol_bodyguard_ped_remove(FxEntity p) { (void)p; return 1; }
int ol_model_spawn_request(int m) { (void)m; return 1; }
int ol_model_spawn_take(FxEntity* o) { (void)o; return 0; }
int bodyguard_effects_busy(void) { return 0; }
int ba2_busy(void) { return 0; }
int anim_effects_play(FxEntity t, const char* d, const char* cl, int loop) { (void)t; (void)d; (void)cl; (void)loop; return 1; }
int anim_clip_resolve(uint32_t d, uint32_t* cl) { (void)d; (void)cl; return 1; }
int ol_osk_open(const char* t, const char* d) { (void)t; (void)d; return 1; }
int ol_osk_poll(char* o, unsigned cap) { (void)o; (void)cap; return 0; }
int32_t ol_osk_state_value(void) { return 1; }
int anim_effects_active(void) { return 0; }

typedef struct FxHostCall { uint64_t handler; int slots; uint64_t args[12]; } FxHostCall;
extern FxHostCall fx_host_calls[256];
extern int fx_host_count, fx_host_rules;
extern uint64_t fx_host_rule_handler[16], fx_host_rule_result[16][4];
void fx_host_reset(void);

#define HEAP 0x20000000ull
#define HEAP_SZ 0x40000
static uint8_t heap[HEAP_SZ];
static struct { uint64_t a, v; } glob[32]; static int nglob;
static uint8_t* at(uint64_t a, unsigned n) { return (a >= HEAP && a + n <= HEAP + HEAP_SZ) ? heap + (a - HEAP) : 0; }
static void setg(uint64_t a, uint64_t v) { for (int i = 0; i < nglob; ++i) if (glob[i].a == a) { glob[i].v = v; return; } glob[nglob].a = a; glob[nglob++].v = v; }
static void w32(uint64_t a, uint32_t v) { memcpy(at(a, 4), &v, 4); }
static void w64(uint64_t a, uint64_t v) { memcpy(at(a, 8), &v, 8); }
static void wf(uint64_t a, float v) { memcpy(at(a, 4), &v, 4); }
uint64_t fx_read64(uintptr_t a) { for (int i = 0; i < nglob; ++i) if (glob[i].a == a) return glob[i].v; uint64_t v = 0; uint8_t* p = at(a, 8); if (p) memcpy(&v, p, 8); return v; }
uint32_t fx_read32(uintptr_t a) { for (int i = 0; i < nglob; ++i) if (glob[i].a == a) return (uint32_t)glob[i].v; uint32_t v = 0; uint8_t* p = at(a, 4); if (p) memcpy(&v, p, 4); return v; }
void fx_write8(uintptr_t a, uint8_t v) { (void)a; (void)v; }
void fx_write16(uintptr_t a, uint16_t v) { (void)a; (void)v; }
void fx_write32(uintptr_t a, uint32_t v) { (void)a; (void)v; }
uint64_t fx_call10(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return 0; }
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ig, uint32_t fl, float* hp)
{ (void)ax; (void)ay; (void)az; (void)bx; (void)by; (void)bz; (void)ig; (void)fl; (void)hp; return 0; }

/* pair / tail60 recorded */
static uint64_t pair_rax, pair_rdx; static int pair_calls, tail_calls; static uint64_t pair_fn, tail_fn, tail_a[3];
FxPair fx_call_pair(uintptr_t f, const uint64_t* a, int n) { (void)a; (void)n; pair_fn = f; ++pair_calls; return (FxPair){pair_rax, pair_rdx}; }
uint64_t fx_call_tail20(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return 0; }
uint64_t fx_call_tail60(uintptr_t f, const uint64_t* a, int n) { tail_fn = f; ++tail_calls; for (int i = 0; i < 3 && i < n; ++i) tail_a[i] = a[i]; return 0; }

#define OBJ(i) (HEAP + 0x8000ull + 0x200ull * (i))
static int live[64];
uintptr_t fx_entity_from_handle(const uint64_t* h)
{
	if (!h || h[1] != 1 || h[0] < OBJ(0) || h[0] >= OBJ(64) || ((h[0] - OBJ(0)) % 0x200)) return 0;
	return live[(h[0] - OBJ(0)) / 0x200] ? (uintptr_t)h[0] : 0;
}
static FxEntity H(int i) { return (FxEntity){{OBJ(i), 1}}; }
static int fxc_n; static uint64_t fxc_fn[32], fxc_a[32][4]; static uint64_t status_out = 5; static uint64_t req_ret = 0, ped_ret = 0;
uint64_t fx_call(uintptr_t fn, const uint64_t* a, int n)
{
	if (fxc_n < 32) { fxc_fn[fxc_n] = fn; for (int i = 0; i < 4 && i < n; ++i) fxc_a[fxc_n][i] = a[i]; ++fxc_n; }
	if (fn == 0xc962f0) { FxEntity* out = (FxEntity*)(uintptr_t)a[1]; *out = (FxEntity){{a[0], 1}}; return 0; }
	if (fn == 0x71dd370) { *(uint32_t*)(uintptr_t)a[2] = (uint32_t)status_out; return req_ret; }
	if (fn == 0x57a8970) return ped_ret;
	return 0;
}
static void rule(uintptr_t h, uint64_t o0, uint64_t o1) { int i = fx_host_rules++; fx_host_rule_handler[i] = h; fx_host_rule_result[i][0] = o0; fx_host_rule_result[i][1] = o1; fx_host_rule_result[i][2] = fx_host_rule_result[i][3] = 0; }
static void reset(void) { fx_host_reset(); memset(heap, 0, sizeof heap); nglob = 0; memset(live, 0, sizeof live); fxc_n = 0; status_out = 5; req_ret = 0; ped_ret = 0; pair_calls = tail_calls = 0; }
static void dump(const char* tag, int from)
{
	for (int i = from; i < fx_host_count; ++i) {
		FxHostCall* c = &fx_host_calls[i];
		printf("%s|%llx|%d", tag, (unsigned long long)c->handler, c->slots);
		for (int k = 0; k < c->slots && k < 12; ++k) printf("|%llx", (unsigned long long)c->args[k]);
		printf("\n");
	}
}
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

int main(void)
{
	/* ---- heading ---- */
	{
		float pts[][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {3, 4}, {-3, -4}, {0, 0}};
		for (unsigned i = 0; i < sizeof pts / sizeof pts[0]; ++i)
			printf("atan2|%g|%g|%.5f|%.5f\n", pts[i][0], pts[i][1], bv_atan2(pts[i][0], pts[i][1]), atan2f(pts[i][0], pts[i][1]));
	}
	/* ---- waypoint ---- */
	{
		reset(); float xy[2] = {0, 0};
		printf("wp_none|%d\n", bv_waypoint(xy));
		setg(0xb392958, HEAP + 0x500); wf(HEAP + 0x500 + 0xd0, 123.5f); wf(HEAP + 0x500 + 0xd4, -45.25f);
		printf("wp|%d|%g|%g\n", bv_waypoint(xy), xy[0], xy[1]);
		heap[0x500 + 0x14a] = 1;
		printf("wp_unset|%d\n", bv_waypoint(xy));
		heap[0x500 + 0x14a] = 0;
		/* ground z: probe finds ground */
		float p[3] = {0, 0, 0}, fb[3] = {0, 0, 7.5f}; int toast = -1;
		rule(0x71739e0, 2, 0);
		fx_host_count = 0;
		int ok = bv_waypoint_z(p, fb, &toast);
		printf("wpz|%d|%d|%g|%g|%g\n", ok, toast, p[0], p[1], p[2]); dump("wpz_c", 0);
		fx_host_rules = 0; rule(0x71739e0, 0, 0);
		ok = bv_waypoint_z(p, fb, &toast);
		printf("wpz_nogr|%d|%g\n", ok, p[2]);
		heap[0x500 + 0x14a] = 1;
		ok = bv_waypoint_z(p, fb, &toast); printf("wpz_nowp|%d|%d\n", ok, toast);
	}
	/* ---- queue placement ---- */
	{
		BvQueue q; bv_queue_reset(&q);
		float fwd[2] = {0.0f, 1.0f}, pos[3] = {100.0f, 200.0f, 30.0f};
		bv_queue_place(&q, -35.0f, 0.0f, fwd, pos, 0, 0);
		printf("place_air|%g|%g|%g|%.5f\n", q.pos[0], q.pos[1], q.pos[2], q.heading);
		bv_queue_place(&q, -35.0f, 40.0f, fwd, pos, 1, 12.0f);
		printf("place_gr|%g|%g|%g|%.5f\n", q.pos[0], q.pos[1], q.pos[2], q.heading);
		float fwd2[2] = {1.0f, 0.0f};
		bv_queue_place(&q, -35.0f, 0.0f, fwd2, pos, 0, 0);
		printf("place_x|%g|%g|%.5f\n", q.pos[0], q.pos[1], q.heading);
	}
	/* ---- queue request / tick ---- */
	{
		reset(); BvQueue q; bv_queue_reset(&q);
		setg(0xe0dbcb0, OBJ(30)); wf(OBJ(30) + 0x50, 0.0f); wf(OBJ(30) + 0x54, 1.0f);
		float fwd[2]; bv_local_forward(fwd);
		float pos[3] = {100.0f, 200.0f, 30.0f};
		rule(0x71739e0, 0, 0);
		live[1] = 1; w32(OBJ(1) + 0x30, 2);
		int r = bv_queue_request(&q, -35.0f, 0.0f, 0x96ced66c211414edull, 1, H(1), pos, fwd);
		printf("rq|%d|%d|%d|%d|%x\n", r, q.state, q.slot, (int)q.timer, q.slot_mask); dump("rq_c", 0);
		fx_host_count = 0;
		r = bv_queue_request(&q, -35.0f, 0.0f, 0x96ced66c211414edull, 1, H(1), pos, fwd);
		printf("rq_busy|%d|%d\n", r, fx_host_count);
		/* heli lane sets the slot bit */
		BvQueue q2; bv_queue_reset(&q2); r = bv_queue_request(&q2, -35.0f, 40.0f, BV_HELI_HASH, 2, H(1), pos, fwd);
		printf("rq_heli|%d|%x|%g\n", r, q2.slot_mask, q2.pos[2]);
		uint8_t b[0xb0]; bv_veh_request_block(&q, b);
		printf("block|"); for (int i = 0; i < 0xb0; ++i) if (b[i]) printf("%x=%02x,", i, b[i]); printf("\n");
		/* pool: 2 slots; state 1 snapshots and issues the request, state 2 finds the new vehicle */
		uint64_t pool = HEAP + 0x1000, slots = HEAP + 0x1200, base = HEAP + 0x4000;
		setg(0xdc27180, pool); w64(pool, base); w64(pool + 0x20, slots); w32(pool + 8, 0x200); w32(pool + 0xc, 2);
		w32(slots, 0x1ffff);
		req_ret = 1; status_out = 1;
		BvTick t = bv_queue_tick(&q, 0);
		printf("qt1|%d|%d|%d\n", t.created, q.state, q.timer);
		status_out = 5;
		t = bv_queue_tick(&q, 0);
		printf("qt2|%d|%d\n", t.created, q.state);
		/* a new vehicle appears in slot 1, model matches and is within 30 m */
		w32(slots + 4, 0x1ffff);
		uint64_t o = base + 0x200;
		w64(o + 0x20, HEAP + 0x3000); w64(HEAP + 0x3000 + 0x60, 0x96ced66c211414edull);
		w32(o + 0x7c, 0); wf(o + 0x70, q.pos[0] + 3.0f); wf(o + 0x74, q.pos[1]);
		t = bv_queue_tick(&q, 0);
		printf("qt3|%d|%d|%llx|%llx\n", t.created, q.state, (unsigned long long)t.handle.slot[0] - base, (unsigned long long)q.slot_h[1][0] - base);
		/* too far away: no match */
		bv_queue_reset(&q); q.state = 2; q.model = 0x96ced66c211414edull; q.pos[0] = 0; q.pos[1] = 0; q.slot = 1; q.snap[1] = 0;
		wf(o + 0x70, 100.0f);
		t = bv_queue_tick(&q, 0); printf("qt_far|%d|%d|%d\n", t.created, q.state, q.timer);
		for (int i = 0; i < 0x4b0; ++i) t = bv_queue_tick(&q, 0);
		printf("qt_giveup|%d|%d\n", t.giveup, q.state);
	}
	/* ---- slot release ---- */
	{
		reset(); BvQueue q; bv_queue_reset(&q);
		live[1] = live[2] = 1; w32(OBJ(1) + 0x30, 2); w32(OBJ(2) + 0x30, 2);
		q.slot_h[0][0] = OBJ(2); q.slot_h[0][1] = 1;
		rule(0x6eeeb50, OBJ(1), 1);
		fxc_n = 0;
		printf("rel|%d|%d|%llx\n", bv_slot_release(&q, 0, H(3)), fxc_n, (unsigned long long)fxc_fn[0]);
		q.slot_h[0][0] = OBJ(1); q.slot_h[0][1] = 1;
		printf("rel_occupied|%d|%x\n", bv_slot_release(&q, 0, H(3)), q.release_mask);
	}
	/* ---- ped create ---- */
	{
		reset(); uint8_t r[BV_REQ_SIZE]; float pos[3] = {1.0f, 2.0f, 3.0f}; uint32_t tail[3] = {0x11, 0x22, 0x33};
		setg(0xe0dbcb0, OBJ(30));
		for (int i = 0; i < 0x30; ++i) heap[0x8000 + 0x200 * 30 + 0x40 + i] = (uint8_t)(i + 1);
		bv_ped_request_block(r, 0xabcd, pos, OBJ(30), tail);
		printf("preq|"); for (unsigned i = 0; i < BV_REQ_SIZE; ++i) if (r[i]) printf("%x=%02x,", i, r[i]); printf("\n");
		ped_ret = 0;
		uintptr_t ped = bv_ped_create(0xabcd, pos, OBJ(30), tail);
		printf("pcreate|%llx|%d|%llx\n", (unsigned long long)ped, fxc_n, (unsigned long long)fxc_fn[0]);
		ped_ret = OBJ(4); fxc_n = 0;
		ped = bv_ped_create(0xabcd, pos, OBJ(30), tail);
		printf("pcreate2|%llx|%d|%llx|%llx\n", (unsigned long long)(ped - OBJ(0)), fxc_n, (unsigned long long)fxc_fn[0], (unsigned long long)fxc_fn[1]);
		uint64_t res[2];
		pair_rax = 0x1234; pair_rdx = 0xffff00000007ull;
		printf("prep|%d|%llx|%llx|%llx\n", bv_ped_prepare(0x4c526f3bba2d8444ull, res), (unsigned long long)res[0], (unsigned long long)res[1], (unsigned long long)pair_fn);
		pair_rax = 0; printf("prep0|%d\n", bv_ped_prepare(0x4c526f3bba2d8444ull, res));
		char sc[16]; bv_ped_start(res, sc);
		printf("pstart|%llx|%d\n", (unsigned long long)tail_fn, tail_calls);
	}
	/* ---- model id ---- */
	{
		reset();
		setg(0xe961804, 7);
		uint64_t hash = 0x4c526f3bba2d8444ull;
		uint64_t e = 0xe961800ull + (hash % 7) * 0x58;
		w64(HEAP + 0x600, hash); w32(HEAP + 0x700, 0x7f1234u);
		setg(e + 0x10, HEAP + 0x600); setg(e + 0x20, HEAP + 0x700); setg(e + 0xc, 1); setg(e + 0x2c, 0); setg(e + 0x30, 0);
		printf("mid|%x\n", bv_model_id(hash));
		printf("mid_other|%x\n", bv_model_id(hash + 7));
		w32(HEAP + 0x700, 0x3fffffu); printf("mid_sentinel|%x\n", bv_model_id(hash));
		w32(HEAP + 0x700, 0x7f1234u); setg(e + 0x30, HEAP + 0x800); setg(e + 0x2c, 1); w32(HEAP + 0x800, 0x3f1234);
		printf("mid_extra|%x\n", bv_model_id(hash));
		w32(HEAP + 0x800, 0x9999); printf("mid_extra_miss|%x\n", bv_model_id(hash));
	}
	/* ---- chauffeur ---- */
	{
		reset(); BvQueue q; bv_queue_reset(&q); BvChauffeur ch; bv_chauffeur_reset(&ch);
		setg(0xe0dbcb0, OBJ(30)); wf(OBJ(30) + 0x50, 0.0f); wf(OBJ(30) + 0x54, 1.0f);
		float fwd[2]; bv_local_forward(fwd); float pos[3] = {100.0f, 200.0f, 30.0f};
		int toast = -1; FxEntity none = {{0, 0}};
		live[1] = 1; w32(OBJ(1) + 0x30, 3);
		int r = bv_chauffeur_start(&ch, &q, H(1), pos, fwd, none, none, 1, 0, &toast);
		printf("ch_nowp|%d|%d|%d\n", r, toast, ch.state);
		setg(0xb392958, HEAP + 0x500); wf(HEAP + 0x500 + 0xd0, 500.0f); wf(HEAP + 0x500 + 0xd4, 600.0f);
		rule(0x71739e0, 2, 0);
		fx_host_count = 0;
		r = bv_chauffeur_start(&ch, &q, H(1), pos, fwd, none, none, 1, 0, &toast);
		printf("ch_start|%d|%d|%d|%d|%llx\n", r, ch.state, q.state, q.slot, (unsigned long long)q.model); dump("ch_start_c", 0);
		/* car queue */
		uint64_t pool = HEAP + 0x1000, slots = HEAP + 0x1200, base = OBJ(40);
		setg(0xdc27180, pool); w64(pool, base); w64(pool + 0x20, slots); w32(pool + 8, 0x200); w32(pool + 0xc, 2);
		w32(slots, 0x1ffff); req_ret = 1; status_out = 5;
		FxEntity ped = {{0, 0}};
		int t = bv_chauffeur_tick(&ch, &q, H(1), 0, &ped); printf("ch_t1|%d|%d|%d\n", t, ch.state, q.state);
		w32(slots + 4, 0x1ffff); uint64_t o = base + 0x200; live[41] = 1;
		w64(o + 0x20, HEAP + 0x3000); w64(HEAP + 0x3000 + 0x60, BV_CHAUFFEUR_CAR); w32(o + 0x7c, 0);
		wf(o + 0x70, q.pos[0]); wf(o + 0x74, q.pos[1]); wf(o + 0x78, 31.0f);
		t = bv_chauffeur_tick(&ch, &q, H(1), 0, &ped); printf("ch_t2|%d|%d|%d\n", t, ch.state, q.state);
		pair_rax = 0x77; pair_rdx = 0x5; fx_host_count = 0;
		t = bv_chauffeur_tick(&ch, &q, H(1), 0, &ped); printf("ch_t3|%d|%d|%d|%d\n", t, ch.state, pair_calls, tail_calls); dump("ch_t3_c", 0);
		/* waiting for the ped: poll says not ready */
		t = bv_chauffeur_tick(&ch, &q, H(1), 0, &ped); printf("ch_t4|%d|%d\n", t, ch.state);
		fx_host_rules = 0; rule(0x6fadd30, 1, 0); rule(0x70d0cd0, 1, 0);
		/* model registry: id for the ped */
		uint64_t hash = BV_CHAUFFEUR_PED; uint64_t e = 0xe961800ull + (hash % 7) * 0x58;
		setg(0xe961804, 7); w64(HEAP + 0x600, hash); w32(HEAP + 0x700, 0x1234u);
		setg(e + 0x10, HEAP + 0x600); setg(e + 0x20, HEAP + 0x700); setg(e + 0xc, 1); setg(e + 0x2c, 0); setg(e + 0x30, 0);
		ped_ret = OBJ(7); live[7] = 1; w64(OBJ(7) + 0x20, 1); fx_host_count = 0; fxc_n = 0;
		t = bv_chauffeur_tick(&ch, &q, H(1), 0, &ped);
		printf("ch_t5|%d|%d|%llx|%llx\n", t, ch.state, (unsigned long long)(ped.slot[0] - OBJ(0)), (unsigned long long)ped.slot[1]); dump("ch_t5_c", 0);
		for (int i = 0; i < fxc_n; ++i) printf("ch_fxcall|%llx\n", (unsigned long long)fxc_fn[i]);
		/* give up: no ped ever arrives */
		reset(); bv_queue_reset(&q); bv_chauffeur_reset(&ch); ch.state = BV_CH_PED_WAIT; setg(0xe0dbcb0, OBJ(30));
		for (int i = 0; i < 0x4b1; ++i) t = bv_chauffeur_tick(&ch, &q, H(1), 0, &ped);
		printf("ch_giveup|%d|%d\n", t, ch.state);
		/* reuse existing */
		reset(); bv_queue_reset(&q); bv_chauffeur_reset(&ch); setg(0xe0dbcb0, OBJ(30));
		setg(0xb392958, HEAP + 0x500); wf(HEAP + 0x500 + 0xd0, 500.0f); wf(HEAP + 0x500 + 0xd4, 600.0f); rule(0x71739e0, 2, 0);
		live[2] = live[3] = 1; w32(OBJ(2) + 0x30, 2); w32(OBJ(3) + 0x30, 3);
		fx_host_count = 0; r = bv_chauffeur_start(&ch, &q, H(1), pos, fwd, H(3), H(2), 2, 0, &toast);
		printf("ch_reuse|%d\n", r); dump("ch_reuse_c", 0);
	}
	printf("end\n");
	return 0;
}
