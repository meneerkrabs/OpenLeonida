/* Host test: Teleport > Nearby vehicles (Leonida v0.6 page 88 row "Nearby vehicles"): the pool scan on a fake
 * vehicle pool with the same memory layout as the game's, then the row/page helpers on top of it. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/nearveh.h"
static uint8_t objects[5][0x100];
static uint32_t flags[5];
static float dist(NearVeh* v) { return sqrtf(v->dist); }
int main(void)
{
	OlVehPool pool = {(uintptr_t)objects, 0x100, 5, {0, 0}, (uintptr_t)flags};
	float px = 100.0f, py = -200.0f;
	/* entry, state byte, x, y, z, model id */
	const float pos[5][3] = {{90, -200, 5}, {130, -200, 5}, {101, -201, 5}, {100, -260, 5}, {100, -200, 5}};
	const uint8_t state[5] = {2, 2, 2, 0, 2};
	const uint32_t inuse[5] = {0x1ffff, 0x1ffff, 0x1ffff, 0x1ffff, 0};
	for (int i = 0; i < 5; ++i) {
		flags[i] = inuse[i];
		objects[i][0x30] = state[i];
		__builtin_memcpy(objects[i] + 0x70, pos[i], 12);
		__builtin_memcpy(objects[i] + 0x9c, (uint32_t[]){0x1000u + (unsigned)i}, 4);
	}
	NearVeh out[NEARVEH_MAX];
	/* player at (100,-200): entry 0 is 10 m away, entry 1 is 30 m away, entry 2 ~1.4 m, entry 3 is not a
	 * vehicle (state byte), entry 4 is free in the pool; entry 2 is the vehicle the player sits in */
	int n = nearveh_scan(&pool, objects[2], px, py, 0, out, NEARVEH_MAX);
	assert(n == 2 && out[0].object == (uintptr_t)objects[0] && fabsf(dist(&out[0]) - 10.0f) < 1e-3f);
	assert(out[1].object == (uintptr_t)objects[1] && fabsf(dist(&out[1]) - 30.0f) < 1e-3f);
	assert(out[0].model == 0x1000u && out[0].x == 90.0f && out[0].y == -200.0f && out[0].z == 5.0f);
	/* "Nearest: not closer than (m)" ring: 15 m skips the vehicle at 10 m */
	n = nearveh_scan(&pool, objects[2], px, py, 15, out, NEARVEH_MAX);
	assert(n == 1 && out[0].object == (uintptr_t)objects[1]);
	/* room is the limit and the list stays the nearest ones */
	NearVeh few[1];
	assert(nearveh_scan(&pool, 0, px, py, 0, few, 1) == 1 && few[0].object == (uintptr_t)objects[2]); /* not current: 0 m */
	/* a null pool, zero count or missing arrays: nothing, no crash */
	assert(nearveh_scan(0, 0, px, py, 0, out, NEARVEH_MAX) == 0);
	assert(nearveh_scan(&(OlVehPool){0}, 0, px, py, 0, out, NEARVEH_MAX) == 0);
	OlVehPool invalid = pool;
	invalid.stride = 1;
	assert(nearveh_scan(&invalid, 0, px, py, 0, out, NEARVEH_MAX) == 0);
	invalid = pool;
	invalid.entries++;
	assert(nearveh_scan(&invalid, 0, px, py, 0, out, NEARVEH_MAX) == 0);
	assert(nearveh_scan(&pool, 0, 50001, py, 0, out, NEARVEH_MAX) == 0);
	/* the page rows */
	nearveh_reset();
	assert(nearveh_count() == 2 && nearveh_ready() == 0);
	n = nearveh_scan(&pool, objects[2], px, py, 0, out, NEARVEH_MAX);
	nearveh_publish(out, n);
	assert(nearveh_count() == 4 && nearveh_ready() && nearveh_row(1)->object == (uintptr_t)objects[0]);
	assert(nearveh_row(0) == 0 && nearveh_row(3) == 0);
	assert(!strcmp(nearveh_scan_status(), "nearest first"));
	nearveh_request_rescan();
	assert(!strcmp(nearveh_scan_status(), "Scanning..."));
	nearveh_publish(out, n);
	assert(!strcmp(nearveh_scan_status(), "Rescan #1 complete"));
	assert(!strcmp(nearveh_rescan_label(), "Rescan #1 complete"));
	nearveh_publish(out, n);
	assert(!strcmp(nearveh_scan_status(), "Rescan #1 complete"));
	nearveh_request_rescan();
	nearveh_publish(out, 0);
	assert(!strcmp(nearveh_scan_status(), "Rescan #2: none found"));
	char label[NEARVEH_LABEL_CAP + 1];
	label[NEARVEH_LABEL_CAP] = '!';
	nearveh_label(label, out + 0);
	assert(!strcmp(label, "Unknown model 0x00001000 10 m"));
	out[0].dist = 1234.5f * 1234.5f; nearveh_label(label, out + 0);
	assert(!strcmp(label, "Unknown model 0x00001000 1235 m"));
	out[0].dist = 0.16f; nearveh_label(label, out + 0);
	assert(!strcmp(label, "Unknown model 0x00001000 0 m"));
	out[0].dist = 1.0f; nearveh_label(label, out + 0);
	assert(!strcmp(label, "Unknown model 0x00001000 1 m"));
	/* A numeric match for kVeh's Transgressor key is not a handle-to-model mapping. */
	nearveh_label(label, &(NearVeh){.model = 0x59B35F0Cu, .dist = 49.0f});
	assert(!strcmp(label, "Unknown model 0x59B35F0C 7 m"));
	nearveh_label(label, &(NearVeh){.model = 0});
	assert(!strcmp(label, "Unknown model 0x00000000 0 m"));
	nearveh_label(label, &(NearVeh){.model = UINT32_MAX, .dist = 32768.0f * 32768.0f});
	assert(!strcmp(label, "Unknown model 0xFFFFFFFF 32768 m"));
	assert(label[NEARVEH_LABEL_CAP] == '!');
	printf("nearveh ok\n");
	return 0;
}
