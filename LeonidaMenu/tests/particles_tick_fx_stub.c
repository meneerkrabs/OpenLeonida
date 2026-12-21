#define fx_native fx_record_native
#include "fx_host_stub.c"
#undef fx_native
#include "self_menu.h"
#include <assert.h>

/* The isolated particle tick reads this Self toggle without linking self_menu.c. */
int32_t g_selfGhostRider;
int world_extras_test_context = 1;
uint32_t particles_test_time_ms;
FxEntity particles_test_aim;
uint64_t particles_test_aim_hit;

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    fx_record_native(handler, args, slots, out);
    if (handler == 0x7084830) {
        assert(slots == 2 && args[0] == 0 && args[1] && out);
        *(FxEntity*)(uintptr_t)args[1] = particles_test_aim;
        out[0] = particles_test_aim_hit;
    }
}

uint64_t fx_call(uintptr_t fn, const uint64_t* args, int n)
{
    if (fn == 0x2cd14d0) {
        assert(!args && n == 0);
        return world_extras_test_context;
    }
    assert(fn == 0xaccc70 && args && n == 1);
    const uint64_t* ent = (const uint64_t*)(uintptr_t)args[0];
    return ent[0] == particles_test_aim.slot[0] && ent[1] == particles_test_aim.slot[1] ? 0x10000 : 0;
}

uint32_t fx_read32(uintptr_t addr)
{
    assert(addr == 0xeb99610);
    return particles_test_time_ms;
}
