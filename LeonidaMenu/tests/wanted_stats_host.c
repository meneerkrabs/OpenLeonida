/* Reuse the shared Fx host stub. Copy stack-backed stat keys at call time so tests
 * never dereference a pointer retained past the original call. */
#define fx_native fx_stub_native
#include "fx_host_stub.c"
#undef fx_native

uint32_t wanted_stats_test_keys[256][4];

void fx_native(uintptr_t handler, const uint64_t* args, int slots, uint64_t out[4])
{
    if (handler == 0x70bc4d0 && slots == 2 && fx_host_count < 256) {
        const uint32_t* key = (const uint32_t*)(uintptr_t)args[0];
        for (unsigned i = 0; i < 4; ++i) wanted_stats_test_keys[fx_host_count][i] = key[i];
    }
    fx_stub_native(handler, args, slots, out);
}
