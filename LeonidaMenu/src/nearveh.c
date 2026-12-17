/* Teleport > Nearby vehicles (contract: nearveh.h). Freestanding: no libc. */
#include "nearveh.h"
#include "tp_move.h"
#include "tp_safety.h"
#include <stddef.h>

static int g_count;
static NearVeh g_list[NEARVEH_MAX];
static bool g_ready, pending_rescan;
static unsigned scan_sequence;
static char scan_status[40];

int nearveh_scan(const OlVehPool* pool, const void* current, float px, float py, int min_m, NearVeh* out, int max)
{
	int n = 0;
	if (!tp_pointer((uintptr_t)pool, sizeof *pool) || !tp_coord(px) || !tp_coord(py) || max <= 0 || !out) return 0;
	if (!tp_pool(pool->entries, pool->stride, pool->count, pool->flags)) return 0;
	if (max > NEARVEH_MAX) max = NEARVEH_MAX;
	for (uint32_t i = 0; i < pool->count; ++i) {
		if ((*(const uint32_t*)(pool->flags + (uintptr_t)i * 4) & 0x1ffff) != 0x1ffff) continue;
		uintptr_t object = pool->entries + (uintptr_t)pool->stride * i;
		if ((const void*)object == current || *(const uint8_t*)(object + 0x30) != 2) continue;
		const float* p = (const float*)(object + 0x70);
		const int16_t* cell = (const int16_t*)(object + 0x7c);
		NearVeh v;
		v.object = object;
		v.model = *(const uint32_t*)(object + 0x9c);
		v.x = p[0] + cell[0] * 32.0f;
		v.y = p[1] + cell[1] * 32.0f;
		v.z = p[2] + cell[2] * 32.0f;
		if (!tp_position(v.x, v.y, v.z)) continue;
		float dx = v.x - px, dy = v.y - py;
		v.dist = dx * dx + dy * dy;
		if (!tp_nearest_distance_ok(v.dist, min_m)) continue;
		/* insertion sort by distance: the list is short and always full of the nearest so far */
		if (n == max && v.dist >= out[n - 1].dist) continue;
		int k = n < max ? n++ : max - 1;
		for (; k > 0 && out[k - 1].dist > v.dist; --k) out[k] = out[k - 1];
		out[k] = v;
	}
	return n;
}
void nearveh_reset(void) { g_count = 0; g_ready = false; pending_rescan = false; scan_sequence = 0; }
void nearveh_request_rescan(void) { pending_rescan = true; }
const char* nearveh_scan_status(void)
{
	if (pending_rescan || !g_ready) return "Scanning...";
	return scan_sequence ? scan_status : g_count ? "nearest first" : "(none found)";
}
const char* nearveh_rescan_label(void)
{
	if (pending_rescan) return "Rescan: scanning...";
	return scan_sequence ? scan_status : "Rescan";
}
static void finish_rescan(int n)
{
	unsigned id = ++scan_sequence;
	if (!id) id = scan_sequence = 1;
	char* p = scan_status;
	for (const char* s = "Rescan #"; *s;) *p++ = *s++;
	char digits[10];
	unsigned used = 0;
	do { digits[used++] = (char)('0' + id % 10); id /= 10; } while (id);
	while (used) *p++ = digits[--used];
	for (const char* s = n ? " complete" : ": none found"; (*p++ = *s++);) {}
	pending_rescan = false;
}
int nearveh_count(void) { return 1 + g_count + 1; }
int nearveh_ready(void) { return g_ready; }
void nearveh_label(char out[static NEARVEH_LABEL_CAP], const NearVeh* v)
{
	/* whole metres, rounded: v->dist is a squared distance */
	float d = v->dist;
	float r = 0;
	for (float step = 16384.0f; step >= 0.25f; step *= 0.5f) if ((r + step) * (r + step) <= d) r += step;
	unsigned m = (unsigned)(r + 0.5f);
	char tmp[12];
	int i = 0;
	do { tmp[i++] = (char)('0' + m % 10); m /= 10; } while (m);
	/* The pool value is used as a vehicle handle in runtime.c. No local table
	 * ties it to a kVeh model/label key, even if the numbers happen to match. */
	for (const char* s = "Unknown model 0x"; *s;) *out++ = *s++;
	for (int shift = 28; shift >= 0; shift -= 4)
		*out++ = "0123456789ABCDEF"[(v->model >> shift) & 0xf];
	*out++ = ' ';
	while (i) *out++ = tmp[--i];
	*out++ = ' ';
	*out++ = 'm';
	*out = 0;
}
/* Filled by the caller after a scan: the page shows this list. */
void nearveh_publish(const NearVeh* list, int n)
{
	if (n < 0) n = 0;
	if (n > NEARVEH_MAX) n = NEARVEH_MAX;
	for (int i = 0; i < n; ++i) g_list[i] = list[i];
	g_count = n;
	g_ready = true;
	if (pending_rescan) finish_rescan(n);
}
const NearVeh* nearveh_row(int row) { return row >= 1 && row <= g_count ? &g_list[row - 1] : 0; }
