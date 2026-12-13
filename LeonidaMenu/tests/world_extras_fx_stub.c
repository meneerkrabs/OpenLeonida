/* Additional game-call test seams. All natives still go through fx_host_stub.c. */
#include "fx.h"
#include <assert.h>
#include <string.h>

int world_extras_test_context = 1;
int32_t g_selfGhostRider; /* self_menu.h: read by the Ghost rider wheel-trail override of particles_effects.c */
static uint32_t object[32];

void world_extras_test_transform(void)
{
    memset(object, 0, sizeof object);
    object[0x50/4] = fx_float(-1.0f); /* forward vector rotated 90 degrees */
    object[0x68/4] = fx_float(1.0f);
    object[0x70/4] = fx_float(10.0f);
    object[0x74/4] = fx_float(20.0f);
    object[0x78/4] = fx_float(30.0f);
    object[0x7c/4] = 0xfffe0001; /* x sector +1, y sector -2 */
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    if (fn == 0x2cd14d0) {
        assert(!args && n == 0);
        return world_extras_test_context;
    }
    assert(fn == 0xaccc70 && args && n == 1);
    const uint64_t* entity = (const uint64_t*)(uintptr_t)args[0];
    assert(entity && entity[0] == 0x1111 && entity[1] == 0x2222);
    return (uintptr_t)object;
}

uint32_t fx_read32(uintptr_t addr)
{
    assert(addr >= (uintptr_t)object && addr < (uintptr_t)(object+32) && addr % 4 == 0);
    return *(const uint32_t*)addr;
}
