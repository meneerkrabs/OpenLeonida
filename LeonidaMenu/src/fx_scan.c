/* Pure pool scans for the effect core (contract: fx_scan.h). Freestanding: no libc, no game address.
 * Nothing here is new knowledge about the game: each offset, mask and bound is copied from menu code that already
 * walks the same pools on the console, and says where it came from. */
#include "fx_scan.h"

/* Keep `out` sorted by dist2 and holding the nearest `max` so far.
 * Same insertion as hook_esp.inc esp_tick (nearest[]/distances[]) and nearveh.c nearveh_scan. */
static int fx_scan_insert(FxScanHit* out, int n, int max, const FxScanHit* hit)
{
	if (n == max && hit->dist2 >= out[n - 1].dist2) return n;
	int k = n < max ? n++ : max - 1;
	for (; k > 0 && out[k - 1].dist2 > hit->dist2; --k) out[k] = out[k - 1];
	out[k] = *hit;
	return n;
}

/* World position of a ped object.
 * hook_esp.inc esp_world_point(ped, 0, 0, 0): m = (float*)(ped + 0x40); x = int16(ped + 0x7c) * 32 + m[12],
 * y = int16(ped + 0x7e) * 32 + m[13], z = m[14]. m[12..14] are the floats at ped + 0x70/0x74/0x78.
 * (With a zero local offset the scale terms at +0x5c/+0x6c drop out, so they are not read here.) */
static void fx_scan_ped_point(const uint8_t* ped, float out[3])
{
	const float* m = (const float*)(ped + 0x40);           /* hook_esp.inc esp_world_point */
	out[0] = *(const int16_t*)(ped + 0x7c) * 32.0f + m[12]; /* hook_esp.inc esp_world_point */
	out[1] = *(const int16_t*)(ped + 0x7e) * 32.0f + m[13]; /* hook_esp.inc esp_world_point */
	out[2] = m[14];                                         /* hook_esp.inc esp_world_point: no sector term on z */
}

int fx_scan_ped_origin(const void* ped, float out[3])
{
	if (!ped || !out) return 0;
	fx_scan_ped_point((const uint8_t*)ped, out);
	return 1;
}

int fx_scan_peds(const FxPool* pool, const void* local, const float origin[3], float radius, FxScanHit* out, int max)
{
	int n = 0;
	if (!pool || !origin || !out || max <= 0 || !(radius > 0.0f)) return 0;
	if (max > FX_SCAN_MAX) max = FX_SCAN_MAX;
	/* hook_esp.inc esp_tick: capacity = *(uint32_t*)(pool + 0x0c); `if (capacity - 1 >= 0xfff) return;` */
	uint32_t capacity = pool->count;
	if (capacity - 1 >= 0xfff) return 0;
	/* hook_esp.inc esp_tick: base = *(uint8_t**)pool, stride = *(uint32_t*)(pool + 8),
	 * slots = *(uint32_t**)(pool + 0x20); a null base or slots array means no ped at all. */
	const uint8_t* base = (const uint8_t*)pool->entries;
	const uint32_t* slots = (const uint32_t*)pool->flags;
	uint32_t stride = pool->stride;
	if (!base || !slots || !stride) return 0; /* stride check: nearveh.c nearveh_scan */
	float r2 = radius * radius;
	for (uint32_t i = 0; i < capacity; ++i) {
		if (~slots[i] & 0x1ffff) continue; /* hook_esp.inc esp_tick: live slot test */
		const uint8_t* ped = base + (uintptr_t)stride * i; /* hook_esp.inc esp_tick */
		if ((const void*)ped == local) continue; /* hook_esp.inc esp_tick: `if (ped == local) continue;` */
		/* hook_esp.inc esp_tick: model = *(uint8_t**)(ped + 0x20); a ped without a model is skipped.
		 * (The ESP's own options, human-only and hide-dead, are not applied: effects get every live ped.) */
		if (!*(const uint8_t* const*)(ped + 0x20)) continue;
		float p[3];
		fx_scan_ped_point(ped, p);
		/* hook_esp.inc esp_tick: 3-D squared distance against range * range */
		float x = p[0] - origin[0], y = p[1] - origin[1], z = p[2] - origin[2];
		FxScanHit hit = {(uintptr_t)ped, p[0], p[1], p[2], x * x + y * y + z * z};
		if (!(hit.dist2 <= r2)) continue; /* written so that a NaN distance is rejected */
		n = fx_scan_insert(out, n, max, &hit);
	}
	return n;
}

int fx_scan_vehicles(const FxPool* pool, const void* skip, float px, float py, float radius, FxScanHit* out, int max)
{
	int n = 0;
	/* nearveh.c nearveh_scan: `!pool || !pool->count || !pool->entries || !pool->flags || !pool->stride` */
	if (!pool || !pool->count || !pool->entries || !pool->flags || !pool->stride) return 0;
	if (!out || max <= 0 || !(radius > 0.0f)) return 0;
	if (max > FX_SCAN_MAX) max = FX_SCAN_MAX;
	/* hook_vehicle.inc (vehicle spawner tick): `if (count <= 4096 && flags)` before it walks this pool */
	if (pool->count > 4096) return 0;
	float r2 = radius * radius;
	for (uint32_t i = 0; i < pool->count; ++i) {
		/* nearveh.c nearveh_scan / teleport.c warp case 9: slot in use */
		if ((*(const uint32_t*)(pool->flags + (uintptr_t)i * 4) & 0x1ffff) != 0x1ffff) continue;
		uintptr_t object = pool->entries + (uintptr_t)pool->stride * i; /* nearveh.c nearveh_scan */
		/* nearveh.c nearveh_scan: `(const void*)object == current || *(uint8_t*)(object + 0x30) != 2` */
		if ((const void*)object == skip || *(const uint8_t*)(object + 0x30) != 2) continue;
		const float* p = (const float*)(object + 0x70);        /* nearveh.c nearveh_scan */
		const int16_t* cell = (const int16_t*)(object + 0x7c); /* nearveh.c nearveh_scan */
		FxScanHit hit;
		hit.object = object;
		hit.x = p[0] + cell[0] * 32.0f; /* nearveh.c nearveh_scan */
		hit.y = p[1] + cell[1] * 32.0f; /* nearveh.c nearveh_scan */
		hit.z = p[2] + cell[2] * 32.0f; /* nearveh.c nearveh_scan (reported only, not part of the distance) */
		/* nearveh.c nearveh_scan: horizontal squared distance */
		float dx = hit.x - px, dy = hit.y - py;
		hit.dist2 = dx * dx + dy * dy;
		if (!(hit.dist2 <= r2)) continue; /* written so that a NaN distance is rejected */
		n = fx_scan_insert(out, n, max, &hit);
	}
	return n;
}
