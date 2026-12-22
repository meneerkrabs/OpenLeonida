/* Host driver for src/abilities_more.c: fake game memory behind fx_read*, fx_call and fx_entity_from_handle, the
 * recording tests/fx_host_stub.c behind fx_native. Prints `tag|...` lines that tests/test_abilities_more.py asserts. */
#include <stdio.h>
#include <string.h>
#include "abilities_more.h"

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
FxPair fx_call_pair(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return (FxPair){0, 0}; }
uint64_t fx_call_tail20(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return 0; }
uint64_t fx_call_tail60(uintptr_t f, const uint64_t* a, int n) { (void)f; (void)a; (void)n; return 0; }
int fx_ray(float ax, float ay, float az, float bx, float by, float bz, const uint64_t* ig, uint32_t fl, float* hp)
{ (void)ax; (void)ay; (void)az; (void)bx; (void)by; (void)bz; (void)ig; (void)fl; (void)hp; return 0; }

#define OBJ(i) (HEAP + 0x2000ull + 0x200ull * (i))
static int live[64];
uintptr_t fx_entity_from_handle(const uint64_t* h)
{
	if (!h || h[1] != 1 || h[0] < OBJ(0) || h[0] >= OBJ(64) || ((h[0] - OBJ(0)) % 0x200)) return 0;
	return live[(h[0] - OBJ(0)) / 0x200] ? (uintptr_t)h[0] : 0;
}
static FxEntity H(int i) { return (FxEntity){{OBJ(i), 1}}; }
static int fxc_n; static uint64_t fxc_fn[32], fxc_a0[32]; static uint64_t layout_ret = 1;
uint64_t fx_call(uintptr_t fn, const uint64_t* a, int n)
{
	if (fxc_n < 32) { fxc_fn[fxc_n] = fn; fxc_a0[fxc_n++] = n ? a[0] : 0; }
	if (fn == 0xc962f0) { FxEntity* out = (FxEntity*)(uintptr_t)a[1]; *out = (FxEntity){{a[0], 1}}; return 0; }
	if (fn == 0x422430) return layout_ret;
	if (fn == 0x4226d0 || fn == 0x2cd14d0) return 1;
	return 0;
}
static void rule(uintptr_t h, uint64_t o0, uint64_t o1) { int i = fx_host_rules++; fx_host_rule_handler[i] = h; fx_host_rule_result[i][0] = o0; fx_host_rule_result[i][1] = o1; fx_host_rule_result[i][2] = fx_host_rule_result[i][3] = 0; }
static void reset(void) { fx_host_reset(); memset(heap, 0, sizeof heap); nglob = 0; memset(live, 0, sizeof live); fxc_n = 0; layout_ret = 1; }
static void dump(const char* tag, int from)
{
	for (int i = from; i < fx_host_count; ++i) {
		FxHostCall* c = &fx_host_calls[i];
		printf("%s|%llx|%d", tag, (unsigned long long)c->handler, c->slots);
		for (int k = 0; k < c->slots && k < 12; ++k) printf("|%llx", (unsigned long long)c->args[k]);
		printf("\n");
	}
}

