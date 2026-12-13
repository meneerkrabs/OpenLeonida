/* Host test for src/fx_scan.c: the pure ped and vehicle pool scans behind fx_nearby_peds/fx_nearby_vehicles, on
 * synthetic pools with the same memory layout the menu already reads (hook_esp.inc esp_tick, nearveh.c). */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/fx_scan.h"

#define N 8
#define STRIDE 0x100
static _Alignas(16) uint8_t obj[N][STRIDE];
static uint32_t flags[N];
static int dummy_model;

static void put_f(uint8_t* o, int off, float v) { memcpy(o + off, &v, 4); }
static void put_i16(uint8_t* o, int off, int16_t v) { memcpy(o + off, &v, 2); }
/* a ped: model pointer at +0x20, position at +0x70 (matrix row 3), x/y sectors at +0x7c/+0x7e */
static void ped(int i, uint32_t flag, int model, float x, float y, float z, int16_t cx, int16_t cy)
{
	memset(obj[i], 0, STRIDE);
	flags[i] = flag;
	void* m = model ? &dummy_model : 0;
	memcpy(obj[i] + 0x20, &m, sizeof m);
	put_f(obj[i], 0x70, x); put_f(obj[i], 0x74, y); put_f(obj[i], 0x78, z);
	put_i16(obj[i], 0x7c, cx); put_i16(obj[i], 0x7e, cy);
}
static void veh(int i, uint32_t flag, uint8_t type, float x, float y, float z, int16_t cx, int16_t cy, int16_t cz)
{
	memset(obj[i], 0, STRIDE);
	flags[i] = flag;
	obj[i][0x30] = type;
	put_f(obj[i], 0x70, x); put_f(obj[i], 0x74, y); put_f(obj[i], 0x78, z);
	put_i16(obj[i], 0x7c, cx); put_i16(obj[i], 0x7e, cy); put_i16(obj[i], 0x80, cz);
}
static int near(float a, float b) { return fabsf(a - b) < 1e-3f; }

