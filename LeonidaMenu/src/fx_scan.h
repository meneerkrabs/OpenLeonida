#ifndef OL_FX_SCAN_H
#define OL_FX_SCAN_H
/* Pure half of the effect core (fx.c): walks an entity pool the caller hands in and returns the live entities
 * around a point, nearest first. No game address, no native, no libc: the host tests run this on synthetic pools
 * (tests/test_fx_core.c). Every offset in fx_scan.c is copied from menu code that already runs on the console;
 * the comment next to it names the file and function. */
#include <stddef.h>
#include <stdint.h>

/* Most entities one scan can return. fx_nearby_* keeps this many hits on the stack. */
#define FX_SCAN_MAX 64

/* Engine pool header. Same layout as TeleportPool (teleport.c), OlVehPool (nearveh.h) and EntityPool (types.h):
 * storage at +0x00, stride at +0x08, capacity at +0x0c, slot flags at +0x20. */
typedef struct FxPool {
	uintptr_t entries;
	uint32_t stride, count;
	uintptr_t reserved[2], flags;
} FxPool;
_Static_assert(offsetof(FxPool, entries) == 0x00, "pool storage");
_Static_assert(offsetof(FxPool, stride) == 0x08, "pool stride");
_Static_assert(offsetof(FxPool, count) == 0x0c, "pool capacity");
_Static_assert(offsetof(FxPool, flags) == 0x20, "pool slot flags");

typedef struct FxScanHit {
	uintptr_t object;      /* pool object, not a handle */
	float x, y, z, dist2;  /* world position and squared distance to the origin */
} FxScanHit;

/* World position of a ped object (the local ped): 1 and out[0..2] filled, 0 when ped is null. */
int fx_scan_ped_origin(const void* ped, float out[3]);
/* Live peds within radius metres (3-D, like the ESP) of origin, `local` skipped, nearest first.
 * Returns how many were stored: at most max, at most FX_SCAN_MAX. */
int fx_scan_peds(const FxPool* pool, const void* local, const float origin[3], float radius, FxScanHit* out, int max);
/* Live vehicles within radius metres (horizontal, like Teleport > Nearby vehicles) of (px, py), `skip` left out
 * (pass 0 to keep every vehicle), nearest first. Returns how many were stored (<= max, <= FX_SCAN_MAX). */
int fx_scan_vehicles(const FxPool* pool, const void* skip, float px, float py, float radius, FxScanHit* out, int max);
#endif