int main(void)
{
	/* ---- tint ---- */
	for (int w = -1; w <= 6; ++w) {
		uint64_t a[5]; reset();
		int n = am_tint_args(7, w, 0, 0, a);
		printf("tint|%d|%d|%llx|%llx|%llx|%llx|%llx\n", w, n, (unsigned long long)a[0], (unsigned long long)a[1], (unsigned long long)a[2], (unsigned long long)a[3], (unsigned long long)a[4]);
	}
	{ uint64_t a[5]; printf("tint_h0|%d\n", am_tint_args(0, 1, 0, 0, a)); }
	for (uint32_t t = 0; t <= 360; t += 15) { uint32_t c[3]; am_tint_rgb(6, t, 0, c); printf("rainbow|%u|%u|%u|%u\n", t, c[0], c[1], c[2]); }
	{ uint32_t c[3]; am_tint_rgb(6, 360, 1, c); printf("rainbow2|%u|%u|%u\n", c[0], c[1], c[2]); }
	{
		reset(); int32_t h[28]; for (int i = 0; i < 28; ++i) h[i] = i < 3 ? 100 + i : 0;
		printf("rb_tick|%d|%d|%d|%d\n", am_tint_rainbow_tick(h, 6, 3, 0), am_tint_rainbow_tick(h, 6, 4, 0), am_tint_rainbow_tick(h, 6, 6, 1), am_tint_rainbow_tick(h, 5, 6, 0));
		dump("rb_call", 0);
	}

	/* ---- vehicle valid / ghost vehicle ---- */
	{
		reset();
		live[1] = live[2] = 1;
		w32(OBJ(1) + 0x30, 2); w64(OBJ(1) + 0x38, 0x20000040ull); w32(OBJ(1) + 0x9c, 5);
		w32(OBJ(2) + 0x30, 3); w64(OBJ(2) + 0x38, 0x20000040ull);
		printf("vv|%d|%d|%d", am_vehicle_valid(OBJ(1)), am_vehicle_valid(OBJ(2)), am_vehicle_valid(0));
		layout_ret = 0;
		printf("|%d\n", am_vehicle_valid(OBJ(1)));
		layout_ret = 1;
		w64(OBJ(1) + 0x38, 0x20000041ull);
		printf("vv_unaligned|%d\n", am_vehicle_valid(OBJ(1)));
		w64(OBJ(1) + 0x38, 0x20000040ull);
		rule(0x6eeeb50, OBJ(1), 1);
		FxEntity v; int ok = am_ghost_vehicle(H(2), &v);
		printf("gv|%d|%llx\n", ok, (unsigned long long)v.slot[0]);
		live[2] = 1;
		reset(); live[1] = live[2] = 1; w32(OBJ(1) + 0x30, 2); w64(OBJ(1) + 0x38, 0x20000040ull); rule(0x6eeeb50, OBJ(1), 1);
		fx_host_count = 0; ok = am_ghost_vehicle(H(2), &v);
		printf("gv2|%d|%llx\n", ok, (unsigned long long)v.slot[0]); dump("gv_call", 0);
	}
	/* ---- ghost tick: tint follows a started group ---- */
	{
		reset(); live[1] = live[2] = 1;
		rule(0x6f50510, 0x55, 0);    /* looped start returns handle 0x55 */
		rule(0x70d25f0, 1, 0);       /* assets ready */
		rule(0x6f69dd0, 3, 0);       /* bone index */
		LrGhost g; memset(&g, 0, sizeof g);
		fx_host_count = 0;
		am_ghost_tick(&g, H(1), 1, 0, 0, 100, 2, 1, 0);
		int tints = 0;
		for (int i = 0; i < fx_host_count; ++i) tints += fx_host_calls[i].handler == 0x6f4f140;
		printf("gt|%d|%d\n", tints, g.ped.h[0]);
	}

	/* ---- superman pose ---- */
	{
		reset(); live[1] = 1;
		AmSuper s = {0, 0, 0};
		int r = am_superman_pose(&s, H(1), 1);
		printf("sp_start|%d|%d|%d\n", r, s.state, s.clip); dump("sp_start_c", 0);
		fx_host_count = 0; s.frames = 2;
		rule(0x70d1940, 0, 0); /* dict not loaded */
		r = am_superman_pose(&s, H(1), 1); printf("sp_wait|%d|%d\n", r, fx_host_count);
		s.frames = 3; fx_host_count = 0; r = am_superman_pose(&s, H(1), 1); printf("sp_off_period|%d|%d\n", r, fx_host_count);
		fx_host_rules = 0; rule(0x70d1940, 1, 0); rule(0x6f63630, 0, 0);
		/* registry: alias table and map absent -> lookup 0 -> no clip */
		s.frames = 17; fx_host_count = 0; r = am_superman_pose(&s, H(1), 1);
		printf("sp_noreg|%d|%d\n", r, s.clip);
		/* with a clip already chosen and the context room present */
		s.clip = 0x1234; setg(0xdc27100, OBJ(10)); w32(OBJ(10) + 0x10, 10); w32(OBJ(10) + 0xc, 1000);
		fx_host_count = 0; r = am_superman_pose(&s, H(1), 1);
		printf("sp_play|%d|%d\n", r, s.state); dump("sp_play_c", 0);
		/* switch off with no vehicle: clears tasks and releases the dictionary */
		fx_host_count = 0; rule(0x6eeeb50, 0, 0);
		r = am_superman_pose(&s, H(1), 0); printf("sp_off|%d|%d\n", r, s.state); dump("sp_off_c", 0);
		fx_host_count = 0; r = am_superman_pose(&s, H(1), 0); printf("sp_off_idle|%d|%d\n", r, fx_host_count);
	}
	/* ---- registry reads ---- */
	{
		reset();
		setg(0xea3df00, 0); setg(0xeab7a18, 4); setg(0xeab7a10, HEAP + 0x100); setg(0xeab7a00, HEAP + 0x200);
		setg(0xeab79c0, HEAP + 0x300); setg(0xeab79c8, 8); setg(0xeab79cc, 4); setg(0xeab79e0, HEAP + 0x400);
		uint32_t id = 0x7acdb4fa;
		/* bucket = id % 4 */
		w32(HEAP + 0x100 + 4 * (id % 4), 0);              /* keys[bucket] = entry index 0 */
		w32(HEAP + 0x200 + 0, id); w32(HEAP + 0x200 + 4, 2); w32(HEAP + 0x200 + 8, 0xffffffffu); /* entry: id, value 2, next -1 */
		heap[0x400] = 0x04;                               /* bit for index 2 */
		w64(HEAP + 0x300 + 8 * 2, HEAP + 0x1000);
		printf("reg|%llx\n", (unsigned long long)am_registry_lookup(id));
		printf("reg_missing|%llx\n", (unsigned long long)am_registry_lookup(id + 1));
		w64(HEAP + 0x1000 + 0x48, HEAP + 0x1100); w32(HEAP + 0x1000 + 0x50, 1);
		w64(HEAP + 0x1100, HEAP + 0x1200);
		w32(HEAP + 0x1200, 0x11); w64(HEAP + 0x1200 + 0x10, HEAP + 0x1220); w32(HEAP + 0x1220, 0x44e21c90u); w64(HEAP + 0x1220 + 0x10, 0);
		uint32_t b[4] = {0};
		int count = am_registry_collect(HEAP + 0x1000, b, 4);
		printf("collect|%d|%x\n", count, b[0]);
		printf("has|%d|%d\n", am_registry_has(HEAP + 0x1000, 0x44e21c90u), am_registry_has(HEAP + 0x1000, 0x99));
	}

	/* ---- punch pieces ---- */
	{
		reset();
		for (uint32_t w = 0; w < 4; ++w) {
			uint32_t id[4] = {0, 0x5595784fu, 0xa2719263u, 0xa856495au};
			(void)id; (void)w;
		}
		reset();
		setg(0xe0dbcb0, OBJ(20)); wf(OBJ(20) + 0x50, 3.0f); wf(OBJ(20) + 0x54, 4.0f);
		float d[2] = {0, 0}; int ok = am_player_dir(d);
		printf("dir|%d|%g|%g\n", ok, d[0], d[1]);
		wf(OBJ(20) + 0x50, 0.001f); wf(OBJ(20) + 0x54, 0.0f); ok = am_player_dir(d); printf("dir_slow|%d\n", ok);
		uint64_t arch = HEAP + 0x3000; live[3] = 1;
		w64(OBJ(3) + 0x20, arch); w64(arch + 0x60, am_punch_excluded_models[4]);
		printf("excl|%d", am_punch_excluded(OBJ(3))); w64(arch + 0x60, 0x1234); printf("|%d\n", am_punch_excluded(OBJ(3)));
	}
	{
		/* vehicle pool scan: pool at 0xdc27180, 3 vehicles */
		reset();
		uint64_t pool = HEAP + 0x1000, slots = HEAP + 0x1200, base = HEAP + 0x4000;
		setg(0xdc27180, pool); w64(pool, base); w64(pool + 0x20, slots); w32(pool + 8, 0x200); w32(pool + 0xc, 3);
		float me[3] = {0, 0, 0}, fwd[2] = {1, 0};
		for (int i = 0; i < 3; ++i) {
			w32(slots + 4 * i, 0x1ffff);
			uint64_t o = base + 0x200ull * i;
			w32(o + 0x30, 2);
			w32(o + 0x7c, 0); wf(o + 0x70, i == 0 ? 3.0f : i == 1 ? 2.0f : -3.0f); wf(o + 0x74, 0.0f); wf(o + 0x78, i == 2 ? 0.0f : 1.0f);
			w64(o + 0x20, HEAP + 0x3000 + 0x40 * i); w64(HEAP + 0x3000 + 0x40 * i + 0x60, 0x77);
		}
		uint64_t best = am_punch_scan(me, fwd, 0);
		printf("scan|%llx\n", (unsigned long long)(best - base));
		best = am_punch_scan(me, fwd, base + 0x200); /* skip the nearer one */
		printf("scan_skip|%llx\n", (unsigned long long)(best - base));
		w64(HEAP + 0x3000 + 0x40 * 0 + 0x60, am_punch_excluded_models[0]);
		best = am_punch_scan(me, fwd, base + 0x200);
		printf("scan_excl|%llx\n", (unsigned long long)best);
		float behind[2] = {-1, 0};
		printf("scan_behind|%llx\n", (unsigned long long)(am_punch_scan(me, behind, 0) ? 1 : 0));
	}
	{
		reset(); FxEntity p = H(1); live[1] = 1;
		rule(0x717d7e0, 0, 0);
		printf("melee_fist|%d\n", am_weapon_is_melee(p));
		fx_host_count = 0; am_weapon_is_melee(p); dump("melee_c", 0);
	}

	/* ---- punch tick: ped consumer, super punch ---- */
	{
		reset(); live[1] = live[5] = 1;
		setg(0xe0dbcb0, OBJ(20));
		AmPunch st; am_punch_reset(&st);
		LrSwap sw; memset(&sw, 0, sizeof sw);
		AmPunchIn in; memset(&in, 0, sizeof in);
		in.player = H(1); in.super_punch = 1; in.slider = 3; in.tick = 100; in.swap = &sw;
		in.me[0] = 0; in.me[1] = 0; in.me[2] = 0;
		rule(0x7046ca0, OBJ(5), 1);   /* last hit entity */
		rule(0x6f5d3f0, 100, 0);      /* health 100 */
		rule(0x6f5d2e0, 0x41200000ull | ((uint64_t)0 << 32), 0); /* coords x=10, y=0 */
		rule(0x717d7e0, 0, 0);        /* bare fists */
		am_punch_tick(&st, &in);
		printf("pt1|%d|%d|%u\n", st.ped_hp0, st.ped_phase, st.ped_stamp);
		fx_host_rules = 0; rule(0x7046ca0, OBJ(5), 1); rule(0x6f5d3f0, 60, 0); rule(0x6f5d2e0, 0x41200000ull, 0); rule(0x717d7e0, 0, 0);
		rule(0x70374d0, 0, 0);
		in.tick = 101; fx_host_count = 0;
		am_punch_tick(&st, &in);
		printf("pt2|%d|%d|%u\n", st.ped_hp0, st.ped_phase, st.ped_start); dump("pt2_c", 0);
		in.tick = 102; fx_host_count = 0; am_punch_tick(&st, &in);
		printf("pt3|%d\n", st.ped_phase); dump("pt3_c", 0);
		in.tick = 110; fx_host_count = 0; in.in_vehicle = 1; am_punch_tick(&st, &in);
		printf("pt_veh|%llx|%d\n", (unsigned long long)st.ped_h[0], fx_host_count);
	}
	printf("end\n");
	return 0;
}