static void test_peds(void)
{
	FxPool pool = {(uintptr_t)obj, STRIDE, N, {0, 0}, (uintptr_t)flags};
	/* 0 = the player at (100, 200, 10). Sector words: 3*32 + 4 = 100, 6*32 + 8 = 200. */
	ped(0, 0x1ffff, 1, 4, 8, 10, 3, 6);
	ped(1, 0x1ffff, 1, 130, 200, 10, 0, 0);          /* 30 m */
	ped(2, 0x1ffff, 1, 100, 205, 10, 0, 0);          /* 5 m */
	ped(3, 0x0ffff, 1, 100, 201, 10, 0, 0);          /* slot not live: one of the 17 bits is clear */
	ped(4, 0xfffe0000u, 1, 100, 201, 10, 0, 0);      /* slot not live: only the high bits set */
	ped(5, 0xabc1ffffu, 1, 100, 200, 22, 0, 0);      /* 12 m straight up: distance is 3-D, high flag bits ignored */
	ped(6, 0x1ffff, 0, 100, 201, 10, 0, 0);          /* no model pointer: skipped like esp_tick does */
	ped(7, 0x1ffff, 1, 4, 8 + 20, 10, 3, 6);         /* 20 m, through the sector words */
	float origin[3];
	assert(fx_scan_ped_origin(obj[0], origin) == 1);
	assert(near(origin[0], 100) && near(origin[1], 200) && near(origin[2], 10));
	assert(fx_scan_ped_origin(0, origin) == 0);

	FxScanHit out[FX_SCAN_MAX];
	int n = fx_scan_peds(&pool, obj[0], origin, 50.0f, out, FX_SCAN_MAX);
	assert(n == 4);
	assert(out[0].object == (uintptr_t)obj[2] && near(out[0].dist2, 25));
	assert(out[1].object == (uintptr_t)obj[5] && near(out[1].dist2, 144));
	assert(out[2].object == (uintptr_t)obj[7] && near(out[2].dist2, 400));
	assert(out[3].object == (uintptr_t)obj[1] && near(out[3].dist2, 900));
	assert(near(out[2].x, 100) && near(out[2].y, 220) && near(out[2].z, 10));
	/* radius is inclusive and filters */
	assert(fx_scan_peds(&pool, obj[0], origin, 12.0f, out, FX_SCAN_MAX) == 2);
	assert(fx_scan_peds(&pool, obj[0], origin, 11.9f, out, FX_SCAN_MAX) == 1);
	assert(fx_scan_peds(&pool, obj[0], origin, 4.9f, out, FX_SCAN_MAX) == 0);
	/* cap at max keeps the nearest ones, whatever the pool order */
	FxScanHit two[2];
	assert(fx_scan_peds(&pool, obj[0], origin, 50.0f, two, 2) == 2);
	assert(two[0].object == (uintptr_t)obj[2] && two[1].object == (uintptr_t)obj[5]);
	/* without a ped to skip, the player's own object is the nearest hit */
	n = fx_scan_peds(&pool, 0, origin, 50.0f, out, FX_SCAN_MAX);
	assert(n == 5 && out[0].object == (uintptr_t)obj[0] && out[0].dist2 == 0);
	/* max above the module limit is clamped, not trusted */
	assert(fx_scan_peds(&pool, obj[0], origin, 50.0f, out, 100000) == 4);

	/* nothing to read, nothing read */
	assert(fx_scan_peds(0, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_peds(&pool, obj[0], 0, 50.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_peds(&pool, obj[0], origin, 50.0f, 0, FX_SCAN_MAX) == 0);
	assert(fx_scan_peds(&pool, obj[0], origin, 50.0f, out, 0) == 0);
	assert(fx_scan_peds(&pool, obj[0], origin, 50.0f, out, -3) == 0);
	assert(fx_scan_peds(&pool, obj[0], origin, 0.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_peds(&pool, obj[0], origin, -5.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_peds(&pool, obj[0], origin, NAN, out, FX_SCAN_MAX) == 0);
	FxPool bad = pool; bad.entries = 0;
	assert(fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.flags = 0;
	assert(fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.stride = 0;
	assert(fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	/* capacity bound copied from esp_tick: 1..0xfff, anything else is not walked at all */
	bad = pool; bad.count = 0;
	assert(fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.count = 0x1000;
	assert(fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.count = 0xffffffffu;
	assert(fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX) == 0);
	/* a NaN position never passes the radius test */
	ped(2, 0x1ffff, 1, NAN, 205, 10, 0, 0);
	n = fx_scan_peds(&pool, obj[0], origin, 50.0f, out, FX_SCAN_MAX);
	assert(n == 3 && out[0].object == (uintptr_t)obj[5]);
	/* the count is honoured: with count 2 only slot 1 is seen */
	bad = pool; bad.count = 2;
	n = fx_scan_peds(&bad, obj[0], origin, 50.0f, out, FX_SCAN_MAX);
	assert(n == 1 && out[0].object == (uintptr_t)obj[1]);
}

static void test_vehicles(void)
{
	FxPool pool = {(uintptr_t)obj, STRIDE, N, {0, 0}, (uintptr_t)flags};
	float px = 100.0f, py = -200.0f;
	veh(0, 0x1ffff, 2, 90, -200, 5, 0, 0, 0);            /* 10 m */
	veh(1, 0x1ffff, 2, 130, -200, 5, 0, 0, 0);           /* 30 m */
	veh(2, 0x1ffff, 2, 101, -201, 5, 0, 0, 0);           /* ~1.4 m */
	veh(3, 0x1ffff, 0, 100, -203, 5, 0, 0, 0);           /* type byte is not 2 */
	veh(4, 0, 2, 100, -203, 5, 0, 0, 0);                 /* free slot */
	veh(5, 0x2001ffffu, 2, 4, 8, 5, 3, -7, 1);           /* 3*32+4 = 100, -7*32+8 = -216: 16 m; z 5 + 32 */
	veh(6, 0x1fffe, 2, 100, -203, 5, 0, 0, 0);           /* one of the 17 bits clear */
	veh(7, 0x1ffff, 2, 100, -200, 900, 0, 0, 0);         /* 0 m horizontally, far above: horizontal distance */
	FxScanHit out[FX_SCAN_MAX];
	int n = fx_scan_vehicles(&pool, 0, px, py, 100.0f, out, FX_SCAN_MAX);
	assert(n == 5);
	assert(out[0].object == (uintptr_t)obj[7] && out[0].dist2 == 0);
	assert(out[1].object == (uintptr_t)obj[2] && near(out[1].dist2, 2));
	assert(out[2].object == (uintptr_t)obj[0] && near(out[2].dist2, 100));
	assert(out[3].object == (uintptr_t)obj[5] && near(out[3].dist2, 256));
	assert(near(out[3].x, 100) && near(out[3].y, -216) && near(out[3].z, 37));
	assert(out[4].object == (uintptr_t)obj[1] && near(out[4].dist2, 900));
	/* the skip object (nearveh.c: the vehicle the player sits in) is left out */
	n = fx_scan_vehicles(&pool, obj[7], px, py, 100.0f, out, FX_SCAN_MAX);
	assert(n == 4 && out[0].object == (uintptr_t)obj[2]);
	/* radius, inclusive */
	assert(fx_scan_vehicles(&pool, obj[7], px, py, 10.0f, out, FX_SCAN_MAX) == 2);
	assert(fx_scan_vehicles(&pool, obj[7], px, py, 9.9f, out, FX_SCAN_MAX) == 1);
	/* cap keeps the nearest */
	FxScanHit one[1];
	assert(fx_scan_vehicles(&pool, obj[7], px, py, 100.0f, one, 1) == 1 && one[0].object == (uintptr_t)obj[2]);
	assert(fx_scan_vehicles(&pool, 0, px, py, 100.0f, out, 100000) == 5);

	assert(fx_scan_vehicles(0, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_vehicles(&(FxPool){0}, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_vehicles(&pool, 0, px, py, 100.0f, 0, FX_SCAN_MAX) == 0);
	assert(fx_scan_vehicles(&pool, 0, px, py, 100.0f, out, 0) == 0);
	assert(fx_scan_vehicles(&pool, 0, px, py, -1.0f, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_vehicles(&pool, 0, px, py, NAN, out, FX_SCAN_MAX) == 0);
	assert(fx_scan_vehicles(&pool, 0, NAN, py, 100.0f, out, FX_SCAN_MAX) == 0);
	FxPool bad = pool; bad.entries = 0;
	assert(fx_scan_vehicles(&bad, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.flags = 0;
	assert(fx_scan_vehicles(&bad, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.stride = 0;
	assert(fx_scan_vehicles(&bad, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
	/* capacity bound copied from hook_vehicle.inc: more than 4096 slots is not walked */
	bad = pool; bad.count = 4097;
	assert(fx_scan_vehicles(&bad, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
	bad = pool; bad.count = 0xffffffffu;
	assert(fx_scan_vehicles(&bad, 0, px, py, 100.0f, out, FX_SCAN_MAX) == 0);
}

/* more live entities than FX_SCAN_MAX: still sorted, still the nearest FX_SCAN_MAX */
static void test_many(void)
{
	enum { M = 200 };
	static _Alignas(16) uint8_t big[M][0x90];
	static uint32_t bf[M];
	FxPool pool = {(uintptr_t)big, 0x90, M, {0, 0}, (uintptr_t)bf};
	for (int i = 0; i < M; ++i) {
		bf[i] = 0x1ffff;
		big[i][0x30] = 2;
		void* m = &dummy_model;
		memcpy(big[i] + 0x20, &m, sizeof m);
		put_f(big[i], 0x70, (float)((i * 37) % M) + 1.0f); /* a permutation of 1..M metres */
	}
	const float origin[3] = {0, 0, 0};
	FxScanHit out[FX_SCAN_MAX];
	assert(fx_scan_peds(&pool, 0, origin, 1000.0f, out, FX_SCAN_MAX) == FX_SCAN_MAX);
	for (int i = 0; i < FX_SCAN_MAX; ++i) assert(near(out[i].x, (float)(i + 1)));
	assert(fx_scan_vehicles(&pool, 0, 0, 0, 1000.0f, out, FX_SCAN_MAX) == FX_SCAN_MAX);
	for (int i = 0; i < FX_SCAN_MAX; ++i) assert(near(out[i].x, (float)(i + 1)));
}

int main(void)
{
	test_peds();
	test_vehicles();
	test_many();
	puts("fx scan ok");
	return 0;
}
