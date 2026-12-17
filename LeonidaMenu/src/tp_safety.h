#ifndef LEONIDA_TP_SAFETY_H
#define LEONIDA_TP_SAFETY_H
#include <stdbool.h>
#include <stdint.h>

/* Policy, not engine limits. Check RPC doubles before narrowing to binary32.
 * The largest table XY is below 10 km. Leave room for the floor probe at Z+1. */
static inline bool tp_coord(double v)
{
	return v >= -50000.0 && v <= 50000.0;
}
static inline bool tp_position(double x, double y, double z)
{
	return tp_coord(x) && tp_coord(y) && tp_coord(z);
}
static inline bool tp_floor_target(double x, double y, double z)
{
	return tp_position(x, y, z) && tp_coord(z + 1.0);
}

static inline bool tp_sentinel(uint64_t value)
{
	return value == UINT32_MAX || value == UINT64_MAX;
}
static inline bool tp_entity(const uint64_t e[2])
{
	return (e[0] | e[1]) && !tp_sentinel(e[0]) && !tp_sentinel(e[1]);
}
/* Numeric screen only. Neither mapping nor lifetime follows from the address. */
static inline bool tp_span(uintptr_t p, uintptr_t bytes)
{
	return p >= 0x10000 && p < (UINT64_C(1) << 47) && bytes <= (UINT64_C(1) << 47) - p;
}
static inline bool tp_pointer(uintptr_t p, uintptr_t bytes)
{
	return !(p & 7) && tp_span(p, bytes);
}
static inline bool tp_pool(uintptr_t base, uint32_t stride, uint32_t count, uintptr_t flags)
{
	/* A vehicle record is read through +0x9c. Slot indices occupy 17 bits. */
	return count && count <= 0x20000 && stride >= 0xa0 && !(stride & 7) &&
	       tp_pointer(base, (uintptr_t)stride * count) && !(flags & 3) && tp_span(flags, 4ull * count);
}
#endif
