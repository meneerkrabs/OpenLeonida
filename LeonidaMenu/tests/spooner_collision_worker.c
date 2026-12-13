/* Reuse the map worker's file service and synthetic entity pool, not its ABI assertions. */
#define main map_loader_worker_main
#define fx_read64 fixture_read64
#define fx_read32 fixture_read32
#define fx_call fixture_call
#include "map_loader_worker.c"
#undef fx_call
#undef fx_read32
#undef fx_read64
#undef main

static unsigned conversions, flag2_calls, pool_checks;
static int missing_handle, full_pool;

uint64_t fx_read64(uintptr_t a)
{
    switch (a) {
    case 0xe0dbcb0: return 0x80000;
    case 0x80050: return UINT64_C(0x0000000040000000); /* normalises to (1,0) */
    case 0xeb58108: ++pool_checks; return 0x90000;
    case 0xea3a6c0: return 0xa0000;
    default: return fixture_read64(a);
    }
}

uint32_t fx_read32(uintptr_t a)
{
    switch (a) {
    case 0x9000c: case 0xa000c: return 1024;
    case 0x90010: return 0;
    case 0xa0010: return full_pool ? 512 : 511;
    default: return fixture_read32(a);
    }
}

uint64_t fx_call(uintptr_t f, const uint64_t *a, int n)
{
    if (f != 0xc962f0) return fixture_call(f, a, n);
    assert(n == 3 && a[0] == OBJ && fx_host_count >= 3);
    assert(fx_host_calls[fx_host_count - 1].handler == 0x70d0cd0);
    FxEntity *out = (void *)(uintptr_t)a[1];
    assert(!out->slot[0] && !out->slot[1]);
    if (!a[2]) ++conversions;
    else { assert(a[2] == 2 && missing_handle && !full_pool && conversions == flag2_calls + 1); ++flag2_calls; }
    if (!missing_handle || a[2] == 2) *out = (FxEntity){{0xaaaa, 0xbbbb}};
    return 0;
}

static void call(int i, uint64_t h, int n, const uint64_t *slots)
{
    assert(i < fx_host_count && fx_host_calls[i].handler == h && fx_host_calls[i].slots == n);
    assert(!memcmp(fx_host_calls[i].args, slots, (size_t)n * sizeof *slots));
}

#define PLACEMENT(props) "<Placement><HashName>slab</HashName><InitialHandle>42</InitialHandle>" \
    "<ModelHash>0x6c0da6b3a572b265</ModelHash>" props "<PositionRotation>" \
    "<Pitch>12.5</Pitch><X>-1.25</X><Y>2.5</Y><Z>3.75</Z>" \
    "<Roll>-25</Roll><Yaw>75</Yaw></PositionRotation></Placement>"

int main(int argc, char **argv)
{
    assert(argc == 2);
    int manual_fallback = !strcmp(argv[1], "manual-fallback");
    int freeze = manual_fallback || !strcmp(argv[1], "manual-frozen");
    int manual = freeze || !strcmp(argv[1], "manual");
    g_spoonerFreeze = freeze ? 5 : 0;
    missing_handle = manual_fallback || !strcmp(argv[1], "fallback") || !strcmp(argv[1], "full");
    full_pool = !strcmp(argv[1], "full");
    configure();
    static const char scene[] = ROOT
        PLACEMENT("<FrozenPos> TrUe </FrozenPos><IsCollisionProof>false</IsCollisionProof>")
        PLACEMENT("<FrozenPos>0</FrozenPos><IsCollisionProof>1</IsCollisionProof>")
        PLACEMENT("") END_ROOT;
    if (manual) {
        assert(spooner_spawn_request(MODEL));
        for (int i = 0; i < 4; ++i) frame(1);
    } else {
        load(scene, sizeof scene - 1, 1);
        if (full_pool) {
            for (int i = 0; !conversions && i < 2048; ++i) frame(1);
            assert(conversions == 1 && pool_checks == 1 && !flag2_calls && !adoptions && fx_host_count == 3);
            return 0;
        }
        const MapStatus *s = until(MAP_DONE, 1);
        assert(s->placed == 3 && !s->failed);
    }
    assert(conversions == (manual ? 1u : 3u));
    assert(pool_checks == (missing_handle ? conversions : 0u) && pool_checks == flag2_calls);
    int i = 0;
    const uint64_t model[] = {MODEL};
    for (unsigned entry = 0; entry < conversions; ++entry) {
        call(i++, 0x70d1c90, 1, model);
        call(i++, 0x70d1e10, 1, model);
        call(i++, 0x70d0cd0, 1, model);
        call(i++, 0x70d6590, 1, model);
        if (manual) {
            call(i++, 0x701cdb0, 4, (uint64_t[]){0xaaaa, 0xbbbb, 0, 0});
            if (freeze) call(i++, 0x6f641e0, 3, (uint64_t[]){0xaaaa, 0xbbbb, 1});
            break;
        }
        call(i++, 0x6f69ae0, 8, (uint64_t[]){0xaaaa, 0xbbbb, UINT64_C(0x40200000bfa00000), 0x40700000, 1, 0, 0, 0});
        call(i++, 0x6f61090, 6, (uint64_t[]){0xaaaa, 0xbbbb, UINT64_C(0xbedf66f33e5f66f3), 0x3fa78d36, 2, 1});
        call(i++, 0x6f641e0, 3, (uint64_t[]){0xaaaa, 0xbbbb, entry == 0});
        if (entry == 1) call(i++, 0x6f62a10, 5, (uint64_t[]){0xaaaa, 0xbbbb, 0, 1, 0});
    }
    assert(i == fx_host_count);
    const float dir[] = {1, 0};
    const float pos[] = {manual ? 13.0f : -1.25f, manual ? 20.0f : 2.5f, manual ? 29.1f : 3.75f};
    SpoonerSpawnRequest expected;
    spooner_spawn_build_request(&expected, MODEL, dir, pos, 0x1234);
    assert(!memcmp(raw, expected.b, sizeof raw));
    return 0;
}
